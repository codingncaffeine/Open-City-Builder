// A game picture (cIGZBuffer, the cSLBuffer / LoadBuffer result) as the window system's buffer (IWinBuffer): bounds, colour
// conversion, transparency and the buffer itself for the controls that draw it. Not in the original, where both are one class.
#pragma once
#include "gz/Buffer.h"
#include "gz/Win.h"

class WinBufferOfGZBuffer final : public IWinBuffer {
public:
    explicit WinBufferOfGZBuffer(cIGZBuffer* buffer) : buffer_(buffer) { buffer_->AddRef(); }   // one reference for the caller
    ~WinBufferOfGZBuffer() { buffer_->Release(); }
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return ++refs_; }
    std::uint32_t Release() override {
        if (--refs_ == 0) {
            delete this;
            return 0;
        }
        return refs_;
    }
    const cRZRect* GetBounds() const override { return buffer_->GetBufferArea(); }
    std::uint32_t MakeNativeColor(std::uint8_t r, std::uint8_t g, std::uint8_t b) override { return buffer_->ConvertRGBValueToNative(r, g, b); }
    void NativeToRGB(std::uint32_t n, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) override { buffer_->ConvertNativeValueToRGB(n, r, g, b); }
    void* GetDrawContext() override { return nullptr; }
    bool SetFadeAlpha(std::uint8_t) override { return false; }
    // The rest of the window-buffer calls go to the picture itself, as on the original's one object.
    bool Init(int width, int height) override {
        return buffer_->Init(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), buffer_->GetColorType());
    }
    void Shutdown() override { buffer_->Shutdown(); }
    bool Lock(std::uint32_t flags) override { return buffer_->Lock(static_cast<cIGZBuffer::eLockFlags>(flags)); }
    void Unlock(std::uint32_t flags) override { buffer_->Unlock(static_cast<cIGZBuffer::eLockFlags>(flags)); }
    bool IsReady() override { return buffer_->IsReady(); }
    bool Fill(std::uint32_t color, const cRZRect& rect) override { return buffer_->Fill(color, rect, nullptr); }
    void SetTransparency(std::uint32_t color) override { buffer_->SetTransparency(color); }
    bool GetTransparency() override { return buffer_->GetTransparency(); }
    bool IsPixelTransparent(int x, int y) override { return buffer_->IsPixelTransparent(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)); }
    bool GetTransparentColor(std::uint32_t& color) override { return buffer_->GetTransparentColor(color); }
    void RemoveTransparency() override { buffer_->RemoveTransparency(); }
    bool Blt(IWinBuffer* source, const cRZRect& sourceRect, const cRZRect& destRect) override {
        cIGZBuffer* from = source ? source->AsGZBuffer() : nullptr;
        return from && buffer_->Blt(from, sourceRect, destRect, nullptr);
    }
    bool GetShadeColor(std::uint8_t& r, std::uint8_t& g, std::uint8_t& b, std::uint8_t& a) override {
        void* raw = nullptr;
        if (!buffer_->QueryInterface(kGZIID_cIGZBufferShade, &raw) || !raw) return false;
        auto* shade = static_cast<cIGZBufferShade*>(raw);
        const bool ok = shade->GetShadeColor(r, g, b, a);
        shade->Release();
        return ok;
    }
    cIGZBufferDrawTarget* QueryDrawTarget() override {   // borrowed, as the window code uses it
        void* raw = nullptr;
        if (!buffer_->QueryInterface(kGZIID_cIGZBufferDrawTarget, &raw) || !raw) return nullptr;
        auto* target = static_cast<cIGZBufferDrawTarget*>(raw);
        target->Release();
        return target;
    }
    cIGZBuffer* AsGZBuffer() override { return buffer_; }
    gz::IDrawTargetBuffer* AsDrawSource() override { return buffer_; }

private:
    int refs_ = 1;
    cIGZBuffer* buffer_;
};
