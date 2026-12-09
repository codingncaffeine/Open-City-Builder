#include "sndsys/SndEngineHost.h"

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <algorithm>
#include <mutex>
#include <thread>

#include "audio/DirectSoundMac.h"
#include "sndsys/SndSys.h"

namespace sndsys {

namespace {

bool Trace() {
    static const bool on = std::getenv("SC4_AEMSDEBUG") != nullptr;
    return on;
}

// ---- mixer output statistics (SetPcmObserver) ----
std::mutex gStatsLock;
MixStats gStats;
std::uint64_t gNextReport = 0;
double gSquares = 0;

void Observe(const std::int16_t* samples, std::uint32_t count, std::uint32_t channels) {
    std::lock_guard<std::mutex> guard(gStatsLock);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::int32_t s = samples[i];
        if (s != 0) ++gStats.nonZero;
        const std::int32_t a = s < 0 ? -s : s;
        if (a > gStats.peak) gStats.peak = a;
        gStats.checksum = gStats.checksum * 31u + static_cast<std::uint16_t>(s);
        gSquares += static_cast<double>(s) * s;
    }
    gStats.samples += count;
    const std::uint64_t perSecond = 22050ull * (channels ? channels : 1);
    if (Trace() && gStats.samples >= gNextReport) {
        const double rms = gStats.samples ? std::sqrt(gSquares / static_cast<double>(gStats.samples)) : 0.0;
        const ReverbStats reverb = GetReverbStats();
        std::fprintf(stderr, "aems: mix %llu samples, %llu non-zero, peak %d, rms %.1f, checksum %08x; reverb %llu slices, wet peak %g, out peak %g\n",
                     static_cast<unsigned long long>(gStats.samples), static_cast<unsigned long long>(gStats.nonZero), gStats.peak, rms,
                     gStats.checksum, static_cast<unsigned long long>(reverb.slices), static_cast<double>(reverb.wetPeak),
                     static_cast<double>(reverb.outPeak));
        gNextReport = gStats.samples + perSecond;
    }
}

// ---- the clock-driven audio queue ----
QueueSink gSink = nullptr;

struct Queue {
    AudioStreamBasicDescription format;
    IDirectSoundBuffer_Mac* user = nullptr;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<AudioQueueBuffer*> pending;
    std::vector<AudioQueueBuffer*> owned;
    bool stop = false;
    bool started = false;
    std::thread thread;

