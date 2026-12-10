// The Lua 5.0 interpreter behind lua5::ILuaApi (see RealLuaApi.cpp).
#pragma once
#include "lua/Lua5Thread.h"

namespace lua5 {

ILuaApi* RealLuaApi();
// memo.lua-sandbox.dll: sandboxes the Lua states opened before the DLLs were found (a state opened later is sandboxed as it
// opens its libraries).
void SandboxOpenStates();

// The debug API calls the script server's host makes (cGZLuaScriptServer: the auto-yield line hook and the breakpoint
// check). `ar` points at storage for a lua_Debug (the server's LuaDebug has the same layout through currentline).
void RealLuaSetHook(lua_State* L, void (*hook)(lua_State*, void*), int mask);   // lua_sethook(L, hook, mask, 0)
void RealLuaGetInfo(lua_State* L, const char* what, void* ar);                   // lua_getinfo
bool RealLuaGetStack(lua_State* L, int level, void* ar);                         // lua_getstack
bool RealLuaNoCCalls(lua_State* L);                                              // lua_State::nCcalls == 0

}  // namespace lua5
