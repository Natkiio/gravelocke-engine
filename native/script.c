// Runs Lua. Scripts never call the engine directly: they pause with a question, Blood answers it, and
// they carry on. data/gravelocke.lua is the Lua side of this.
#include "native.h"
#include <luajit-2.1/lauxlib.h>
#include <luajit-2.1/lua.h>
#include <luajit-2.1/lualib.h>

static lua_State *L, *run;
static int answers;

// Starts Lua afresh. Gives 0 if data/gravelocke.lua has a mistake in it, which is then the current text.
int32_t vm_open(const uint8_t *code, size_t n) {
    if (L) lua_close(L);
    L = luaL_newstate();
    luaL_openlibs(L);
    // Games shouldn't be able to touch files or run programs.
    for (const char **s = (const char *[]){"io", "os", "package", "require", "dofile", "loadfile", "ffi", "debug", NULL}; *s; s++) {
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
