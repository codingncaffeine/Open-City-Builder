// The region screen's renderer objects: cSC4RegionalTerrainView (GOG Windows 0x007ac7d0 / 0x007ab630) and
// cSC4TiledScrollingCanvas (0x007b5ef0 Init, 0x007b3e80 ScrollTo, 0x007b2620 InvalidateRect, 0x007b2770 Render).
#include <cstdio>
#include <vector>

#include "gz/Buffer.h"
#include "sc4/RegionalTerrainMap.h"
#include "sc4/RegionalTerrainView.h"
#include "sc4/TiledScrollingCanvas.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

using namespace sc4;

namespace {

struct FakeGraphics final : IRender3DGraphicSystem {
    cGZBuffer* primary = nullptr;
    int created = 0;
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return 1; }
    std::uint32_t Release() override { return 1; }
    bool GetGraphicPorts(void** a, void** b) override { *a = *b = nullptr; return false; }
    cIGZBuffer* GetPrimaryBuffer() override { return primary; }
    bool CreateBuffer(cIGZBuffer** out) override {
        auto* buffer = new cGZBuffer();
        buffer->AddRef();
        *out = buffer;
        ++created;
        return true;
    }
};

// Fills each tile with a colour naming its canvas position: 0xff000000 | column << 8 | row (canvas space, 256-pixel tiles).
struct FakeSource final : ITiledScrollingCanvasSource {
    std::uint32_t refs = 1;
    std::vector<std::pair<int, int>> rendered;
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return ++refs; }
    std::uint32_t Release() override { return --refs; }
    void RenderTile(cIGZBuffer* buffer, int x, int y) override {
        rendered.emplace_back(x, y);
        const std::uint32_t colour = 0xff000000u | static_cast<std::uint32_t>(x / 256 + 8) << 8 | static_cast<std::uint32_t>(y / 256 + 8);
        buffer->Fill(colour, nullptr);
    }
};

}  // namespace

