// cSTESelectedTerrainArea: the terrain view's cell selection (GOG Windows build: constructor 0x00751bc0, tables
// 0x00ab42f8 / 0x00ab430c, Init 0x00750aa0, Draw 0x007514f0). Two sets of marked cells, keyed by the cell's vertex index
// (z * (cell count x + 1) + x):
//   * colour cells (+0xa4 hash map, cell -> colour index 0..4): flat translucent quads, drawn with the colour table
//     (red, green, blue, yellow at alpha 0.5; index 4 at alpha 1)
//   * textured cells (+0x90 hash map, cell -> 0x24-byte record): a texture (an FSH key) laid on the cell, rotated and
//     flipped by the record, tinted by its colour and combined with the terrain in the record's mode (the zone drag
//     preview and the zone developer's parcel highlights)
// Both are drawn after the terrain at depth offset 4, with the heights of the terrain view's points (the higher of the
// ground and the water surface at each corner) and the cell's own triangle split.
#pragma once
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "sc4/PackedRenderState.h"
#include "sc4/cSTETerrainView3D.h"

class SC4DrawContext;

namespace sc4 {

class cSTETerrain;

class cSTESelectedTerrainArea final : public ITerrainSelection {
public:
    // The record the textured map holds (0x24 bytes in the original).
    struct TexturedCell {
        SelectionTextureKey key;          // +0x00
        std::uint8_t rotation = 0;        // +0x0c (0..3: which corner the texture's origin sits on)
        bool flip = false;                // +0x0d
        std::uint8_t alpha = 0xff;        // +0x0e (the draw's transparency)
        float color[4] = {1, 1, 1, 1};    // +0x10 (the texture colour)
        int mode = 2;                     // +0x20 (the combiner's first byte)
    };

    explicit cSTESelectedTerrainArea(ITerrainViewHost* host) : host_(host) {}

    // 0x00750aa0: the static render states (again when the prefer-opaque switch changed), the terrain and its size.
    bool Init(cSTETerrain& terrain);
    void Shutdown() override;

    void ClearCurrentSelections() override;                                                              // 0x00750ca0
    bool MarkSelected(const std::vector<std::pair<int, int>>& cells, int color, bool clear) override;  // 0x007516d0
    bool MarkSelected(const TerrainRect& rect, int color, bool clear) override;                        // 0x00751780
    bool MarkSelected(std::pair<int, int> cell, int color, bool clear) override;                       // 0x00751910
    bool MarkSelected(std::pair<int, int> cell, const SelectionTextureKey& key, std::uint8_t rotation, bool flip,
                      int colorIndex, std::uint8_t alpha, bool clear) override;                        // 0x007519a0
    bool MarkSelected(std::pair<int, int> cell, const SelectionTextureKey& key, std::uint8_t rotation, bool flip,
                      std::uint32_t rgba, int mode, bool clear) override;                              // 0x00751a70

    // 0x007514f0 (slot 3 of 0x00ab42f8): both sets after the terrain, at depth offset 4.
    void Draw(SC4DrawContext& context);

    std::size_t ColorCellCount() const { return colorCells_.size(); }
    std::size_t TexturedCellCount() const { return texturedCells_.size(); }

private:
    void RefreshRenderStatesIfNeeded();                       // the tail of the clearing entries
    std::uint32_t CellIndex(int x, int z) const { return static_cast<std::uint32_t>(z) * stride_ + static_cast<std::uint32_t>(x); }
    float CornerHeight(std::uint32_t vertexIndex) const;      // max(ground, water) of the view's point
    void SetTexturedCell(std::uint32_t index, const TexturedCell& cell);   // 0x00751650
    void DrawColorCells(SC4DrawContext& context);             // 0x00750fc0
    void DrawTexturedCells(SC4DrawContext& context);          // 0x00750cf0

    ITerrainViewHost* host_ = nullptr;
    cSTETerrain* terrain_ = nullptr;                          // +0xb4
    std::uint32_t cellCountX_ = 0, cellCountZ_ = 0;           // +0xb8 / +0xbc
    std::uint32_t stride_ = 1;                                // +0xc0 (cell count x + 1)
    std::unordered_map<std::uint32_t, int> colorCells_;       // +0xa4
    std::unordered_map<std::uint32_t, TexturedCell> texturedCells_;   // +0x90
};

}  // namespace sc4
