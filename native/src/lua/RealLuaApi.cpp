// lua5::ILuaApi on the real Lua 5.0 interpreter (third_party/lua-5.0.2, built as C with LUA_USERSTATE = void*, which
// reserves the pointer just before every lua_State that the original's patched Lua keeps there: the state's thread object).
// The recovered wrappers (cGZLua5Thread, cGZLua5, cSCLua, the thread registry and the Lua 4 compatibility library) only
// ever see the opaque lua5::lua_State; this file is the one place that knows it is the interpreter's own lua_State.
#include "lua/RealLuaApi.h"

#include <cstdio>
#include <map>
#include <cstring>
#include <string>

#include "sc4/DllMods.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

namespace lua5 {

int RealLuaCcalls(::lua_State* L);             // RealLuaInternals.cpp
::lua_State* RealLuaMainThread(::lua_State* L);

namespace {

inline ::lua_State* R(lua_State* L) { return reinterpret_cast<::lua_State*>(L); }

// ---- memo.lua-sandbox.dll (sc4-lua-sandbox-dll; native/src/sc4/DllMods.h): with the DLL in a Plugins folder, the
// functions that reach files, processes, the environment or the garbage collector are replaced by one that logs the
// attempt and raises "`NAME` not supported in sandbox" (the DLL patches the same entries of the libraries' registration
// tables, Windows 00acabec..00acb39c), and a binary chunk is parsed as text (its f_parser patch, 008bc1e5), so it fails.
// os.setlocale() with no argument (asking the locale) still works. AllowReadingFiles in memo.lua-sandbox.ini keeps
// io.lines, io.open and the file read, lines and close methods.
int SandboxBlocked(::lua_State* L) {
    const char* name = lua_tostring(L, lua_upvalueindex(1));
    std::fprintf(stderr, "Lua sandbox: one of your Plugins has attempted to call the Lua function \"%s\", which has been blocked by the sandbox.\n", name);
    return luaL_error(L, "`%s' not supported in sandbox", name);
}

int SandboxSetlocale(::lua_State* L) {
    if (lua_gettop(L) == 0) {
        lua_pushvalue(L, lua_upvalueindex(2));   // the library's os.setlocale
        lua_call(L, 0, 1);
        return 1;
    }
    return SandboxBlocked(L);
}

// Replaces table[field] (the table at the top of the stack) by the blocking function named `shown`.
void Block(::lua_State* L, const char* field, const char* shown, ::lua_CFunction fn = &SandboxBlocked) {
    lua_pushstring(L, field);
    lua_pushstring(L, shown);
    if (fn == &SandboxSetlocale) {
        lua_pushstring(L, field);
        lua_rawget(L, -4);
        lua_pushcclosure(L, fn, 2);
    } else {
        lua_pushcclosure(L, fn, 1);
    }
    lua_rawset(L, -3);
}

// Every open main state and the libraries it opened (bit = lib), and whether the sandbox already went over them: a state
// opened before the DLLs were found (the app's Lua opens at boot) is sandboxed when they are (SandboxOpenStates).
struct OpenState { unsigned libs = 0; bool sandboxed = false; };
std::map<::lua_State*, OpenState>& OpenStates() {
    static std::map<::lua_State*, OpenState> states;
    return states;
}

void SandboxLibrary(::lua_State* L, int lib) {
    const native::DllMods& mods = native::DllModsOn();
    if (!mods.luaSandbox) return;
    if (auto found = OpenStates().find(L); found != OpenStates().end()) found->second.sandboxed = true;
    const bool read = mods.luaSandboxAllowReadingFiles;
    switch (lib) {
        case 0:
            lua_pushvalue(L, LUA_GLOBALSINDEX);
            for (const char* name : {"loadfile", "loadstring", "require", "dofile", "collectgarbage"}) Block(L, name, name);
            lua_pop(L, 1);
            break;
        case 1:
            lua_getglobal(L, "os");
            if (lua_istable(L, -1))
            for (const char* name : {"date", "execute", "exit", "getenv", "remove", "rename", "tmpname"})
                Block(L, name, (std::string("os.") + name).c_str());
            if (lua_istable(L, -1)) Block(L, "setlocale", "os.setlocale", &SandboxSetlocale);
            lua_pop(L, 1);
            lua_getglobal(L, "io");
            if (lua_istable(L, -1)) {
            for (const char* name : {"input", "output", "close", "popen", "read", "tmpfile", "type"})
                Block(L, name, (std::string("io.") + name).c_str());
            if (!read) for (const char* name : {"lines", "open"}) Block(L, name, (std::string("io.") + name).c_str());
            }
            lua_pop(L, 1);
            luaL_getmetatable(L, "FILE*");
            if (lua_istable(L, -1)) {
                for (const char* name : {"flush", "seek", "write"}) Block(L, name, (std::string("file:") + name).c_str());
                if (!read) for (const char* name : {"read", "lines", "close"}) Block(L, name, (std::string("file:") + name).c_str());
            }
            lua_pop(L, 1);
            break;
        case 2:
            lua_getglobal(L, "string");
            if (lua_istable(L, -1)) Block(L, "dump", "string.dump");
            lua_pop(L, 1);
            break;
        case 3:
            lua_getglobal(L, "math");
            if (lua_istable(L, -1)) Block(L, "randomseed", "math.randomseed");
            lua_pop(L, 1);
            break;
        default:
            break;
    }
}

// A binary chunk (first byte ESC, lundump.h LUA_SIGNATURE) under the sandbox: logged, and given to lua_load behind one space, so it is parsed as text and fails there.
bool SandboxBinary(const char* first, std::size_t n, const char* name) {
    if (n == 0 || !first || *first != '\033' || !native::DllModsOn().luaSandbox) return false;
    std::fprintf(stderr, "Lua sandbox: warning: one of your Plugins has attempted to load binary Lua code (%s), which has been blocked by the sandbox.\n",
                 name ? name : "?");
    return true;
}
struct SpaceFirst { const char* bytes; std::size_t size; int part; };
const char* ReadSpaceFirst(::lua_State*, void* ud, std::size_t* size) {
    auto* chunk = static_cast<SpaceFirst*>(ud);
    switch (chunk->part++) {
        case 0: *size = 1; return " ";
        case 1: *size = chunk->size; return chunk->bytes;
        default: *size = 0; return nullptr;
    }
}
int LoadBuffer(::lua_State* L, const char* b, std::size_t n, const char* name) {
    if (!SandboxBinary(b, n, name)) return luaL_loadbuffer(L, b, n, name);
    SpaceFirst chunk{b, n, 0};
    return lua_load(L, &ReadSpaceFirst, &chunk, name);
}
// lua_dobuffer for a blocked binary chunk: lauxlib's aux_do + callalert (an error goes to _ALERT, else to stderr).
int DoBlockedBuffer(::lua_State* L, const char* b, std::size_t n, const char* name) {
    SpaceFirst chunk{b, n, 0};
    int status = lua_load(L, &ReadSpaceFirst, &chunk, name);
    if (status == 0) status = lua_pcall(L, 0, LUA_MULTRET, 0);
    if (status != 0) {
        lua_getglobal(L, "_ALERT");
        if (lua_isfunction(L, -1)) {
            lua_insert(L, -2);
            lua_call(L, 1, 0);
        } else {
            std::fprintf(stderr, "%s\n", lua_tostring(L, -2));
            lua_pop(L, 2);
        }
    }
    return status;
}
inline lua_State* W(::lua_State* L) { return reinterpret_cast<lua_State*>(L); }
inline cGZLua5Thread*& Slot(::lua_State* L) { return reinterpret_cast<cGZLua5Thread**>(L)[-1]; }

class RealApi final : public ILuaApi {
public:
    int gettop(lua_State* L) override { return lua_gettop(R(L)); }
    void settop(lua_State* L, int i) override { lua_settop(R(L), i); }
    void pushvalue(lua_State* L, int i) override { lua_pushvalue(R(L), i); }
    void remove(lua_State* L, int i) override { lua_remove(R(L), i); }
    void insert(lua_State* L, int i) override { lua_insert(R(L), i); }
    void replace(lua_State* L, int i) override { lua_replace(R(L), i); }
    void xmove(lua_State* from, lua_State* to, int n) override { lua_xmove(R(from), R(to), n); }
    int checkstack(lua_State* L, int n) override { return lua_checkstack(R(L), n); }
    int type(lua_State* L, int i) override { return lua_type(R(L), i); }
    const char* type_name(lua_State* L, int tp) override { return lua_typename(R(L), tp); }
    int isnumber(lua_State* L, int i) override { return lua_isnumber(R(L), i); }
    int isstring(lua_State* L, int i) override { return lua_isstring(R(L), i); }
    int iscfunction(lua_State* L, int i) override { return lua_iscfunction(R(L), i); }
    int isuserdata(lua_State* L, int i) override { return lua_isuserdata(R(L), i); }
    int equal(lua_State* L, int a, int b) override { return lua_equal(R(L), a, b); }
    int rawequal(lua_State* L, int a, int b) override { return lua_rawequal(R(L), a, b); }
    int lessthan(lua_State* L, int a, int b) override { return lua_lessthan(R(L), a, b); }
    double tonumber(lua_State* L, int i) override { return lua_tonumber(R(L), i); }
    int toboolean(lua_State* L, int i) override { return lua_toboolean(R(L), i); }
    const char* tostring(lua_State* L, int i) override { return lua_tostring(R(L), i); }
    std::size_t strlen(lua_State* L, int i) override { return lua_strlen(R(L), i); }
    lua_CFunction tocfunction(lua_State* L, int i) override { return reinterpret_cast<lua_CFunction>(lua_tocfunction(R(L), i)); }
    void* touserdata(lua_State* L, int i) override { return lua_touserdata(R(L), i); }
    lua_State* tothread(lua_State* L, int i) override { return W(lua_tothread(R(L), i)); }
    void pushnil(lua_State* L) override { lua_pushnil(R(L)); }
    void pushnumber(lua_State* L, double n) override { lua_pushnumber(R(L), n); }
    void pushlstring(lua_State* L, const char* s, std::size_t n) override { lua_pushlstring(R(L), s, n); }
    void pushstring(lua_State* L, const char* s) override { lua_pushstring(R(L), s); }
    void pushcclosure(lua_State* L, lua_CFunction f, int n) override { lua_pushcclosure(R(L), reinterpret_cast<::lua_CFunction>(f), n); }
    void pushboolean(lua_State* L, int b) override { lua_pushboolean(R(L), b); }
    void pushlightuserdata(lua_State* L, void* p) override { lua_pushlightuserdata(R(L), p); }
    void* newuserdata(lua_State* L, std::size_t n) override { return lua_newuserdata(R(L), n); }
    void gettable(lua_State* L, int i) override { lua_gettable(R(L), i); }
    void rawget(lua_State* L, int i) override { lua_rawget(R(L), i); }
    void rawgeti(lua_State* L, int i, int n) override { lua_rawgeti(R(L), i, n); }
    void newtable(lua_State* L) override { lua_newtable(R(L)); }
    void getfenv(lua_State* L, int i) override { lua_getfenv(R(L), i); }
    int getmetatable(lua_State* L, int i) override { return lua_getmetatable(R(L), i); }
    void settable(lua_State* L, int i) override { lua_settable(R(L), i); }
    void rawset(lua_State* L, int i) override { lua_rawset(R(L), i); }
    void rawseti(lua_State* L, int i, int n) override { lua_rawseti(R(L), i, n); }
    int setfenv(lua_State* L, int i) override { return lua_setfenv(R(L), i); }
    int setmetatable(lua_State* L, int i) override { return lua_setmetatable(R(L), i); }
    void call(lua_State* L, int nargs, int nresults) override { lua_call(R(L), nargs, nresults); }
    int pcall(lua_State* L, int nargs, int nresults, int errfunc) override { return lua_pcall(R(L), nargs, nresults, errfunc); }
    int dofile(lua_State* L, const char* file) override { return lua_dofile(R(L), file); }
    int dostring(lua_State* L, const char* s) override { return dobuffer(L, s, std::strlen(s), s); }
    int dobuffer(lua_State* L, const char* b, std::size_t n, const char* name) override {
        return SandboxBinary(b, n, name) ? DoBlockedBuffer(R(L), b, n, name) : lua_dobuffer(R(L), b, n, name);
    }
    int load(lua_State* L, lua_Chunkreader reader, void* data, const char* name) override {
        return lua_load(R(L), reinterpret_cast<::lua_Chunkreader>(reader), data, name);
    }
    int loadfile(lua_State* L, const char* file) override { return luaL_loadfile(R(L), file); }
    int loadbuffer(lua_State* L, const char* b, std::size_t n, const char* name) override { return LoadBuffer(R(L), b, n, name); }
    // cISCLua::Error ignores its message: lua_error raises the value on top of the stack (lua-host.md 5, slot 65).
    int error(lua_State* L, const char*) override { return lua_error(R(L)); }
    int next(lua_State* L, int i) override { return lua_next(R(L), i); }
    void concat(lua_State* L, int n) override { lua_concat(R(L), n); }
    int ref(lua_State* L, int t) override { return luaL_ref(R(L), t); }
    void unref(lua_State* L, int t, int r) override { luaL_unref(R(L), t, r); }
    int yield(lua_State* L, int nresults) override { return lua_yield(R(L), nresults); }

