// NativeDllMods — the switch for the community DLLs besides NAM.dll (phase 11c): SC4SIM.dll (the Colossus Addon Mod's
// System Integration Module) and the platform DLLs its package lists, each found at the top of a Plugins folder; the
// game code reads the result through sc4/DllMods.h.
#pragma once

#include "sc4/DllMods.h"

namespace native {

// The SC4SIM.dll version whose features the native code carries (the player's SIM 4.0.2 package ships 1.4.0), answered by
// the Lua sim.version().
inline constexpr const char* kSimDllVersion = "1.4.0";

// The DLLs found (all off before the app knows its folders); searched once, on first use after that.
const DllMods* FoundDllMods();

// Points DllModsOn() at FoundDllMods() and subscribes to the city's "init done" message (SC4SIM's PostCityInit). Call once
// the message server exists.
void InstallDllMods();

}  // namespace native
