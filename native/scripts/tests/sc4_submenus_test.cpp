// memo.submenus.dll written natively (sc4/Submenus.cpp): a toolbar button's submenu layers, the duplicate / hidden item filter
// and the building sorting of the top-level menus.
#include <cstdio>
#include <vector>

#include "sc4/DllMods.h"
#include "sc4/Exemplar.h"
#include "sc4/SCPropertyHelp.h"
#include "sc4/Submenus.h"

using namespace sc4;

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

cSCResExemplar* Building(std::vector<std::uint32_t> groups) {
    auto* exemplar = new cSCResExemplar();
    exemplar->AddRef();
    cSCPropertyHelp::SetPropertyValue(exemplar->AsISCPropertyHolder(), 0xaa1dd396, groups);
    return exemplar;
}
}  // namespace

int main() {
    static native::DllMods mods;
    mods.submenus = true;
    native::g_dllModsHook = +[] { return static_cast<const native::DllMods*>(&mods); };
    CHECK(submenus::On());
    submenus::BeginCityInit(false);   // no resource manager: only the toolbar buttons are reachable
    submenus::FinishCityInit();

    // ---- getMenuLayer: the toolbar button walks back up its submenu layers ------------------------------------------------
    constexpr std::uint32_t kPolice = 0x37, kA = 0x11111111, kB = 0x22222222;
    CHECK(submenus::ReopenLayer(0, kPolice) == kPolice);           // nothing stored: the toolbar menu itself
    submenus::StoreMenuLayer(kPolice, kA);
    submenus::StoreMenuLayer(kPolice, kB);
    submenus::StoreMenuLayer(kPolice, kB);                         // the same top is not stored twice
    CHECK(submenus::ReopenLayer(0, kPolice) == kB);                // closed menu: the newest layer again
    CHECK(submenus::ReopenLayer(kB, kPolice) == kA);               // that layer open: its parent
    CHECK(submenus::ReopenLayer(kA, kPolice) == kPolice);          // then the toolbar menu
    CHECK(submenus::ReopenLayer(kPolice, kPolice) == 0);           // the toolbar menu open: close it
    CHECK(submenus::ReopenLayer(0x35, 0x40) == 0x40);              // another tree: the button as pressed

    // ---- the item filter: a second exemplar with the same instance is left out, except NAM's controller marker -------------
    submenus::ClearItemIds();
    CHECK(!submenus::DiscardItem(0x1234));
    CHECK(submenus::DiscardItem(0x1234));
    CHECK(!submenus::DiscardItem(0x6a47ffff) && !submenus::DiscardItem(0x6a47ffff));
    submenus::ClearItemIds();
    CHECK(!submenus::DiscardItem(0x1234));                         // each list starts empty

    // ---- the top-level sorting (no submenus installed): power and reward by rule, garbage by the occupant groups ----------
    cSCResExemplar* plant = Building({0x1400});
    cSCResExemplar* park = Building({0x1006});
    submenus::Current().lastVirtualButton = 0x35;
    CHECK(submenus::BuildingInMenu(plant->AsISCPropertyHolder()) == 1);
    CHECK(submenus::BuildingInMenu(park->AsISCPropertyHolder()) == 0);
    submenus::Current().lastVirtualButton = 0x40;
    CHECK(submenus::BuildingInMenu(plant->AsISCPropertyHolder()) == 2);
    submenus::Current().lastVirtualButton = 0x3;
    CHECK(submenus::BuildingInMenu(park->AsISCPropertyHolder()) == 1);
    // a submenu no toolbar button reaches holds nothing
    submenus::Current().lastVirtualButton = submenus::kVirtualSubmenuButton;
    submenus::Current().occupantGroup = 0x4b465151;   // dirty energy
    CHECK(submenus::BuildingInMenu(plant->AsISCPropertyHolder()) == 0);
    // a locked reward marked Item Button Class 8 is shown inside a submenu only
    cSCPropertyHelp::SetPropertyValue(park->AsISCPropertyHolder(), submenus::kItemButtonClassProp, submenus::kClassBuildingUnhide);
    CHECK(submenus::UnhideInSubmenu(park->AsISCPropertyHolder()));
    submenus::Current().lastVirtualButton = 0x3;
    CHECK(!submenus::UnhideInSubmenu(park->AsISCPropertyHolder()));
    plant->Release();
    park->Release();

    native::g_dllModsHook = nullptr;
    CHECK(!submenus::On());
    std::printf(failures == 0 ? "sc4_submenus_test: ok\n" : "sc4_submenus_test: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
