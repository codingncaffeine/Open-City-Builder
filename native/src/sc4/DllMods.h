// DllMods — the community DLLs besides NAM.dll (sc4/NamSettings.h) whose behaviors the game code carries natively (phase
// 11c): the Colossus Addon Mod's SC4SIM.dll and the platform DLLs its package lists. On Windows each DLL patches the 1.1.641
// exe when the player copies it into the top level of a Plugins folder; here the same file switches the same behavior on
// (app/NativeDllMods.cpp finds them and reads their .ini files). Without a file the field stays off and the game is the
// retail one.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace native {

// SC4SIM.ini's [SC4PowerPoleCustomization] [PowerPoles.NAME] style: pole prop instances by connected-heading mask
// (REG.* keys) and FAR heading (FAR-ratio.orient keys), and an optional pole spacing.
struct PowerPoleStyle {
    std::string name;
    std::uint32_t regular[16] = {};   // by heading mask (bit 0 X, 1 DP, 2 Z, 3 DN); 0 = the vanilla pole for the mask
    std::uint32_t far[16] = {};       // by FAR heading: ratio index (1.5, 2, 3, 6) * 4 + orient (XP, XN, ZP, ZN); 0 = none
    int maxCellsBetweenPoles = 0;     // InterPoleDistance (1-50); 0 = vanilla
};

// SC4SIM.dll 1.4.0's switches (SC4SIM.ini beside the DLL; mINI rules: section and key names in any letter case, booleans
// true/1/yes or false/0/no, anything else keeps the default).
struct SimSettings {
    bool advancedWater = true;      // [AdvancedWaterManagement] Enabled
    bool powerPoles = true;         // [SC4PowerPoleCustomization] Enabled
    bool crossZones = true;         // CrossZones: poles stand on empty zones and farm fields
    bool dezoneUnderPoles = true;   // DezoneUnderPoles: a new pole's cell loses its zone at the end of the drag
    bool dezoneFieldCells = true;   // DezoneFieldCells: also on farm fields (the field lot is demolished)
    bool debugLog = false;          // DebugLog
    int maxPointsPerDirection = 8;  // MaxPointsPerDirection, 1-15
    std::vector<PowerPoleStyle> styles;   // [PowerPoles.NAME] sections, in file order
    PowerPoleStyle farDefault;            // [PowerPoles.FAR]
    bool hasFarDefault = false;
};

struct DllMods {
    bool sim = false;                       // SC4SIM.dll
    SimSettings simSettings;
    bool transparentTextureFix = false;     // memo.transparent-texture-fix.dll
    bool submenus = false;                  // memo.submenus.dll
    bool queryUiHooks = false;              // SC4QueryUIHooks.dll
    bool luaSandbox = false;                // memo.lua-sandbox.dll
    bool luaSandboxAllowReadingFiles = false;   // memo.lua-sandbox.ini [LuaSandbox] AllowReadingFiles
    bool luaExtensions = false;             // _SC4LuaExtensions.dll
    bool customBudgetDepartments = false;   // CustomBudgetDepartments.dll
};

inline const DllMods* (*g_dllModsHook)() = nullptr;

// The DLL behaviors in force; all off before the app knows its folders and in the retail game.
inline const DllMods& DllModsOn() {
    static const DllMods kNone;
    const DllMods* mods = g_dllModsHook ? g_dllModsHook() : nullptr;
    return mods ? *mods : kNone;
}

}  // namespace native
