// Live-object counts for leak checks: a class that calls OCB_LIVE_INC in its constructor and OCB_LIVE_DEC in its destructor
// is counted under its name. The scenario verb `live` prints every count (tools/leak/trips.sh reads them after each
// city -> region trip). The counter of a name is looked up once per call site, so the cost is one atomic add.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace platform {

struct LiveCounts {
    std::mutex mutex;
    std::map<std::string, std::unique_ptr<std::atomic<long>>> counts;
};

inline LiveCounts& LiveCountRegistry() {
    static LiveCounts* registry = new LiveCounts();   // never destroyed: objects can die after static destruction starts
    return *registry;
}

inline std::atomic<long>& LiveCount(const char* name) {
    LiveCounts& registry = LiveCountRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    std::unique_ptr<std::atomic<long>>& slot = registry.counts[name];
    if (!slot) slot = std::make_unique<std::atomic<long>>(0);
    return *slot;
}

// Every counted name with its live count, sorted by name.
inline std::vector<std::pair<std::string, long>> LiveCountSnapshot() {
    LiveCounts& registry = LiveCountRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    std::vector<std::pair<std::string, long>> out;
    for (const auto& entry : registry.counts) out.emplace_back(entry.first, entry.second->load());
    return out;
}

}  // namespace platform

#define OCB_LIVE_INC(name) do { static std::atomic<long>& ocbLive = ::platform::LiveCount(name); ++ocbLive; } while (0)
#define OCB_LIVE_DEC(name) do { static std::atomic<long>& ocbLive = ::platform::LiveCount(name); --ocbLive; } while (0)

// Creation sites: with SC4_LIVESITES=NAME, every object counted under NAME remembers the call stack it was made on until
// it dies; the scenario verb `livesites` prints the stacks of the objects still alive, grouped, as module offsets
// (tools/leak/sites.py resolves them). Off (one getenv per name) unless asked for.
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#if defined(__linux__) || defined(__APPLE__)
#include <dlfcn.h>
#include <execinfo.h>
#define OCB_LIVE_SITES 1
#endif

namespace platform {

struct LiveSites {
    std::mutex mutex;
    std::unordered_map<const void*, std::vector<std::uintptr_t>> stacks;
};

inline LiveSites& LiveSiteRegistry() {
    static LiveSites* registry = new LiveSites();
    return *registry;
}

inline bool LiveSitesWanted(const char* name) {
    const char* want = std::getenv("SC4_LIVESITES");
    return want && std::strcmp(want, name) == 0;
}

inline void LiveSiteAdd(const void* object) {
#ifndef OCB_LIVE_SITES
    (void)object;
#else
    void* frames[16];
    const int n = backtrace(frames, 16);
    std::vector<std::uintptr_t> stack;
    for (int i = 2; i < n; ++i) {
        Dl_info info{};
        dladdr(frames[i], &info);
        stack.push_back(reinterpret_cast<std::uintptr_t>(frames[i]) - reinterpret_cast<std::uintptr_t>(info.dli_fbase));
    }
    LiveSites& registry = LiveSiteRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    registry.stacks[object] = std::move(stack);
#endif
}

inline void LiveSiteRemove(const void* object) {
    LiveSites& registry = LiveSiteRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    registry.stacks.erase(object);
}

// "livesite COUNT +0x.. +0x.." lines, the most common stacks first.
inline void PrintLiveSites(std::FILE* out, int limit) {
    std::map<std::vector<std::uintptr_t>, int> groups;
    {
        LiveSites& registry = LiveSiteRegistry();
        std::lock_guard<std::mutex> lock(registry.mutex);
        for (const auto& entry : registry.stacks) ++groups[entry.second];
    }
    std::vector<std::pair<int, const std::vector<std::uintptr_t>*>> sorted;
    for (const auto& group : groups) sorted.emplace_back(group.second, &group.first);
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (int i = 0; i < static_cast<int>(sorted.size()) && i < limit; ++i) {
        std::fprintf(out, "livesite %d", sorted[i].first);
        for (std::uintptr_t frame : *sorted[i].second) std::fprintf(out, " +0x%lx", static_cast<unsigned long>(frame));
        std::fprintf(out, "\n");
    }
    std::fflush(out);
}

}  // namespace platform

#define OCB_LIVE_TRACK(name, object) do { static const bool ocbWant = ::platform::LiveSitesWanted(name); if (ocbWant) ::platform::LiveSiteAdd(object); } while (0)
#define OCB_LIVE_UNTRACK(name, object) do { static const bool ocbWant = ::platform::LiveSitesWanted(name); if (ocbWant) ::platform::LiveSiteRemove(object); } while (0)