int main() {
    // ---- the terrain view: render state and quad
    {
        auto* view = new cSC4RegionalTerrainView();
        view->AddRef();
        const std::uint32_t state = view->RenderState().value;
        using namespace renderstate;
        CHECK((state & (kColorWrite | kDepthWrite | kDepthTest | kBlend)) == (kColorWrite | kDepthWrite | kDepthTest | kBlend));
        CHECK((state & (kAlphaTest | kTexture0 | kTexture1 | kCull)) == 0);
        CHECK(DepthFunc(state) == 7 && BlendSrc(state) == 0 && BlendDst(state) == 1);
        void* out = nullptr;
        CHECK(view->QueryInterface(1, &out) && out == static_cast<cISC4ViewObject3D*>(view));
        view->Release();
        CHECK(view->Release() == 0);

        // the map the region screen makes for a 3 x 2 region: 48 x 32 cells of 64 m at altitude 270
        cSC4RegionalTerrainMap map(270.0f, 0.0f, 3 * 0x10, 2 * 0x10, 64.0f);
        RegionalTerrainVertex quad[4];
        cSC4RegionalTerrainView::BuildQuad(map, quad);
        CHECK(quad[0].x == 0 && quad[0].y == 270.0f && quad[0].z == 0);
        CHECK(quad[1].x == 0 && quad[1].y == 270.0f && quad[1].z == 2048.0f);
        CHECK(quad[2].x == 3072.0f && quad[2].y == 270.0f && quad[2].z == 2048.0f);
        CHECK(quad[3].x == 3072.0f && quad[3].y == 270.0f && quad[3].z == 0);
        for (const RegionalTerrainVertex& v : quad) CHECK(v.b == 0 && v.g == 0 && v.r == 0x40 && v.a == 0xff);
    }

    // ---- the canvas
    FakeGraphics graphics;
    graphics.primary = new cGZBuffer();
    graphics.primary->AddRef();
    graphics.primary->Init(600, 500, cGZBufferColorType{kBufferColorXRGB8888, 32});
    SetGraphicSystemService(&graphics);
    FakeSource source;
    auto* canvas = new cSC4TiledScrollingCanvas();
    canvas->AddRef();
    void* asCanvas = nullptr;
    CHECK(canvas->QueryInterface(kGZIID_cSC4TiledScrollingCanvas, &asCanvas) && asCanvas == static_cast<cISC4ViewObject3D*>(canvas));
    canvas->Release();
    CHECK(canvas->Init(600, 500, 256, 256, &source));
    CHECK(canvas->Columns() == 4 && canvas->Rows() == 3 && canvas->Tiles().size() == 12 && graphics.created == 12);
    CHECK(source.refs == 2);
    for (const auto& tile : canvas->Tiles())
        CHECK(tile.buffer && tile.buffer->Width() == 256 && tile.buffer->Height() == 256 && tile.buffer->GetColorType().bitsPerPixel == 32 &&
              tile.dirty);

    cGZBuffer target;
    target.Init(600, 500, cGZBufferColorType{kBufferColorXRGB8888, 32});
    CHECK(canvas->Render(&target, 0, 0));
    CHECK(source.rendered.size() == 12 && source.rendered[5] == std::make_pair(256, 256));   // row 1, column 1
    for (const auto& tile : canvas->Tiles()) CHECK(!tile.dirty);
    CHECK((target.GetPixel(0, 0) & 0xffffff) == 0x0808 && (target.GetPixel(300, 300) & 0xffffff) == 0x0909);

    // A scroll of one column and a few pixels: the grid turns, only the column that wrapped round is drawn again.
    const cIGZBuffer* second = canvas->Tiles()[1].buffer;
    canvas->ScrollTo(300, 10);
    CHECK(canvas->OriginColumn() == 1 && canvas->OriginRow() == 0 && canvas->OffsetX() == 44 && canvas->OffsetY() == 10);
    CHECK(canvas->Tiles()[0].buffer == second);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) CHECK(canvas->Tiles()[std::size_t(r * 4 + c)].dirty == (c == 3));
    source.rendered.clear();
    canvas->Render(&target, 0, 0);
    CHECK((source.rendered == std::vector<std::pair<int, int>>{{1024, 0}, {1024, 256}, {1024, 512}}));
    // the screen's (0, 0) shows canvas point (300, 10): canvas column 1, row 0; (300, 300) shows (600, 310): column 2, row 1
    CHECK((target.GetPixel(0, 0) & 0xffffff) == 0x0908 && (target.GetPixel(300, 300) & 0xffffff) == 0x0a09);

    // InvalidateRect is in canvas space from the grid's first tile: (300, 0)-(301, 1) is tile (0, 0) now.
    canvas->InvalidateRect(cRZRect{300, 0, 301, 1});
    for (std::size_t i = 0; i < 12; ++i) CHECK(canvas->Tiles()[i].dirty == (i == 0));
    canvas->InvalidateRect(cRZRect{-5000, -5000, 5000, 5000});   // clamped to the grid
    for (const auto& tile : canvas->Tiles()) CHECK(tile.dirty);

    // A jump of the grid's size or more redraws everything; a negative position rounds down.
    canvas->Render(&target, 0, 0);
    canvas->ScrollTo(-1, -257);
    CHECK(canvas->OriginColumn() == -1 && canvas->OriginRow() == -2 && canvas->OffsetX() == 255 && canvas->OffsetY() == 255);
    canvas->Render(&target, 0, 0);
    canvas->ScrollTo(5000, 0);
    for (const auto& tile : canvas->Tiles()) CHECK(tile.dirty);

    CHECK(canvas->Shutdown() && canvas->Tiles().empty() && source.refs == 1);
    canvas->Release();
    graphics.primary->Release();
    SetGraphicSystemService(nullptr);

    if (failures == 0) std::printf("sc4_regionalterrainview: ok\n");
    return failures ? 1 : 0;
}
