// The texture bindings of cS3DTextureBindingFactory: one counted binding per FSH image. A binding nobody holds goes to a free
// pool, from which a new request takes it back; while the pool holds more than kFreePoolBytes, its oldest binding goes and the
// driver's texture with it (Windows FreeBinding 0x0080a4d0, AdjustFreePoolSize 0x0080a0a0; the size from the constructor
// 0x0080a5b0). Main thread only.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "platform/MainThread.h"
#include "sc4/CellTextureModel.h"

namespace native {

// What a material layer or a cell texture points at: its first word leads to the driver texture ids.
struct TextureBinding : sc4::CellTextureBinding {
    std::vector<std::uint32_t> ids;          // one per frame; empty when the image is missing
    int width = 0, height = 0;               // of the first frame
    std::uint32_t group = 0, instance = 0;   // the key it was asked for (the factory's GetTextureKey)
    std::size_t bytes = 0;                   // the size the pool counts
    bool complete = true;                    // no frame was left out: an index into `ids` is the frame's own

    std::uint32_t Id() const { return ids.empty() ? 0 : ids.front(); }
    // Points the base's words at the ids. A missing image shows texture 0.
    void Publish() {
        static const std::uint32_t none = 0;
        frames = ids.empty() ? &none : ids.data();
        frameCount = static_cast<std::uint32_t>(ids.size());
    }

private:
    friend class TextureBindingPool;
    bool allFrames = false;
    std::uint32_t refs = 0;
    bool pooled = false;
    std::list<TextureBinding*>::iterator place;
};

class TextureBindingPool {
public:
    static constexpr std::size_t kFreePoolBytes = 2000000;
    using Loader = std::function<void(TextureBinding&, bool allFrames)>;   // fills ids, size, bytes and hasAlpha
    using Deleter = std::function<void(const std::vector<std::uint32_t>&)>;

    TextureBindingPool(Loader load, Deleter remove) : load_(std::move(load)), delete_(std::move(remove)) {}

    // The binding with a reference for the caller, never null. `allFrames`: every frame of the image, else the first.
    TextureBinding* Get(std::uint32_t group, std::uint32_t instance, bool allFrames = false) {
        platform::AssertMainThread("TextureBindingPool::Get");
        std::unique_ptr<TextureBinding>& slot = bindings_[{allFrames, group, instance}];
        if (!slot) {
            slot = std::make_unique<TextureBinding>();
            slot->group = group;
            slot->instance = instance;
            slot->allFrames = allFrames;
            load_(*slot, allFrames);
            slot->Publish();
        } else if (slot->pooled) {
            free_.erase(slot->place);
            slot->pooled = false;
            freeBytes_ -= slot->bytes;
        }
        ++slot->refs;
        return slot.get();
    }
    void AddRef(TextureBinding* binding) {
        if (binding) ++binding->refs;
    }
    void Release(TextureBinding* binding) {
        platform::AssertMainThread("TextureBindingPool::Release");
        if (!binding || binding->refs == 0 || --binding->refs != 0) return;
        if (binding->ids.empty()) return;   // a missing image holds no texture and stays known as missing
        free_.push_front(binding);
        binding->place = free_.begin();
        binding->pooled = true;
        freeBytes_ += binding->bytes;
        while (freeBytes_ > kFreePoolBytes && !free_.empty()) Destroy(free_.back());
    }
    std::size_t FreeBytes() const { return freeBytes_; }

private:
    void Destroy(TextureBinding* binding) {
        free_.erase(binding->place);
        freeBytes_ -= binding->bytes;
        delete_(binding->ids);
        bindings_.erase({binding->allFrames, binding->group, binding->instance});
    }

    Loader load_;
    Deleter delete_;
    std::map<std::tuple<bool, std::uint32_t, std::uint32_t>, std::unique_ptr<TextureBinding>> bindings_;
    std::list<TextureBinding*> free_;   // the newest first
    std::size_t freeBytes_ = 0;
};

}  // namespace native