    void Run() {
        auto deadline = std::chrono::steady_clock::now();
        for (;;) {
            AudioQueueBuffer* buffer = nullptr;
            {
                std::unique_lock<std::mutex> guard(lock);
                wake.wait(guard, [&] { return stop || !pending.empty(); });
                if (stop) return;
                buffer = pending.front();
                pending.pop_front();
            }
            const std::uint32_t frameBytes = format.bytesPerFrame ? format.bytesPerFrame : 4;
            const std::size_t frames = buffer->size / frameBytes;
            if (gSink && buffer->data) {
                gSink(static_cast<const std::int16_t*>(buffer->data), frames, format.channelsPerFrame,
                      static_cast<std::uint32_t>(format.sampleRate));
            }
            const double seconds = format.sampleRate > 0 ? static_cast<double>(frames) / format.sampleRate : 0.0;
            deadline += std::chrono::microseconds(static_cast<std::int64_t>(seconds * 1e6));
            const auto now = std::chrono::steady_clock::now();
            if (deadline < now - std::chrono::seconds(1)) deadline = now;   // fell far behind (a stall): resynchronize
            std::this_thread::sleep_until(deadline);
            AudioBufferCallback(user, this, buffer);
        }
    }
};

// The queues whose thread was started (StopAudioQueues joins them at shutdown).
std::mutex gQueuesLock;
std::vector<Queue*> gQueues;

void StopQueue(Queue* q) {
    {
        std::lock_guard<std::mutex> guard(q->lock);
        q->stop = true;
    }
    q->wake.notify_all();
    if (q->thread.joinable()) q->thread.join();
}

class ClockQueueApi final : public IAudioQueueApi {
public:
    void* NewOutput(const AudioStreamBasicDescription& format, IDirectSoundBuffer_Mac* user) override {
        auto* q = new Queue();
        q->format = format;
        q->user = user;
        return q;
    }
    void EnableTimePitchBypass(void*) override {}
    bool Start(void* queue) override {
        auto* q = static_cast<Queue*>(queue);
        if (!q->started) {
            q->started = true;
            q->thread = std::thread([q] { q->Run(); });
            std::lock_guard<std::mutex> guard(gQueuesLock);
            gQueues.push_back(q);
        }
        return true;
    }
    bool AllocateBuffer(void* queue, std::uint32_t bytes, AudioQueueBuffer** out) override {
        auto* q = static_cast<Queue*>(queue);
        auto* b = new AudioQueueBuffer();
        b->capacity = bytes;
        b->data = new std::uint8_t[bytes ? bytes : 1]();
        std::lock_guard<std::mutex> guard(q->lock);
        q->owned.push_back(b);
        *out = b;
        return true;
    }
    bool Enqueue(void* queue, AudioQueueBuffer* buffer) override {
        auto* q = static_cast<Queue*>(queue);
        {
            std::lock_guard<std::mutex> guard(q->lock);
            q->pending.push_back(buffer);
        }
        q->wake.notify_one();
        return true;
    }
    void SetParameter(void*, std::uint32_t, float) override {}
    void Dispose(void* queue) override {
        auto* q = static_cast<Queue*>(queue);
        {
            std::lock_guard<std::mutex> guard(gQueuesLock);
            gQueues.erase(std::remove(gQueues.begin(), gQueues.end(), q), gQueues.end());
        }
        StopQueue(q);
        for (AudioQueueBuffer* b : q->owned) {
            delete[] static_cast<std::uint8_t*>(b->data);
            delete b;
        }
        delete q;
    }
};

// ---- the engine host ----
class EngineHost final : public SC4Audio::IAemsEngineHost {
public:
    EngineHost() {
        ArenaInit();
        InstallInitialData();
        SetPcmObserver(&Observe);
    }