    lua_State* open() override {
        ::lua_State* L = lua_open();
        if (L) Slot(L) = nullptr;
        if (L) OpenStates()[L] = OpenState{};
        return W(L);
    }
    void close(lua_State* L) override {
        OpenStates().erase(R(L));
        lua_close(R(L));
    }
    void openlib(lua_State* L, int lib) override {
        if (auto found = OpenStates().find(R(L)); found != OpenStates().end() && lib >= 0 && lib < 8) found->second.libs |= 1u << lib;
        switch (lib) {
            case 0: luaopen_base(R(L)); SandboxLibrary(R(L), 0); break;
            case 1: luaopen_io(R(L)); SandboxLibrary(R(L), 1); break;
            case 2: luaopen_string(R(L)); SandboxLibrary(R(L), 2); break;
            case 3: luaopen_math(R(L)); SandboxLibrary(R(L), 3); break;
            case 4: luaopen_debug(R(L)); break;
            case 5: luaopen_table(R(L)); break;
            default: break;
        }
    }
    int getgccount(lua_State* L) override { return lua_getgccount(R(L)); }
    int getgcthreshold(lua_State* L) override { return lua_getgcthreshold(R(L)); }
    void setgcthreshold(lua_State* L, int n) override { lua_setgcthreshold(R(L), n); }
    lua_State* newthread(lua_State* L) override {
        ::lua_State* thread = lua_newthread(R(L));
        if (thread) Slot(thread) = nullptr;
        return W(thread);
    }
    int resume(lua_State* L, int nargs) override { return lua_resume(R(L), nargs); }
    bool getstack(lua_State* L, int level) override {
        lua_Debug scratch;
        return lua_getstack(R(L), level, &scratch) != 0;
    }
    int ccalls(lua_State* L) override { return RealLuaCcalls(R(L)); }
    lua_State* main_state(lua_State* L) override { return W(RealLuaMainThread(R(L))); }
    cGZLua5Thread* get_thread_slot(lua_State* L) override { return Slot(R(L)); }
    void set_thread_slot(lua_State* L, cGZLua5Thread* thread) override { Slot(R(L)) = thread; }
    void pushfstring(lua_State* L, const char* fmt, int arg) override { lua_pushfstring(R(L), fmt, arg); }
    void lerror(lua_State* L, const char* msg) override { luaL_error(R(L), "%s", msg); }
    void checktype(lua_State* L, int narg, int t) override { luaL_checktype(R(L), narg, t); }
    void typerror(lua_State* L, int narg, const char* tname) override { luaL_typerror(R(L), narg, tname); }
};

}  // namespace

void SandboxOpenStates() {
    if (!native::DllModsOn().luaSandbox) return;
    for (auto& [L, state] : OpenStates()) {
        if (state.sandboxed) continue;
        for (int lib = 0; lib < 4; ++lib)
            if (state.libs & (1u << lib)) SandboxLibrary(L, lib);
        state.sandboxed = true;
    }
}

ILuaApi* RealLuaApi() {
    static RealApi api;
    return &api;
}

void RealLuaSetHook(lua_State* L, void (*hook)(lua_State*, void*), int mask) {
    lua_sethook(R(L), reinterpret_cast<lua_Hook>(hook), mask, 0);
}
void RealLuaGetInfo(lua_State* L, const char* what, void* ar) { lua_getinfo(R(L), what, static_cast<lua_Debug*>(ar)); }
bool RealLuaGetStack(lua_State* L, int level, void* ar) { return lua_getstack(R(L), level, static_cast<lua_Debug*>(ar)) != 0; }
bool RealLuaNoCCalls(lua_State* L) { return RealLuaCcalls(R(L)) == 0; }

}  // namespace lua5
