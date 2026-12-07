// The sound library's bank layer and EA-XA decoders over the shipped banks (SimCity_1.dat group 0x8a5971c5).
//
// Every "AB" module bank file is copied into the arena, its BANKVER5 is registered with _SNDbankadd and every timbre of
// every patch is parsed and decoded three ways: the software voice's one-shot unpacker (SFILTER_unpackxaf, in the
// mixer's 0x480-frame chunks), the hardware path's whole-sample conversion (SNDDRV_convertsample to 16 bits) and, for
// looped timbres, the looping unpacker (SFILTER_unpackxalf). Checks: the parse matches the tags, every output sample is
// finite, the chunked float output truncates and clamps to exactly the converted 16-bit output, a looped decode repeats
// the loop region sample for sample after the loop end, the allocator returns to its baseline, and no access left the
// arena (decodexac's history store in front of its output is the original's: the loop check skips those two samples
// before each restart). A control decodes one looped timbre with the saved predictor history wiped and must see the loop check fail.
//
// Data: the read-only test bed (scratch/testbed/game, never committed) found next to the source tree or through
// SC4_TEST_GAME_DIR; the test is skipped where it is absent. With SC4_TEST_OUT set, the first timbre of every bank is
// written there as a 16-bit WAV plus a census (census.txt).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "dbpf/DBPFReader.h"
#include "sndsys/SndSys.h"

using namespace sndsys;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

