// NativeLuaExtensions — _SC4LuaExtensions.dll's Lua functions, natively (phase 11c), on when the DLL is in a Plugins folder.
#pragma once

namespace native {

// Hooks the package script loader and the Lua script server, hears city init / shutdown and the two Maxis Lua debug text
// cheats. Call once the message server and the cheat code manager exist, after InstallDllMods().
void InstallLuaExtensions();

}  // namespace native
