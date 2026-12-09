// The game's AEMS engine seam (SC4Audio::IAemsEngineHost) answered by the ported SNDSYS/AEMS library, and the audio queue
// the port's DirectSound (audio/DirectSoundMac) plays through on Linux.
//
// The library runs in its 32-bit arena (SndArena.h), so the host copies what the game hands it into arena blocks: the
// engine memory (the game's 200,000-byte vector is only reserved; the library's allocator runs over an arena block of the
// same size), the system blob and each module bank (the library patches both in place). An event the game begins is
// {index} on the game's stack followed by whatever the stack held; the port passes the index followed by zeros.
//
// The queue (an IAudioQueueApi) plays each buffer DirectSound enqueues for its duration on a clock thread and then runs
// DirectSound's refill callback, so the play cursor moves as on a real device. Each buffer also goes to the sink when one
// is set (the Linux app's SDL stream). With SC4_AEMSDEBUG set the host traces its calls and, once a second of mixed
// audio, the peak, RMS and a running checksum of the mixer's output.
#pragma once
#include <cstddef>
#include <cstdint>

#include "sc4audio/AudioAEMSEventSystem.h"

namespace sndsys {

// The engine host (created on first use; the arena and the library's initial data are set up then).
SC4Audio::IAemsEngineHost* AemsEngine();

// The queue sink: interleaved 16-bit PCM as it plays. Called on the queue's thread.
using QueueSink = void (*)(const std::int16_t* samples, std::size_t frames, std::uint32_t channels, std::uint32_t rate);
// Installs the clock-driven audio queue for DirectSoundMac (idempotent) and the sink (may be null).
void InstallAudioQueue(QueueSink sink);
// Stops and joins every running queue thread and drops the sink (the application's audio shutdown, before SDL and the
// statics go away; a queue still mixing at exit fed SDL after it was torn down). Queues are still freed by Dispose.
void StopAudioQueues();

// Mixer output statistics since the engine started (the debug trace and the tests).
struct MixStats {
    std::uint64_t samples = 0;
    std::uint64_t nonZero = 0;
    std::int32_t peak = 0;
    std::uint32_t checksum = 0;
};
MixStats GetMixStats();

}  // namespace sndsys
