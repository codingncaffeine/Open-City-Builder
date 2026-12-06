// Zone colours over the terrain in the city view on the native Metal application. The original paints these through the
// overlay manager (cSTEOverlayManager decals, not wired natively yet): this draws one translucent quad per cell on the
// terrain, in the zone's drag colour - the zone grid's cells (the zones already placed) - through the recovered draw
// context as a view object after the terrain. The drag in progress is the terrain view's selection
// (sc4/TerrainSelection.cpp), as in the GOG Windows build.
#pragma once
#include <cstdint>

namespace sc4 { class cSC43DRender; class cSTETerrain; class cSC4ZoneManager; }

namespace native {

void AttachZoneOverlay(sc4::cSC43DRender& render, sc4::cSTETerrain& terrain);
void SetZoneOverlayManager(sc4::cSC4ZoneManager* zones);          // the zone grid to show (null: none)

}  // namespace native
