// cSC4RegionalTerrainView (GOG Windows vtable 0x00ab8cb8, 0x14 bytes): the region screen renderer's first view object
// (AddViewObject(view, 0, 0) in cSC4WinRegionScreen::InitApplicationServices, 0x007acc90). Its Update lays one quad over the
// whole region at the regional terrain map's height, under the map tiles (priority 1000). The render state writes depth and
// blends Zero / One, so it changes no pixel: it gives anything 3D drawn later on the region screen a ground to sort against.
//
// GOG Windows addresses (Mac i386 names): constructor 0x007ac7d0, Update 0x007ab630.
#pragma once

#include <cstdint>

#include "sc4/PackedRenderState.h"
#include "sc4/Render3D.h"

namespace sc4 {

class cSC4RegionalTerrainMap;

// SL::spTerrainMap while the region screen is up: its regional terrain map (null otherwise).
cSC4RegionalTerrainMap* RegionalTerrainMapService();
void SetRegionalTerrainMapService(cSC4RegionalTerrainMap* map);

// Vertex format 1 (position, diffuse colour as bytes b, g, r, a).
struct RegionalTerrainVertex {
    float x = 0, y = 0, z = 0;
    std::uint8_t b = 0, g = 0, r = 0, a = 0;
};
static_assert(sizeof(RegionalTerrainVertex) == 16, "vertex format 1 is 16 bytes");

class cSC4RegionalTerrainView final : public cISC4ViewObject3D {
public:
    cSC4RegionalTerrainView();                                 // @ 0x007ac7d0
    ~cSC4RegionalTerrainView() = default;

    bool QueryInterface(std::uint32_t iid, void** out) override;
    std::uint32_t AddRef() override { return ++refs_; }
    std::uint32_t Release() override;

    void DrawViewObject(SC4DrawContext& context) override { Update(&context); }
    bool Update(SC4DrawContext* context);                      // @ 0x007ab630

    // The quad Update draws for a map (for the tests).
    static void BuildQuad(const cSC4RegionalTerrainMap& map, RegionalTerrainVertex (&out)[4]);
    const cSC4PackedRenderState& RenderState() const { return state_; }

private:
    std::uint32_t refs_ = 0;
    cSC4PackedRenderState state_{0, 0};                        // +0x0c
    bool reported_ = false;                                    // (port: the SC4_REGIONDEBUG line is printed once)
};

}  // namespace sc4