namespace {

std::filesystem::path GameDir() {
    if (const char* env = std::getenv("SC4_TEST_GAME_DIR")) return env;
    return std::filesystem::path(__FILE__).parent_path() / "../../../scratch/testbed/game";
}

void WriteWav(const std::filesystem::path& path, const std::vector<std::int16_t>& pcm, int channels, int rate) {
    std::FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f) return;
    const std::uint32_t data = static_cast<std::uint32_t>(pcm.size() * 2);
    auto u32 = [&](std::uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(static_cast<std::uint16_t>(channels)); u32(static_cast<std::uint32_t>(rate));
    u32(static_cast<std::uint32_t>(rate * channels * 2)); u16(static_cast<std::uint16_t>(channels * 2)); u16(16);
    std::fwrite("data", 1, 4, f); u32(data);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}

// The engine state the bank layer needs, as SNDSYSI_init and SNDPLATFORM_outputcaps leave it on the Mac build: the
// allocator over a 200,000-byte block, 16 bank slots, the one render mode 0x24, no hardware timbre table, the x87
// decode16 routine and the codec allocator.
Addr SetUpEngine() {
    CHECK(ArenaInit());
    InstallInitialData();
    const Addr block = MapBlock(200000);
    CHECK(block != 0);
    SNDMEMI_init(block, 200000);
    wr8(g_sndgs + gs::kInited, 1);
    wr16(g_sndgs + 0x28, 0x10);
    const Addr banks = _SNDMEMI_allocz(0x10 * 8);
    Memset(banks, 0, 0x80);
    wr32(g_sndgs + gs::kBankTable, banks);
    wr8(g_sndgs + 0x4d, 1);
    wr16(g_sndgs + 0x50, 0x24);
    wr32(g_sndmix + 0x200, code::decode16x87);
    SND::CODASetNew(code::SNDI_New);
    SND::CODASetDelete(code::SNDI_Delete);
    SNDI_mutexalloc();
    return block;
}

std::int32_t Entries() { return -rds32(rd32(g_sndgs + gs::kMemory) + 0x14); }

struct Timbre {
    std::int32_t channels, codec, rate, samples, loopStart, loopEnd;
    Addr data[4];
};

Timbre ReadHeader(Addr h, Addr bank) {
    Timbre t{};
    t.channels = rds8(h + 3);
    t.codec = rd8(h + 0x13);
    t.rate = rd16(h + 0x56);
    t.samples = rds32(h + 0x58);
    t.loopStart = rds32(h + 0x5c);
    t.loopEnd = rds32(h + 0x60);
    for (int c = 0; c < 4 && c < t.channels; ++c) t.data[c] = bank + rd32(h + 0x68 + static_cast<Addr>(c) * 4);
    return t;
}

// The software voice's decode: SFILTER_unpackxafinit + the process function in 0x480-frame chunks.
std::vector<float> DecodeOneShot(Addr data, std::int32_t samples) {
    const Addr state = _SNDMEMI_allocz(0x2c);
    const Addr params = _SNDMEMI_allocz(0x28);
    Memset(params, 0, 0x28);
    wr32(params, data);
    wr32(params + 0xc, static_cast<std::uint32_t>(samples));
    wr32(state + 4, 0);
    SFILTER_unpackxafinit(state, params);
    const Addr chunk = _SNDMEMI_allocz(0x480 * 4);
    std::vector<float> out;
    for (;;) {
        const std::int32_t n = CallFilterProcess(rd32(state), state, 0x480, 0, chunk, 0);
        if (n < 0) break;
        const float* f = HostF(chunk, 0x480);
        out.insert(out.end(), f, f + n);
    }
    CallFilterRestore(rd32(state + 4), state);
    _SNDMEMI_free(chunk);
    _SNDMEMI_free(params);
    _SNDMEMI_free(state);
    out.resize(static_cast<std::size_t>(samples));
    return out;
}

// The looping decode (SFILTER_unpackxalf) for `frames` frames, optionally wiping the saved loop history after the first
// pass (the control).
std::vector<float> DecodeLooped(const Timbre& t, std::int32_t frames, bool wipeHistory) {
    const Addr state = _SNDMEMI_allocz(0x44);
    const Addr params = _SNDMEMI_allocz(0x28);
    Memset(params, 0, 0x28);
    wr32(params, t.data[0]);
    wr32(params + 0xc, static_cast<std::uint32_t>(t.samples));
    wr32(params + 0x10, static_cast<std::uint32_t>(t.loopStart));
    wr32(params + 0x14, static_cast<std::uint32_t>(t.loopEnd));
    wr32(state + 4, 0);
    SFILTER_unpackxalfinit(state, params);
    const Addr chunk = _SNDMEMI_allocz(0x480 * 4);
    std::vector<float> out;
    while (static_cast<std::int32_t>(out.size()) < frames) {
        const std::int32_t n = CallFilterProcess(rd32(state), state, 0x480, 0, chunk, 0);
        if (n <= 0) break;
        const float* f = HostF(chunk, 0x480);
        out.insert(out.end(), f, f + n);
        if (wipeHistory && rd32(state + 0x2c) != 0) {
            wr32(state + 0x3c, 0x45000000u);   // 2048.0f: a wrong saved history
            wr32(state + 0x40, 0xc5000000u);
        }
    }
    CallFilterRestore(rd32(state + 4), state);
    _SNDMEMI_free(chunk);
    _SNDMEMI_free(params);
    _SNDMEMI_free(state);
    return out;
}

std::int16_t To16(float v) {
    if (v <= 32767.0f) return -32768.0f <= v ? static_cast<std::int16_t>(static_cast<std::int32_t>(v)) : static_cast<std::int16_t>(-32768);
    return 32767;
}

bool LoopRepeats(const std::vector<float>& out, const Timbre& t) {
    const std::int32_t length = t.loopEnd - t.loopStart + 1;
    if (static_cast<std::int32_t>(out.size()) < t.loopEnd + 1 + 2 * length) return false;
    for (std::int32_t k = 0; k < 2 * length; ++k) {
        if (k % length >= length - 2) continue;   // the decoder history stored in front of a restart (see the header)
        if (std::memcmp(&out[static_cast<std::size_t>(t.loopEnd + 1 + k)], &out[static_cast<std::size_t>(t.loopStart + k % length)], 4) != 0) return false;
    }
    return true;
}

}  // namespace

