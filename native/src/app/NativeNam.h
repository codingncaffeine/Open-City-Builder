// NativeNam — what the Network Addon Mod's DLL (NAM.dll) changes in the Windows game, written natively (phase 11a step 4).
// On Windows the DLL patches the 1.1.641 exe when the player copies it into the top level of a Plugins folder, and reads
// NAM.ini beside it. Here the same file switches the same behaviors on: the DLL is never loaded, only found, and NAM.ini
// is read with the DLL's own rules (section [NAM], a key flips its default only when written as the opposite "true" or
// "false"). Reference for what each behavior does: the LGPL nam-dll sources (version 1.4.2); the code is our own.
#pragma once

#include <filesystem>
#include <string>

#include "sc4/NamSettings.h"

namespace native {

// The behaviors in force: null when no NAM.dll is in a Plugins folder (the retail game). Found once, on first use, after
// the app knows its folders.
const NamSettings* Nam();

// The first file with this lower-case name (any letter case on disk) at the top level of a Plugins folder: the player's
// own folder first, then the installers' default folder, then the game's; empty when none. Windows DLLs are found this way.
std::filesystem::path FindPluginFile(const std::string& lowerName);

// The version the native behaviors follow, given to NAM's scripts as the Lua global nam_dll_version.
inline constexpr const char* kNamDllVersion = "1.4.2";

// Subscribes to the city's "init done" message (0x26d31ec1): when NAM is on, sets nam_dll_version in the city's advisor
// scripts, as the DLL does; and points the game code's NamOn() at Nam(). Call once the message server exists.
void InstallNam();

}  // namespace native
