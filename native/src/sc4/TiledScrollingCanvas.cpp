#include "sc4/TiledScrollingCanvas.h"

#include "gz/Buffer.h"
#include "gz/DrawContext.h"
#include "render/gd/IGZGDriver.h"
#include "sc4/DrawContext.h"

#include <cstdio>
#include <cstdlib>

namespace sc4 {

namespace {
// The buffer lock the canvas draws under (GOG Windows 0x007b279b / 0x007b2893): write, through the draw context.
constexpr std::uint32_t kCanvasLockFlags = 0x8010;

// Division rounding towards minus infinity, as the canvas computes tile indices (a negative remainder steps down one).
int FloorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value < 0 && quotient * divisor - value != 0) --quotient;
    return quotient;
}
}  // namespace

cSC4TiledScrollingCanvas::~cSC4TiledScrollingCanvas() {
    // The deleting destructor (0x007b5300) releases the source and the tiles without shutting the tiles down.
    for (cTile& tile : tiles_)
        if (tile.buffer) tile.buffer->Release();
    if (source_) source_->Release();
}

bool cSC4TiledScrollingCanvas::QueryInterface(std::uint32_t iid, void** out) {   // @ 0x007b23e0
    if (!out) return false;
    if (iid == kGZIID_cSC4TiledScrollingCanvas || iid == 1) {
        *out = static_cast<cISC4ViewObject3D*>(this);
        AddRef();
        return true;
    }
    return false;
}

std::uint32_t cSC4TiledScrollingCanvas::Release() {
    if (refs_ > 1) return --refs_;
    delete this;
    return 0;
}

// Init (0x007b5ef0): one tile more than fits in each direction plus one for the partly scrolled edge, every tile a buffer of
// the screen's colour depth (16 bits: type 4; deeper: type 9 at 32 bits). A tile that cannot be made shuts the canvas down.
bool cSC4TiledScrollingCanvas::Init(int width, int height, int tileWidth, int tileHeight, ITiledScrollingCanvasSource* source) {
    tileWidth_ = tileWidth;
    tileHeight_ = tileHeight;
    width_ = width;
    height_ = height;
    columns_ = (width - 1) / tileWidth + 2;
    rows_ = (height - 1) / tileHeight + 2;
    if (source != source_) {
        if (source) source->AddRef();
        ITiledScrollingCanvasSource* previous = source_;
        source_ = source;
        if (previous) previous->Release();
    }
    IRender3DGraphicSystem* graphics = GraphicSystemService();   // SL::spGS
    cIGZBuffer* screen = graphics ? graphics->GetPrimaryBuffer() : nullptr;
    const bool deep = screen && screen->GetColorType().bitsPerPixel > 0x10;
    const cGZBufferColorType type{deep ? kBufferColorARGB8888 : kBufferColorXRGB1555, deep ? 0x20u : 0x10u};
    tiles_.resize(static_cast<std::size_t>(columns_ * rows_));
    for (cTile& tile : tiles_) {
        if (tile.buffer) {
            cIGZBuffer* old = tile.buffer;
            tile.buffer = nullptr;
            old->Release();
        }
        if (!graphics || !graphics->CreateBuffer(&tile.buffer) || !tile.buffer ||
            !tile.buffer->Init(static_cast<std::uint32_t>(tileWidth_), static_cast<std::uint32_t>(tileHeight_), type)) {
            Shutdown();
            return false;
        }
    }
    originColumn_ = originRow_ = 0;
    offsetX_ = offsetY_ = 0;
    return true;
}

bool cSC4TiledScrollingCanvas::Shutdown() {   // @ 0x007b5350
    for (cTile& tile : tiles_)
        if (tile.buffer) tile.buffer->Shutdown();
    for (cTile& tile : tiles_)
        if (tile.buffer) tile.buffer->Release();
    tiles_.clear();
    if (ITiledScrollingCanvasSource* source = source_) {
        source_ = nullptr;
        source->Release();
    }
    return true;
}

// ScrollTo (0x007b3e80): a move of less than the grid in both directions rotates the grid so the tiles still on screen keep
// their pictures; the ones that wrapped around are marked dirty. A bigger move marks every tile dirty.
void cSC4TiledScrollingCanvas::ScrollTo(int x, int y) {
    const int column = FloorDiv(x, tileWidth_);
    const int row = FloorDiv(y, tileHeight_);
    const int dx = column - originColumn_;
    const int dy = row - originRow_;
    if ((dx < 0 ? -dx : dx) < columns_ && (dy < 0 ? -dy : dy) < rows_) {
        std::vector<cTile> moved(tiles_.size());
        for (int r = 0; r < rows_; ++r) {
            for (int c = 0; c < columns_; ++c) {
                const int fromColumn = (c + dx + columns_) % columns_;
                const int fromRow = (rows_ + r + dy) % rows_;
                const cTile& from = tiles_[static_cast<std::size_t>(columns_ * fromRow + fromColumn)];
                cTile& to = moved[static_cast<std::size_t>(columns_ * r + c)];
                if (from.buffer) from.buffer->AddRef();
                to.buffer = from.buffer;
                to.dirty = from.dirty;
                if (c + dx != fromColumn || r + dy != fromRow) to.dirty = true;
            }
        }
        tiles_.swap(moved);
        for (cTile& tile : moved)
            if (tile.buffer) tile.buffer->Release();
    } else {
        for (cTile& tile : tiles_) tile.dirty = true;
    }
    originColumn_ = column;
    originRow_ = row;
    offsetX_ = x - column * tileWidth_;
    offsetY_ = y - row * tileHeight_;
}