int main() {
    const std::filesystem::path dat = GameDir() / "SimCity_1.dat";
    if (!std::filesystem::exists(dat)) {
        std::printf("SKIP sndsys_bank: no test bed at %s\n", dat.string().c_str());
        return 0;
    }
    dbpf::Package package;
    CHECK(package.Open(dat.string()));
    SetUpEngine();
    // the looped PCM unpacker (GOG Windows build 0x008734b0 / 0x00873440): 16-bit samples 0..7 with the loop 2..5 play
    // 0 1 2 3 4 5, then 2 3 4 5 again; the control is the one-shot unpacker, which runs out after sample 7
    {
        const Addr pcm = _SNDMEMI_allocz(8 * 2);
        for (int i = 0; i < 8; ++i) wr16(pcm + static_cast<Addr>(i) * 2, static_cast<std::uint32_t>((i + 1) * 1000));
        auto run = [&](std::uint32_t init, std::int32_t frames) {
            const Addr state = _SNDMEMI_allocz(0x30);
            const Addr params = _SNDMEMI_allocz(0x28);
            wr32(params, pcm);
            wr32(params + 0xc, 8);
            wr32(params + 0x10, 2);
            wr32(params + 0x14, 5);
            wr32(params + 0x18, 1);
            CallFilterInit(init, state, params);
            const Addr chunk = _SNDMEMI_allocz(static_cast<std::uint32_t>(frames) * 4);
            const std::int32_t status = CallFilterProcess(rd32(state), state, frames, 0, chunk, 0);
            const float* f = HostF(chunk, static_cast<std::uint32_t>(frames));
            std::vector<float> out(f, f + frames);
            out.push_back(static_cast<float>(status));
            _SNDMEMI_free(chunk); _SNDMEMI_free(params); _SNDMEMI_free(state);
            return out;
        };
        const std::vector<float> looped = run(code::SFILTER_unpacklfinit, 14);
        const int expect[14] = {1, 2, 3, 4, 5, 6, 3, 4, 5, 6, 3, 4, 5, 6};
        bool same = looped[14] == 1.0f;
        for (int i = 0; i < 14; ++i) same = same && looped[static_cast<std::size_t>(i)] == static_cast<float>(expect[i] * 1000);
        CHECK(same);
        const std::vector<float> once = run(code::SFILTER_unpackfinit, 14);
        CHECK(once[13] == 0.0f && once[7] == 8000.0f);
        _SNDMEMI_free(pcm);
    }
    const std::int32_t baseline = Entries();
    const char* outDir = std::getenv("SC4_TEST_OUT");
    std::FILE* census = outDir ? std::fopen((std::filesystem::path(outDir) / "census.txt").string().c_str(), "w") : nullptr;

    int bankFiles = 0, timbres = 0, stereo = 0, looped = 0, clipped = 0, mismatches = 0, loopFailures = 0;
    bool controlDone = false;
    for (const dbpf::Entry& e : package.Entries()) {
        if (e.id.type != 0 || e.id.group != 0x8a5971c5) continue;
        std::vector<std::uint8_t> bytes;
        if (!package.Read(e, bytes) || bytes.size() < 0x38 || bytes[0] != 'A' || bytes[1] != 'B') continue;
        ++bankFiles;
        const Addr file = MapBlock(static_cast<std::uint32_t>(bytes.size()));
        CopyIn(file, bytes.data(), static_cast<std::uint32_t>(bytes.size()));
        CHECK(rd8(file + 2) == 9);
        if (rd32(file + 0x1c) == 0) {   // a module bank without sounds (0xebf44df7, the default bank)
            UnmapBlock(file);
            continue;
        }
        const Addr bank = file + rd32(file + 0x1c);
        CHECK(rd32(bank) == 0x6c4b4e42u);   // "BNKl"
        Frame handle(4);
        CHECK(_SNDbankadd(handle, bank) == 8);
        const std::int32_t slot = rds32(handle);
        CHECK(slot >= 0 && slot < 0x10);
        CHECK(SNDBANKI_valid(slot) == 0);

        bool first = true;
        for (std::int32_t p = 0; p < rd16(bank + 6); ++p) {
            const Addr patch = SNDBANKI_getppatch(bank, p);
            if (patch == 0) continue;
            CHECK(rd32(patch) == 0x00005450u);   // "PT\0\0"
            Frame frame(0xa0 + 4);
            const Addr header = frame.at();
            const Addr cursor = frame.at() + 0xa0;
            wr32(cursor, patch + 4);
            std::int32_t more;
            int index = 0;
            do {
                more = SNDI_parsetimbre(cursor, header);
                const Timbre t = ReadHeader(header, bank);
                ++timbres;
                CHECK(t.codec == 10);
                CHECK(t.rate == 22050);
                CHECK(t.channels == 1 || t.channels == 2);
                CHECK(t.samples > 0);
                if (t.channels == 2) ++stereo;
                std::vector<std::vector<float>> decoded;
                for (int c = 0; c < t.channels; ++c) {
                    const std::uint32_t blocks = static_cast<std::uint32_t>((t.samples + 27) / 28);
                    CHECK(t.data[c] >= file && t.data[c] + blocks * 15 <= file + bytes.size());
                    decoded.push_back(DecodeOneShot(t.data[c], t.samples));
                    // the hardware path's conversion (whole sample, no loop trim) must agree sample for sample
                    const Addr pcm = MapBlock(static_cast<std::uint32_t>(t.samples) * 2);
                    CHECK(pcm != 0);
                    if (pcm != 0) {
                        SNDDRV_convertsample(t.data[c], 10, -1, -1, t.samples, pcm, 8);
                        for (std::int32_t i = 0; i < t.samples; ++i) {
                            const float v = decoded.back()[static_cast<std::size_t>(i)];
                            if (!std::isfinite(v)) ++mismatches;
                            if (v > 32767.0f || v < -32768.0f) ++clipped;
                            if (rds16(pcm + static_cast<Addr>(i) * 2) != To16(v)) ++mismatches;
                        }
                        UnmapBlock(pcm);
                    }
                }
                if (t.loopEnd > 0 && t.loopStart >= 0 && t.loopEnd < t.samples) {
                    ++looped;
                    const std::int32_t length = t.loopEnd - t.loopStart + 1;
                    const std::vector<float> loop = DecodeLooped(t, t.loopEnd + 1 + 3 * length, false);
                    const bool repeats = LoopRepeats(loop, t);
                    // the first pass is the one-shot decode up to the loop end, except the two samples before the restart,
                    // which hold the decoder history decodexac stores in front of its output (original quirk)
                    std::int32_t firstDiff = -1;
                    for (std::int32_t i = 0; i <= t.loopEnd - 2 && firstDiff < 0; ++i) {
                        if (std::memcmp(&loop[static_cast<std::size_t>(i)], &decoded[0][static_cast<std::size_t>(i)], 4) != 0) firstDiff = i;
                    }
                    if (!repeats || firstDiff >= 0) {
                        if (++loopFailures <= 6) {
                            std::int32_t k = 0;
                            const std::int32_t len = t.loopEnd - t.loopStart + 1;
                            while (k < 2 * len && t.loopEnd + 1 + k < static_cast<std::int32_t>(loop.size()) &&
                                   (k % len >= len - 2 ||
                                    std::memcmp(&loop[static_cast<std::size_t>(t.loopEnd + 1 + k)], &loop[static_cast<std::size_t>(t.loopStart + k % len)], 4) == 0)) ++k;
                            std::printf("loop %08x p%d: samples %d loop %d..%d size %zu repeats %d (first bad %d) first-pass diff at %d\n", e.id.instance, p,
                                        t.samples, t.loopStart, t.loopEnd, loop.size(), int(repeats), k, firstDiff);
                            if (firstDiff >= 0) for (std::int32_t i = firstDiff - 2; i < firstDiff + 4; ++i) std::printf("   [%d] loop %.3f one-shot %.3f\n", i, loop[i], i < t.samples ? decoded[0][i] : -1.0f);
                        }
                    }
                    if (!controlDone && t.loopStart % 28 != 0 && length > 0x480) {
                        controlDone = true;
                        const std::vector<float> wiped = DecodeLooped(t, t.loopEnd + 1 + 3 * length, true);
                        CHECK(!LoopRepeats(wiped, t));   // control: the loop check sees a wrong history
                    }
                }
                if (census) {
                    double peak = 0;
                    for (float v : decoded[0]) peak = std::fmax(peak, std::fabs(v));
                    std::fprintf(census, "%08x patch %d timbre %d: ch %d rate %d samples %d loop %d..%d peak %.0f\n", e.id.instance,
                                 p, index, t.channels, t.rate, t.samples, t.loopStart, t.loopEnd, peak);
                }
                if (outDir && first) {
                    first = false;
                    std::vector<std::int16_t> pcm;
                    for (std::int32_t i = 0; i < t.samples; ++i) {
                        for (int c = 0; c < t.channels; ++c) pcm.push_back(To16(decoded[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]));
                    }
                    char name[64];
                    std::snprintf(name, sizeof name, "bank_%08x_p%d.wav", e.id.instance, p);
                    WriteWav(std::filesystem::path(outDir) / name, pcm, t.channels, t.rate);
                }
                ++index;
            } while (more != 0);
        }
        CHECK(_SNDbankremove(slot) == 0);
        CHECK(SNDBANKI_valid(slot) == -8);
        UnmapBlock(file);
    }
    if (census) std::fclose(census);
    std::printf("sndsys_bank: %d bank files, %d timbres (%d stereo, %d looped), %d over 16-bit range, %d mismatches, %d loop failures\n",
                bankFiles, timbres, stereo, looped, clipped, mismatches, loopFailures);
    CHECK(bankFiles >= 40);
    CHECK(timbres == 904);
    CHECK(mismatches == 0);
    CHECK(loopFailures == 0);
    CHECK(looped > 0);
    CHECK(controlDone);
    CHECK(Entries() == baseline);
    CHECK(Faults() == 0);
    if (failures == 0) std::printf("PASS sndsys_bank\n");
    return failures == 0 ? 0 : 1;
}
