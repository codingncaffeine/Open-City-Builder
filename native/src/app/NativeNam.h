// NativeNam — what the Network Addon Mod's DLL (NAM.dll) changes in the Windows game, written natively (phase 11a step 4).
// On Windows the DLL patches the 1.1.641 exe when the player copies it into the top level of a Plugins folder, and reads
// NAM.ini beside it. Here the same file switches the same behaviors on: the DLL is never loaded, only found, and NAM.ini
// is read with the DLL's own rules (section [NAM], a key flips its default only when written as the opposite "true" or
// "false"). Reference for what each behavior does: the LGPL nam-dll sources (version 1.4.2); the code is our own.
#pragma once

namespace native {

struct NamSettings {
    bool keyboardShortcuts = true;          // EnableKeyboardShortcuts: monorail, one-way road, dirt road, ground highway keys
    bool diagonalStreets = true;            // EnableDiagonalStreets: streets drag diagonally like roads
    bool disableAutoconnect = true;         // DisableAutoconnect: streets and RHW stop connecting to what they cross
    bool tunnels = true;                    // EnableTunnels: tunnels for RHW, streets and light rail
    bool reduceFerryBridgeHeight = true;    // ReduceFerryBridgeHeight: ferries pass under bridges 20 m high
    bool rul2Engine = true;                 // EnableRUL2EnginePatch: the hashed RUL2 override engine
    bool networkSlopes = true;              // EnableNetworkSlopePatch
    bool flexPuzzlePieces = true;           // EnableFlexPuzzlePiecePatch
    bool commuteLoop = true;                // EnableCommuteLoopPatch: no eternal commute loop
    bool dirtRoadAccess = false;            // EnableDirtRoadAccessPatch
    bool verticalPathSeparation = true;     // EnableVerticalPathSeparationPatch: no path jumping between levels
    bool dualNetworkTransit = false;        // EnableDualNetworkTransitPatch
    bool transportMenu = true;              // EnableTransportMenuPatch: seaports and airports in the transport menu
    bool bridgeShoreAbutment = true;        // EnableBridgeShoreAbutmentPatch
    bool bridgeFarAbutmentClearance = true; // EnableBridgeFarAbutmentClearancePatch
    bool parallelBridges = false;           // EnableParallelBridgesPatch
    bool dirtRoadRegionalTransportMap = true;   // EnableDirtRoadRegionalTransportMapPatch
};

// The behaviors in force: null when no NAM.dll is in a Plugins folder (the retail game). Found once, on first use, after
// the app knows its folders.
const NamSettings* Nam();

// The version the native behaviors follow, given to NAM's scripts as the Lua global nam_dll_version.
inline constexpr const char* kNamDllVersion = "1.4.2";

// Subscribes to the city's "init done" message (0x26d31ec1): when NAM is on, sets nam_dll_version in the city's advisor
// scripts, as the DLL does. Call once the message server exists.
void InstallNam();

}  // namespace native
