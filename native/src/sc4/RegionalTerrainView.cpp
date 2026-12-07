#include "sc4/RegionalTerrainView.h"

#include "sc4/DrawContext.h"
#include "sc4/RegionalTerrainMap.h"

#include <cstdio>
#include <cstdlib>

namespace sc4 {

namespace {
cSC4RegionalTerrainMap* g_terrainMap = nullptr;
}
cSC4RegionalTerrainMap* RegionalTerrainMapService() { return g_terrainMap; }
void SetRegionalTerrainMapService(cSC4RegionalTerrainMap* map) { g_terrainMap = map; }

// Colour and depth written, depth test on (function 7: always), no alpha test, blend on with Zero / One, no texture stage,
// no culling; the alpha function, its reference and the two texture environments "don't care".
cSC4RegionalTerrainView::cSC4RegionalTerrainView() {
    state_.PackRenderState(true, true, true, false, true, 0, false, 7, 0, 1, -1, -1.0f, -1, -1);
}

bool cSC4RegionalTerrainView::QueryInterface(std::uint32_t iid, void** out) {   // cSC4ViewObject3D's (0x005bcb40)
    if (!out || iid != 1) return false;
    *out = static_cast<cISC4ViewObject3D*>(this);
    AddRef();
    return true;
}

std::uint32_t cSC4RegionalTerrainView::Release() {
    if (refs_ > 1) return --refs_;
    delete this;
    return 0;
}

// Corners (0, h, 0), (0, h, depth), (width, h, depth), (width, h, 0) with h = the map's MinHeight (vslot 0x54), width and depth
// = the cell counts (vslots 0x1c / 0x20) times the cell width (vslot 0x18); colour bytes 00 00 40 ff.
void cSC4RegionalTerrainView::BuildQuad(const cSC4RegionalTerrainMap& map, RegionalTerrainVertex (&out)[4]) {
    const float height = map.MinHeight();
    const float width = static_cast<float>(map.CellCountX()) * map.CellWidth();
    const float depth = static_cast<float>(map.CellCountZ()) * map.CellWidth();
    out[0] = {0.0f, height, 0.0f, 0, 0, 0x40, 0xff};
    out[1] = {0.0f, height, depth, 0, 0, 0x40, 0xff};
    out[2] = {width, height, depth, 0, 0, 0x40, 0xff};
    out[3] = {width, height, 0.0f, 0, 0, 0x40, 0xff};
}

// The original reads SL::spTerrainMap without a check: the view only lives while the region screen's map does.
bool cSC4RegionalTerrainView::Update(SC4DrawContext* context) {
    cSC4RegionalTerrainMap* map = g_terrainMap;
    context->SetRenderState(state_);
    if (!map) return true;
    RegionalTerrainVertex quad[4];
    BuildQuad(*map, quad);
    if (!reported_ && std::getenv("SC4_REGIONDEBUG")) {   // dev: the first quad this view draws
        reported_ = true;
        std::printf("region: terrain view quad at height %.1f, %.0f x %.0f\n", static_cast<double>(quad[0].y), static_cast<double>(quad[2].x),
                    static_cast<double>(quad[2].z));
    }
    context->SetVertexBuffer(1, 4, quad);
    context->DrawPrims(6, 0, 4);   // a triangle fan
    return true;
}

}  // namespace sc4