// InvalidateRect (0x007b2620): the tiles under a rectangle of canvas space, clamped to the grid.
void cSC4TiledScrollingCanvas::InvalidateRect(const cRZRect& rect) {
    const int originX = originColumn_ * tileWidth_;
    const int originY = originRow_ * tileHeight_;
    int first = FloorDiv(rect.left - originX, tileWidth_);
    if (first < 1) first = 0;
    int top = FloorDiv(rect.top - originY, tileHeight_);
    if (top < 1) top = 0;
    int last = FloorDiv(rect.right - originX - 1, tileWidth_);
    if (columns_ - 1 <= last) last = columns_ - 1;
    int bottom = FloorDiv(rect.bottom - originY - 1, tileHeight_);
    if (rows_ - 1 <= bottom) bottom = rows_ - 1;
    for (int r = top; r <= bottom; ++r)
        for (int c = first; c <= last; ++c) tiles_[static_cast<std::size_t>(columns_ * r + c)].dirty = true;
}

void cSC4TiledScrollingCanvas::InvalidateAllTiles() {   // Mac i386 0x004fe956 (inlined into the region view on Windows)
    for (cTile& tile : tiles_) tile.dirty = true;
}

// Render (0x007b2770): under one lock of the target, each tile at its place on screen (the grid position less the scroll
// offset); a dirty tile is drawn again by the source first, at its place in canvas space. Each blit is clipped to the canvas
// moved by (x, y).
bool cSC4TiledScrollingCanvas::Render(cIGZBuffer* target, int x, int y) {
    const cRZRect clip{x, y, x + width_, y + height_};
    if (!target->Lock(static_cast<cIGZBuffer::eLockFlags>(kCanvasLockFlags))) return false;
    std::size_t index = 0;
    for (int r = 0; r < rows_; ++r) {
        for (int c = 0; c < columns_; ++c) {
            cTile& tile = tiles_[index++];
            const int left = tileWidth_ * c - offsetX_;
            const int top = tileHeight_ * r - offsetY_;
            const cRZRect destination{left, top, left + tileWidth_, top + tileHeight_};
            if (tile.dirty) {
                source_->RenderTile(tile.buffer, (originColumn_ + c) * tileWidth_, (originRow_ + r) * tileHeight_);
                tile.dirty = false;
            }
            target->Blt(tile.buffer, *tile.buffer->GetBufferArea(), destination, &clip);
        }
    }
    target->Unlock(static_cast<cIGZBuffer::eLockFlags>(kCanvasLockFlags));
    return true;
}

// Update (0x007b28b0, the renderer's view-object call): the UI camera, the screen's buffer through its draw context clipped to
// the renderer's viewport (the driver's viewport is bottom-up, the buffer's top-down), the tiles, then the 3D camera, the
// driver viewport and the draw context's render state as they were.
bool cSC4TiledScrollingCanvas::Update(SC4DrawContext* context) {
    cISC43DRender* renderer = context->Renderer();   // SL::spRenderer: the renderer this view object belongs to
    if (renderer) renderer->SetUICameraView();
    IRender3DGraphicSystem* graphics = context->GraphicSystem();
    cIGZBuffer* screen = graphics ? graphics->GetPrimaryBuffer() : nullptr;
    gd::cIGZGDriver* driver = context->Driver();
    std::uint32_t viewport[4] = {0, 0, 0, 0};
    if (driver) driver->GetViewport(viewport);
    cIGZBufferDrawTarget* drawTarget = nullptr;
    if (screen && screen->QueryInterface(kGZIID_cIGZBufferDrawTarget, reinterpret_cast<void**>(&drawTarget)) && drawTarget) {
        gz::cIGZDrawContext* draw = drawTarget->LockContext();
        const int bottom = static_cast<int>(screen->Height()) - static_cast<int>(viewport[3]);
        const int top = static_cast<int>(screen->Height()) - static_cast<int>(viewport[1]);
        if (!reported_ && std::getenv("SC4_REGIONDEBUG")) {   // dev: the first time this canvas draws
            reported_ = true;
            std::printf("region: canvas %d x %d tiles, clip %u %d %u %d\n", columns_, rows_, viewport[0], bottom, viewport[2], top);
        }
        draw->PushTransform();
        draw->ClipAbsolute(cRZRect{static_cast<int>(viewport[0]), bottom, static_cast<int>(viewport[2]), top});
        Render(screen, 0, 0);
        draw->PopTransform();
        drawTarget->UnlockContext();
    }
    if (renderer) renderer->Set3DCameraView();
    if (driver) driver->SetViewport(viewport[0], viewport[1], viewport[2] - viewport[0], viewport[3] - viewport[1]);
    context->SetDefaultRenderStateUnilaterally();
    if (drawTarget) drawTarget->Release();
    return true;
}

}  // namespace sc4
