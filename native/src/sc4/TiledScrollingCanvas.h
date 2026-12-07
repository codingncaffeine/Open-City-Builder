// cSC4TiledScrollingCanvas (GOG Windows vtable 0x00ab9630, 0x44 bytes): the region map as a grid of tile buffers that
// scrolls by rotating the grid. It is a view object of the region screen's renderer (AddViewObject(canvas, 0, 1000)): the
// renderer's pre-static pass calls Update, which blits every tile into the screen's buffer, re-rendering the dirty ones
// through the source (cSC4WinRegionView::RenderTile) first.
//
// GOG Windows addresses (Mac i386 names): QueryInterface 0x007b23e0, Init 0x007b5ef0, Shutdown 0x007b5350,
// ScrollTo 0x007b3e80, InvalidateRect 0x007b2620, Render 0x007b2770, Update 0x007b28b0; Invalidate is inlined into the
// region view (Mac i386 0x004fe956).
#pragma once

#include <cstdint>
#include <vector>

#include "sc4/Render3D.h"
#include "sc4/WinRegionView.h"

class cIGZBuffer;

namespace sc4 {

constexpr std::uint32_t kGZIID_cSC4TiledScrollingCanvas = 0xc989f960;

// The view object and the region view's canvas seam are one object: both bases answer the one reference count.
class cSC4TiledScrollingCanvas final : public ITiledScrollingCanvas, public cISC4ViewObject3D {
public:
    struct cTile {                       // 8 bytes in the original
        cIGZBuffer* buffer = nullptr;    // +0 (one reference)
        // +4. The original never sets it for a new tile (Mac i386 cTile() writes only the pointer; the GOG Windows resize copies
        // a stack value whose flag byte is unwritten); the port starts a tile dirty, so it is drawn on first use. The region view
        // invalidates every tile while its screen starts (PutCitiesInView -> ClearCities) in any case.
        bool dirty = true;
    };

    cSC4TiledScrollingCanvas() = default;
    ~cSC4TiledScrollingCanvas();

    bool QueryInterface(std::uint32_t iid, void** out) override;
    std::uint32_t AddRef() override { return ++refs_; }
    std::uint32_t Release() override;

    // ITiledScrollingCanvas
    bool Init(int width, int height, int tileWidth, int tileHeight, ITiledScrollingCanvasSource* source) override;
    bool Shutdown() override;
    void ScrollTo(int x, int y) override;
    void InvalidateRect(const cRZRect& rect) override;
    void InvalidateAllTiles() override;

    // cISC4ViewObject3D
    void DrawViewObject(SC4DrawContext& context) override { Update(&context); }
    bool Update(SC4DrawContext* context);
    // Blits every tile into `target` at the scroll position plus (x, y), clipped to the canvas, rendering the dirty ones.
    bool Render(cIGZBuffer* target, int x, int y);

    // for the tests
    const std::vector<cTile>& Tiles() const { return tiles_; }
    int Columns() const { return columns_; }
    int Rows() const { return rows_; }
    int OriginColumn() const { return originColumn_; }
    int OriginRow() const { return originRow_; }
    int OffsetX() const { return offsetX_; }
    int OffsetY() const { return offsetY_; }

private:
    std::uint32_t refs_ = 0;
    std::vector<cTile> tiles_;                       // +0x0c
    int originColumn_ = 0, originRow_ = 0;           // +0x18 / +0x1c the tile the top-left one shows
    int offsetX_ = 0, offsetY_ = 0;                  // +0x20 / +0x24 the scroll position inside that tile
    int tileWidth_ = 0, tileHeight_ = 0;             // +0x28 / +0x2c
    int columns_ = 0, rows_ = 0;                     // +0x30 / +0x34
    int width_ = 0, height_ = 0;                     // +0x38 / +0x3c
    ITiledScrollingCanvasSource* source_ = nullptr;  // +0x40 (one reference)
    bool reported_ = false;                          // (port: the SC4_REGIONDEBUG line is printed once)
};

}  // namespace sc4
