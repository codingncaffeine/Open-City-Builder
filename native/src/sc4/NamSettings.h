// NamSettings — the behaviors of the Network Addon Mod's DLL (NAM.dll) that the game code carries natively (phase 11a
// step 4), each behind its switch; set by the app (app/NativeNam.cpp) when NAM.dll sits in a Plugins folder, read from
// NAM.ini beside it. Without NAM the hook answers null and the game is the retail one.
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

inline const NamSettings* (*g_namSettingsHook)() = nullptr;

// The NAM behaviors in force, or null (no NAM.dll): game code tests a field, e.g. `if (auto* nam = NamOn(); nam && nam->tunnels)`.
inline const NamSettings* NamOn() { return g_namSettingsHook ? g_namSettingsHook() : nullptr; }

// The network types a lot counts as road access, and the low-priority ones a placed lot faces (bit = network type): road,
// street, avenue, one-way road; NAM.dll's dirt road access (Windows 006c1bd1, 006c1726, 004be6dc, 004be70b) adds the dirt
// road (RHW).
inline unsigned MotorizedNetworkMask() {
    const NamSettings* nam = NamOn();
    return nam && nam->dirtRoadAccess ? 0x449u | 0x800u : 0x449u;
}
inline unsigned LowPriorityFacingNetworkMask() {
    const NamSettings* nam = NamOn();
    return nam && nam->dirtRoadAccess ? 0x408u | 0x800u : 0x408u;
}

}  // namespace native
