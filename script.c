// Runs the Lua scripts. The part that scripts see is in data/engine.lua, and this file only passes things
// between it and Blood.
#include <SDL3/SDL.h>
#include <lauxlib.h>
#include <lua.h>
#include <luajit.h>
#include <lualib.h>

// From window.c.
int32_t window_held(const uint8_t *name, size_t length);
int32_t window_pressed(const uint8_t *name, size_t length);
float window_mouse_x(void);
float window_mouse_y(void);

static lua_State *lua;
static int engine;          // The functions that engine.lua gave us.
static char words[2048];    // The latest mistake, or what a script printed.
static uint64_t began;

static void keep_words(void) {
    const char *text = lua_tostring(lua, -1);
    SDL_strlcpy(words, text ? text : "Something went wrong in a script.", sizeof words);
}

// Lua calls this every so often, so that a loop that never ends can't freeze everything.
static void check_time(lua_State *l, lua_Debug *where) {
    if (SDL_GetTicks() - began < 2000) return;
    // Find the line in the script, not in our own Lua that it may have called.
    for (int i = 0; lua_getstack(l, i, where); i++) {
        lua_getinfo(l, "Sl", where);
        if (where->currentline > 0 && SDL_strcmp(where->short_src, "engine.lua")) break;
    }
    lua_pushfstring(l, "%s:%d: this ran for 2 seconds without stopping. Is there a loop that never ends?", where->short_src, where->currentline);
    lua_error(l);
}

// Runs a function that's already on Lua's stack. Gives 0 if there was a mistake.
static int run(int inputs, int outputs) {
    began = SDL_GetTicks();
    if (lua_pcall(lua, inputs, outputs, 0) == 0) return 1;
    keep_words();
    lua_settop(lua, 0);
    return 0;
}

static void push_engine(const char *name) {
    lua_rawgeti(lua, LUA_REGISTRYINDEX, engine);
    lua_getfield(lua, -1, name);
    lua_remove(lua, -2);
}

static const uint8_t *key_name(lua_State *l, size_t *length) {
    const char *name = luaL_checklstring(l, 1, length);
    if (SDL_GetScancodeFromName(name) == SDL_SCANCODE_UNKNOWN) luaL_error(l, "there's no key called \"%s\"", name);
    return (const uint8_t *)name;
}
static int lua_held(lua_State *l) { size_t n; const uint8_t *name = key_name(l, &n); lua_pushboolean(l, window_held(name, n)); return 1; }
static int lua_pressed(lua_State *l) { size_t n; const uint8_t *name = key_name(l, &n); lua_pushboolean(l, window_pressed(name, n)); return 1; }
static int lua_mouse(lua_State *l) { lua_pushnumber(l, window_mouse_x()); lua_pushnumber(l, window_mouse_y()); return 2; }

void script_close(void) {
    if (lua) lua_close(lua);
    lua = NULL;
}

// Starts Lua afresh. Every function here gives 1 if it worked, or 0 if there was a mistake.
int32_t script_open(const uint8_t *source, size_t length) {
    script_close();
    lua = luaL_newstate();
    if (!lua) return 0;
    // Lua's fast mode isn't allowed in a signed Mac app, and can't be stopped by check_time.
    luaJIT_setmode(lua, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
    // Only the harmless parts of Lua. Scripts can't touch your files, or run other programs.
    const lua_CFunction parts[] = {luaopen_base, luaopen_math, luaopen_string, luaopen_table};
    for (int i = 0; i < 4; i++) { lua_pushcfunction(lua, parts[i]); lua_call(lua, 0, 0); }
    lua_register(lua, "held", lua_held);
    lua_register(lua, "pressed", lua_pressed);
    lua_register(lua, "mouse", lua_mouse);
    lua_sethook(lua, check_time, LUA_MASKCOUNT, 10000);
    lua_settop(lua, 0);
    if (luaL_loadbufferx(lua, (const char *)source, length, "@engine.lua", "t")) { keep_words(); return 0; }
    lua_pushnumber(lua, (double)(SDL_GetTicksNS() % 1000000007));
    if (!run(1, 1)) return 0;
    engine = luaL_ref(lua, LUA_REGISTRYINDEX);
    return 1;
}

// Tells Lua about a node. They must come in the scene's order.
int32_t script_node(const uint8_t *name, size_t length) {
    push_engine("node");
    lua_pushlstring(lua, (const char *)name, length);
    return run(1, 0);
}

// Gives every node its numbers.
int32_t script_set(const float *numbers, size_t count) {
    push_engine("set");
    lua_createtable(lua, (int)count, 0);
    for (size_t i = 0; i < count; i++) { lua_pushnumber(lua, numbers[i]); lua_rawseti(lua, -2, (int)i + 1); }
    return run(1, 0);
}

// Reads a script, and puts it on a node. The first node is 0.
int32_t script_load(uint32_t node, const uint8_t *file, size_t file_length, const uint8_t *source, size_t length) {
    char name[256];
    SDL_snprintf(name, sizeof name, "@%.*s", (int)file_length, (const char *)file);
    push_engine("load");
    lua_pushinteger(lua, (int)node + 1);
    if (luaL_loadbufferx(lua, (const char *)source, length, name, "t")) { keep_words(); lua_settop(lua, 0); return 0; }
    return run(2, 0);
}

// Runs every script once, and gets the numbers back. Gives 2 if a script printed something.
int32_t script_run(float seconds, float *numbers, size_t count) {
    words[0] = 0;
    push_engine("run");
    lua_pushnumber(lua, seconds);
    if (!run(1, 2)) return 0;
    for (size_t i = 0; i < count; i++) {
        lua_rawgeti(lua, 1, (int)i + 1);
        numbers[i] = (float)lua_tonumber(lua, -1);
        lua_pop(lua, 1);
    }
    bool has_words = lua_isstring(lua, 2);
    if (has_words) keep_words();
    lua_settop(lua, 0);
    return has_words ? 2 : 1;
}

// Tells a script where its Body went: x, y and z, how fast it's going, and whether it's standing.
void script_body(uint32_t node, const float *numbers, size_t count) {
    if (count != 7) return;
    push_engine("body");
    lua_pushinteger(lua, (int)node + 1);
    for (int i = 0; i < 6; i++) lua_pushnumber(lua, numbers[i]);
    lua_pushboolean(lua, numbers[6] != 0);
    run(8, 0);
}

// Tells an Area's script that a Body came in, or went out.
int32_t script_touch(uint32_t area, uint32_t body, int32_t is_in) {
    push_engine("touch");
    lua_pushinteger(lua, (int)area + 1);
    lua_pushinteger(lua, (int)body + 1);
    lua_pushboolean(lua, is_in);
    return run(3, 0);
}

size_t script_words(uint8_t *out, size_t room) {
    size_t n = SDL_min(SDL_strlen(words), room);
    SDL_memcpy(out, words, n);
    return n;
}
