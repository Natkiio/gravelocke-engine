// Runs Lua. Scripts never call the engine directly: they pause with a question, Blood answers it, and
// they carry on. data/gravelocke.lua is the Lua side of this.
#include "native.h"
#include <luajit-2.1/lauxlib.h>
#include <luajit-2.1/lua.h>
#include <luajit-2.1/luajit.h>
#include <luajit-2.1/lualib.h>

static lua_State *L, *run;
static int answers;

// Scripts get two seconds in each frame. After that something is stuck in a loop.
static const uint64_t PATIENCE = 2000000000;
static uint64_t give_up;

static void check_time(lua_State *l, lua_Debug *where) {
    uint64_t now = SDL_GetTicksNS();
    if (now < give_up) return;
    give_up = now + PATIENCE;
    // Find the line in the game's script, not in our own Lua that it may have called.
    for (int i = 0; lua_getstack(l, i, where); i++) {
        lua_getinfo(l, "Sl", where);
        if (where->currentline > 0 && strcmp(where->short_src, "gravelocke.lua")) break;
    }
    luaL_error(l, "%s:%d: this ran for 2 seconds without stopping. Is there a loop that never ends?", where->short_src, where->currentline);
}

void vm_frame(void) { give_up = SDL_GetTicksNS() + PATIENCE; }

// Starts Lua afresh. Gives 0 if data/gravelocke.lua has a mistake in it, which is then the current text.
int32_t vm_open(const uint8_t *code, size_t n) {
    if (L) lua_close(L);
    L = luaL_newstate();
    luaL_openlibs(L);
    // LuaJIT's fast mode makes machine code as it runs. Apple doesn't let signed apps do that, and
    // check_time can't stop it. Its normal mode is quick too.
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
    lua_sethook(L, check_time, LUA_MASKCOUNT, 100000);
    vm_frame();
    // Games shouldn't be able to touch files or run programs.
    for (const char **s = (const char *[]){"io", "os", "package", "require", "dofile", "loadfile", "ffi", "debug", "jit", NULL}; *s; s++) {
        lua_pushnil(L);
        lua_setglobal(L, *s);
    }
    run = lua_newthread(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "run");
    answers = 0;
    if (luaL_loadbuffer(run, (const char *)code, n, "@gravelocke.lua")) {
        size_t len;
        const char *s = lua_tolstring(run, -1, &len);
        give_text(s, len);
        return 0;
    }
    return 1;
}

// Carries on until the next question. Gives 1 for a question, or 0 if everything stopped, with the
// reason as the current text.
int32_t vm_run(void) {
    if (!run) return 0;
    int n = answers;
    answers = 0;
    if (!n && lua_status(run) == LUA_YIELD) lua_settop(run, 0);
    if (lua_resume(run, n) == LUA_YIELD) return 1;
    size_t len = 0;
    const char *s = lua_tolstring(run, -1, &len);
    give_text(s ? s : "", len);
    return 0;
}

// Reads one part of the question, counting from 1.
double vm_number(int32_t i) { return lua_isboolean(run, i) ? lua_toboolean(run, i) : lua_tonumber(run, i); }
void vm_text(int32_t i) {
    size_t n = 0;
    const char *s = i <= lua_gettop(run) && !lua_isboolean(run, i) ? lua_tolstring(run, i, &n) : NULL;
    give_text(s ? s : "", n);
}

// Adds to the answer.
void vm_answer_number(double x) { if (!answers) lua_settop(run, 0); lua_pushnumber(run, x); answers++; }
void vm_answer_text(const uint8_t *s, size_t n) { if (!answers) lua_settop(run, 0); lua_pushlstring(run, (const char *)s, n); answers++; }
void vm_answer_nothing(void) { if (!answers) lua_settop(run, 0); lua_pushnil(run); answers++; }
