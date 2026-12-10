// cGZDrawFontRenderer — the font renderer that draws through a draw context (class vtable 0x100addc40, 16 functions at
// 0x1006572ce..0x1006585a8). Targets that cannot be locked as plain pixels (hardware surfaces) get their glyphs from a
// glyph texture atlas: every glyph is copied once into the 256x256 ARGB4444 atlas (as white with the coverage in the
// alpha bits) and blitted from there, modulated by the foreground colour. Targets that can be locked are handed to an
// inner cGZBufferFontRenderer.
//
// Object layout of the original (0x480 bytes): +8 refcount, +0xc / +0x10 atlas size, +0x18 atlas buffer, +0x20 / +0x24
// pen of the next free spot, +0x28 height of the current row, +0x30 per-font glyph position maps, +0x50 map load factor,
// +0x58 the current font's map, +0x60 coverage -> texel table (256 x u32), +0x460 inner buffer renderer, +0x468 draw
// context, +0x470 direct (inner renderer) mode, +0x474 / +0x478 origin of the context in direct mode.
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "gz/Buffer.h"
#include "gz/DrawContext.h"
#include "gz/FontRenderer.h"

// The two class instances the constructor and CreateTexturePages ask the framework for, and the colour conversion.
class IDrawFontRendererHost {
public:
    virtual ~IDrawFontRendererHost() = default;
    virtual cIGZFontRenderer* CreateBufferFontRenderer() = 0;   // GZCOM() vslot 0x18 (clsid 0x08cda30b, iid 0xa8bc2a75): counted reference
    virtual cIGZBuffer* CreateBuffer() = 0;                     // GZCOM() vslot 0x18 (clsid 0xc470d325, iid 0x20732180): counted reference
    virtual void NativeColorToRGB(std::uint32_t native, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) = 0;   // RZ::GS() vslot 0x120
    // Native (phase 9): `character` of `font` rasterized at `scale` times its size (cGZFont::RasterizeScaled); false when the
    // font cannot (the glyph then keeps the original path).
    virtual bool RasterizeScaled(cIGZFont* font, std::uint32_t character, float scale, cGZScaledGlyph& out) {
        (void)font; (void)character; (void)scale; (void)out;
        return false;
    }
};

class cGZDrawFontRenderer : public cIGZFontRenderer {
public:
    struct cCachedGlyphImgInfo {   // where a glyph sits in the atlas
        std::int32_t x = 0, y = 0;
    };

    explicit cGZDrawFontRenderer(IDrawFontRendererHost* host);   // 0x1006572ce
    virtual ~cGZDrawFontRenderer();                                      // 0x1006573fc / 0x10065749c / 0x1006574a6

    bool QueryInterface(std::uint32_t iid, void** out) override;   // 0x1006574d4
    std::uint32_t AddRef() override;                               // 0x1006574f6
    std::uint32_t Release() override;                              // 0x100657504 (deletes at zero)
    bool Init(cIGZFont* font) override;                            // 0x10065751e
    bool Shutdown(cIGZFont* font) override;                        // 0x100657526
    bool DrawBegin(cIGZFont* font, void* surface, eRenderingMode mode) override;   // 0x10065754a
    bool DrawEnd(cIGZFont* font, void* surface, eRenderingMode mode) override;     // 0x100657b0c
    bool DrawChars(cIGZFont* font, void* surface, sGlyphInfo* glyphs, std::uint32_t count, eRenderingMode mode,
                   const std::uint32_t* colors, const cRZRect* clip) override;      // 0x100657b92

    virtual bool PrepChar(std::uint32_t character, const std::uint8_t* bitmap, const cRZRect* rect, std::uint32_t flags);   // 0x1006585a0: returns true
    virtual void SetGlyphCacheDimensionsHint(std::uint32_t width, std::uint32_t height);   // 0x1006585a8

    void CreateTexturePages();   // 0x10065791e
    // Copies the glyph into the atlas and records where; null when it does not fit and `flushIfFull` is false.
    const cCachedGlyphImgInfo* CreateCachedGlyphImg(cIGZFont* font, const sGlyphInfo& glyph, bool flushIfFull);   // 0x100658052