    int SndSysInit(void*, std::int32_t size, std::int32_t) override {
        // The library's allocator runs over an arena block the size of the game's engine memory.
        if (memory_ == 0) memory_ = MapBlock(static_cast<std::uint32_t>(size));
        const std::int32_t r = memory_ ? _SNDSYSI_init(memory_, static_cast<std::uint32_t>(size)) : -1;
        if (Trace()) std::fprintf(stderr, "aems: SNDSYSI_init(%d) = %d (voices %d, rate %u, outputs %u)\n", size, r, rds16(g_sndgs + 0x170),
                                  rd16(g_sndgs + 0x2a), rd8(g_sndgs + 0x48));
        return r;
    }
    int SndSysGetOpts(void* options) override {
        Frame frame(0x100);
        const std::int32_t r = _SNDSYS_getopts(frame);
        CopyOut(options, frame, 0xd0);
        return r;
    }
    int SndSysSetOpts(void* options) override {
        Frame frame(0x100);
        CopyIn(frame, options, 0xd0);
        return _SNDSYS_setopts(frame);
    }
    int SndFxInitBus(std::int32_t bus, std::int32_t volume, std::int32_t flags, std::int32_t a, std::int32_t b) override {
        const std::int32_t r = _SNDfxinitbus(static_cast<std::uint32_t>(bus), volume, flags, a, b);
        if (Trace()) std::fprintf(stderr, "aems: SNDfxinitbus(%d, %d, %#x) = %d\n", bus, volume, flags, r);
        return r;
    }
    void SndMasterVol(std::int32_t volume) override {
        _SNDmastervol(volume);
        if (Trace()) std::fprintf(stderr, "aems: SNDmastervol(%d)\n", volume);
    }
    void SndSysEnterCritical() override { _SNDSYS_entercritical(); }
    void SndSysLeaveCritical() override { _SNDSYS_leavecritical(); }
    void SndSysRestore() override {
        _SNDSYS_restore();
        FreeCopies();
        if (memory_) UnmapBlock(memory_);
        memory_ = 0;
    }
    int SndAemsAddSystem(void* data, std::size_t size) override {
        if (system_) UnmapBlock(system_);
        system_ = MapBlock(static_cast<std::uint32_t>(size));
        if (!system_) return -1;
        CopyIn(system_, data, static_cast<std::uint32_t>(size));
        const std::int32_t r = _SNDAEMSI_addsystem(system_);   // *_SNDAEMS_addsystem
        if (Trace()) std::fprintf(stderr, "aems: addsystem(%zu bytes: %d params, %d triggers, %d events, %d globals) = %d\n", size,
                                  rds16(system_ + 8), rds16(system_ + 10), rds16(system_ + 0xc), rds16(system_ + 0xe), r);
        return r;
    }
    void SndAemsRemoveSystem() override {
        _SNDAEMSI_removesystem();   // *_SNDAEMS_removesystem: every module bank goes with it
        FreeCopies();
    }
    int SndAemsAddModuleBank(void* data, std::size_t size, std::int32_t name, std::int32_t user, void* (*)(void*, int, int)) override {
        const Addr copy = MapBlock(static_cast<std::uint32_t>(size));
        if (!copy) return -1;
        CopyIn(copy, data, static_cast<std::uint32_t>(size));
        // The game's name argument is 0 (no name) and its allocator returns the bank itself.
        const std::int32_t slot = SNDAEMSI_addmodulebank(copy, static_cast<Addr>(name), user, code::HostModuleBankMalloc);
        if (Trace()) std::fprintf(stderr, "aems: addmodulebank(%zu bytes, id %d, %d modules) = %d\n", size, rds16(copy + 0x14), rds32(copy + 0xc), slot);
        if (slot < 0 || slot >= 0x10) {
            UnmapBlock(copy);
        } else {
            banks_[slot] = copy;
        }
        return slot;
    }
    void SndAemsRemoveModuleBank(std::int32_t handle) override {
        if (handle < 0 || handle >= 0x10 || banks_[handle] == 0) return;   // the original reads through an empty slot
        _SNDAEMSI_removemodulebank(handle);
        UnmapBlock(banks_[handle]);
        banks_[handle] = 0;
    }
    int SndAemsBeginEvent(const std::int32_t* event) override {
        Frame frame(0x40);
        Memset(frame, 0, 0x40);
        wr32(frame, static_cast<std::uint32_t>(*event));
        const std::int32_t handle = _SNDAEMSI_beginevent(frame);   // *_SNDAEMS_beginevent
        if (Trace()) std::fprintf(stderr, "aems: beginevent(%d) = %d\n", *event, handle);
        return handle;
    }
    void SndAemsEndEvent(std::int32_t handle, const std::int32_t* event) override {
        Frame frame(0x40);
        Memset(frame, 0, 0x40);
        wr32(frame, static_cast<std::uint32_t>(*event));
        const std::int32_t r = _SNDAEMSI_endevent(handle, frame);
        if (Trace()) std::fprintf(stderr, "aems: endevent(%d, %d) = %d\n", handle, *event, r);
    }
    int SndAemsSetGlobal(std::int32_t index, std::int32_t value) override { return _SNDAEMSI_setglobal(index, value); }

private:
    void FreeCopies() {
        for (Addr& b : banks_) {
            if (b) UnmapBlock(b);
            b = 0;
        }
        if (system_) UnmapBlock(system_);
        system_ = 0;
    }

    Addr memory_ = 0;
    Addr system_ = 0;
    Addr banks_[0x10] = {};
};

}  // namespace

SC4Audio::IAemsEngineHost* AemsEngine() {
    static EngineHost host;
    return &host;
}

void InstallAudioQueue(QueueSink sink) {
    static ClockQueueApi api;
    gSink = sink;
    SetAudioQueueApi(&api);
}

void StopAudioQueues() {
    std::vector<Queue*> queues;
    {
        std::lock_guard<std::mutex> guard(gQueuesLock);
        queues = gQueues;
    }
    for (Queue* q : queues) StopQueue(q);
    gSink = nullptr;
    if (std::getenv("SC4_DEBUG")) std::fprintf(stderr, "aems: stopped %zu audio queue thread(s) at shutdown\n", queues.size());
}

MixStats GetMixStats() {
    std::lock_guard<std::mutex> guard(gStatsLock);
    return gStats;
}

}  // namespace sndsys
