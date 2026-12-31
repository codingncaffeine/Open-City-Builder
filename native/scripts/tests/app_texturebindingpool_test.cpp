// TextureBindingPool: a texture lives while something holds it, comes back from the free pool without a new load, and is
// deleted, oldest first, once the pool holds more than its size.
#include <cstdio>
#include <vector>

#include "app/TextureBindingPool.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

using native::TextureBinding;
using native::TextureBindingPool;

int main() {
    int loads = 0;
    std::vector<std::uint32_t> deleted;
    TextureBindingPool pool(
        [&](TextureBinding& b, bool allFrames) {
            ++loads;
            if (b.instance == 0xdead) return;   // missing
            b.ids.push_back(b.instance);
            if (allFrames) b.ids.push_back(b.instance + 1);
            b.bytes = 900000;
        },
        [&](const std::vector<std::uint32_t>& ids) { deleted.insert(deleted.end(), ids.begin(), ids.end()); });

    // counted: one load, and the layout a material layer reads (first word -> the texture id)
    TextureBinding* a = pool.Get(1, 10);
    CHECK(pool.Get(1, 10) == a && loads == 1);
    CHECK(**reinterpret_cast<const std::uint32_t* const*>(a) == 10);
    pool.Release(a);
    CHECK(pool.FreeBytes() == 0);   // still held once
    pool.Release(a);
    CHECK(pool.FreeBytes() == 900000 && deleted.empty());
    CHECK(pool.Get(1, 10) == a && loads == 1 && pool.FreeBytes() == 0);   // back from the pool

    // the pool keeps two of this size; the third pushes the oldest out
    pool.Release(a);
    pool.Release(pool.Get(1, 20));
    CHECK(deleted.empty());
    pool.Release(pool.Get(1, 30));
    CHECK(deleted == std::vector<std::uint32_t>{10} && pool.FreeBytes() == 1800000);
    pool.Release(pool.Get(1, 10));   // loaded again, and 20 is the oldest now
    CHECK(loads == 4 && (deleted == std::vector<std::uint32_t>{10, 20}));

    // every frame of an image is another binding than its first frame, and all of its textures go
    deleted.clear();
    TextureBinding* frames = pool.Get(1, 40, true);
    CHECK(frames->frameCount == 2 && frames->frames[1] == 41);
    CHECK(pool.Get(1, 40) != frames);
    pool.Release(frames);
    pool.Release(pool.Get(1, 50));
    pool.Release(pool.Get(1, 60));
    CHECK(deleted.size() == 4 && deleted[2] == 40 && deleted[3] == 41);

    // a missing image shows texture 0, is looked up once and never deleted
    const int before = loads;
    TextureBinding* missing = pool.Get(1, 0xdead);
    CHECK(missing->Id() == 0 && missing->frameCount == 0 && **reinterpret_cast<const std::uint32_t* const*>(missing) == 0);
    pool.Release(missing);
    CHECK(pool.Get(1, 0xdead) == missing && loads == before + 1);

    if (failures) return 1;
    std::printf("app_texturebindingpool: ok\n");
    return 0;
}