    // Native (phase 9, every resolution): the frame is drawn at `x` x `y` pixels per game pixel. Glyphs then come from a
    // second atlas rasterized at that size (cGZFont::RasterizeScaled) and are placed on the original layout's pen and
    // baseline, so text stays sharp at a fractional UI scale; 1 x 1 (the default) is the original path only.
    static void SetDetailScale(float x, float y);

    // --- inspection (tests) ---
    cIGZBuffer* HiResAtlas() const { return hiAtlas_; }
    cIGZBuffer* Atlas() const { return atlas_; }
    std::uint32_t PenX() const { return penX_; }
    std::uint32_t PenY() const { return penY_; }
    std::uint32_t RowHeight() const { return rowHeight_; }
    std::size_t CachedGlyphCount(cIGZFont* font) const;
    bool DirectMode() const { return direct_; }
    const std::uint32_t* CoverageTable() const { return coverageTable_; }
    std::int32_t OriginX() const { return originX_; }

private:
    using GlyphMap = std::unordered_map<std::uint32_t, cCachedGlyphImgInfo>;
    IDrawFontRendererHost* host_;
    std::uint32_t refCount_ = 0;                       // +8
    std::uint32_t atlasWidth_ = 0x100, atlasHeight_ = 0x100;   // +0xc, +0x10
    cIGZBuffer* atlas_ = nullptr;                      // +0x18
    std::uint32_t penX_ = 0, penY_ = 0, rowHeight_ = 0;   // +0x20, +0x24, +0x28
    std::unordered_map<cIGZFont*, GlyphMap> fontMaps_;    // +0x30
    GlyphMap* currentMap_ = nullptr;                   // +0x58
    std::uint32_t coverageTable_[256] = {};            // +0x60
    cIGZFontRenderer* bufferRenderer_ = nullptr;       // +0x460
    gz::cIGZDrawContext* context_ = nullptr;           // +0x468
    bool direct_ = false;                              // +0x470
    std::int32_t originX_ = 0, originY_ = 0;           // +0x474, +0x478

    // Native: the larger glyphs (SetDetailScale). A glyph that cannot be drawn larger keeps the original path.
    struct HiResGlyph {
        std::int32_t x = 0, y = 0;                 // inside hiAtlas_ (a transparent texel border around it)
        std::uint32_t width = 0, height = 0;
        std::int32_t left = 0, top = 0, baseLeft = 0, baseTop = 0;
        bool usable = false;
    };
    using HiResMap = std::unordered_map<std::uint32_t, HiResGlyph>;
    bool DrawHiRes(cIGZFont* font, const sGlyphInfo& glyph);
    // The direct path into a buffer drawn at a larger detail (cGZDrawContext::SetDetailScale): each glyph rasterized at that
    // size on the original pen and baseline, or the original bitmap enlarged when the font cannot redraw it.
    bool DrawCharsDetailed(cIGZFont* font, sGlyphInfo* glyphs, std::uint32_t count, eRenderingMode mode,
                           const std::uint32_t* colors, const cRZRect* clip);
    struct DetailedGlyph {
        std::vector<std::uint8_t> coverage;
        std::uint32_t width = 0, height = 0;
        std::int32_t left = 0, top = 0, baseLeft = 0, baseTop = 0;
        bool usable = false;
    };
    float directScaleX_ = 1.0f, directScaleY_ = 1.0f;   // the locked context's detail (1 = the original direct path)
    cIGZBuffer* directPixels_ = nullptr;                 // the buffer's own pixels while directScale is not 1
    float detailedFor_ = 0.0f;                           // the scale detailed_ was rasterized at
    std::unordered_map<cIGZFont*, std::unordered_map<std::uint32_t, DetailedGlyph>> detailed_;
    const HiResGlyph* HiResGlyphFor(cIGZFont* font, std::uint32_t character);
    cIGZBuffer* hiAtlas_ = nullptr;
    std::uint32_t hiPenX_ = 0, hiPenY_ = 0, hiRowHeight_ = 0;
    bool hiFull_ = false;   // flushed at the next DrawBegin, never in the middle of a run of glyphs
    std::unordered_map<cIGZFont*, HiResMap> hiMaps_;
};
