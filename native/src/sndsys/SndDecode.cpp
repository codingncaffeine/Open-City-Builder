// The sample decoders and the unpack filters of the software voices (EA-XA, PCM 8 / 16 bit).
//
// EA-XA (SND::CEAXABLKDecf, i386 0x00595b7c..0x00595ef4): 15-byte blocks of 28 samples per channel; the block's first byte
// selects a predictor (high nibble, SND::xafilterf) and a shift (low nibble, rows of SND::xatablef, which holds the
// shifted nibble values already as floats); each sample is  c1 * s[-1] + table[shift][nibble] + c2 * s[-2]  in single
// precision, in that order. Output floats are on the 16-bit scale (not normalized).
//
// Filter state layout shared by every SFILTER (the original's): +0 process function, +4 restore function, +0x18 u16,
// +0x1a u8, then the filter's own fields from +0x1c. UNPACKINITPARAMS: +0 data, +4, +8, +0xc samples, +0x10 loop start,
// +0x14 loop end, +0x18 16-bit flag, +0x1c voice, +0x20 CPU type, +0x24 (out) the get-frame function.
#include "sndsys/SndSys.h"

#include <cstdio>

#pragma clang fp contract(off)

namespace sndsys {

namespace {
// SND::CODANew / SND::CODADelete (0x00c70ba8 / 0x00c70ba4): the allocator the codec objects use (MIX_create sets them
// to SNDI_New / SNDI_Delete).
constexpr Addr kCODANew = DataAddr(0x00c70ba8);
constexpr Addr kCODADelete = DataAddr(0x00c70ba4);
}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// EA-XA
// ---------------------------------------------------------------------------------------------------------------
namespace SND {

void CODASetNew(std::uint32_t fn) { wr32(kCODANew, fn); }        // @ 0x00595b48
void CODASetDelete(std::uint32_t fn) { wr32(kCODADelete, fn); }  // @ 0x00595b5c

// SND::decodexac(MXAPACKETF*) @ 0x00595b7c: decode whole blocks while the sample count is positive (a count below 28
// still decodes one full block). The source cursor is restored at the end: the caller advances it. Quirk kept: the
// predictor history is first stored in the two floats BEFORE the output (out[-2], out[-1]); SNDDRV_convertsample leaves
// room for them, the unpackers do not (on a continuous decode they rewrite the same values; where the looping unpacker
// restarts the loop they become the history left by the block past the loop end).
void decodexac(Addr packet) {
    const Addr source = rd32(packet + 0xc);
    wr32(rd32(packet + 0x10) - 8, rd32(packet + 8));
    wr32(rd32(packet + 0x10) - 4, rd32(packet + 4));
    Addr out = rd32(packet + 0x10);
    while (rds32(packet) > 0) {
        Addr src = rd32(packet + 0xc);
        const std::uint8_t head = rd8(src);
        wr32(packet, rd32(packet) - 0x1c);
        const float c1 = rdf(g_xafilterf + static_cast<Addr>(head >> 4) * 4);
        const float c2 = rdf(g_xafilterf + 0x10 + static_cast<Addr>(head >> 4) * 4);
        const std::uint32_t row = static_cast<std::uint32_t>(rd8(src) & 0xf) * 0x10;
        src += 1;
        wr32(packet + 0xc, src);
        for (int i = 0; i < 0xe; ++i) {
            const std::uint8_t b = rd8(rd32(packet + 0xc) + static_cast<Addr>(i));
            float x = c1 * rdf(out - 4);
            x = x + rdf(g_xatablef + (row + (b >> 4)) * 4);
            x = x + c2 * rdf(out - 8);
            wrf(out, x);
            const Addr o = rd32(packet + 0x10);
            float y = c1 * rdf(o);
            y = y + rdf(g_xatablef + (row + (b & 0xfu)) * 4);
            y = y + c2 * rdf(o - 4);
            wrf(o + 4, y);
            out = rd32(packet + 0x10) + 8;
            wr32(packet + 0x10, out);
        }
        wr32(packet + 0xc, rd32(packet + 0xc) + 0xe);
    }
    wr32(packet + 8, rd32(out - 8));
    wr32(packet + 4, rd32(out - 4));
    wr32(packet + 0xc, source);
}

// operator new(unsigned long) @ 0x00595cac (through SND::CODANew) + CEAXABLKDecf() @ 0x00595cd4
Addr CEAXABLKDecf_new() {
    const std::uint32_t allocator = rd32(kCODANew);
    Addr self = 0;
    if (allocator == code::SNDI_New) {
        self = SNDI_New(0xa8);
    } else {
        std::fprintf(stderr, "sndsys: CODANew %08x is not a known allocator\n", allocator);
        return 0;
    }
    wr32(self + 0xc, 0);
    wr32(self + 8, 0);
    wr32(self + 4, 0);
    wr32(self + 0x98, 0);
    wr32(self + 0x9c, 0);
    wr32(self, code::decodexac);   // the block decoder the partial-block path calls through
    return self;
}

// ~CEAXABLKDecf() @ 0x00830388 (empty) + operator delete(void*) @ 0x00595cc0 (through SND::CODADelete)
void CEAXABLKDecf_delete(Addr self) {
    const std::uint32_t deallocator = rd32(kCODADelete);
    if (deallocator == code::SNDI_Delete) {
        SNDI_Delete(self);
    } else {
        std::fprintf(stderr, "sndsys: CODADelete %08x is not a known deallocator\n", deallocator);
    }
}

// CEAXABLKDecf::Feed(void*, int, int) @ 0x00595d0c: refused while samples of the previous feed are left.
std::int32_t CEAXABLKDecf_Feed(Addr self, Addr data, std::int32_t bytes, std::int32_t samples) {
    if (data == 0 || rd32(self + 8) != 0) return -1;
    wr32(self + 8, static_cast<std::uint32_t>(samples));
    wr32(self + 0xc, static_cast<std::uint32_t>(bytes));
    wr32(self + 0xa0, data);
    return 0;
}

// CEAXABLKDecf::Decode(float**, int) @ 0x00595d3e: up to `samples` samples to *outCursor. Samples left over from a
// partial block (+4 count, +0x10 cursor into the block buffer at +0x24) go first, then whole blocks straight into the
// output, then a last partial block decoded into the buffer and copied out. Returns the number of samples written.
std::int32_t CEAXABLKDecf_Decode(Addr self, Addr outCursor, std::int32_t samples) {
    wr32(self + 0xa4, rd32(outCursor));
    std::int32_t done = 0;
    const std::int32_t left = rds32(self + 8);
    if (left == 0) return 0;
    std::int32_t want = samples;
    if (left <= samples) want = left;
    done = rds32(self + 4);
    if (done == 0) {
        done = 0;
    } else {
        if (want < done) done = want;
        for (std::int32_t i = 0; i < done; ++i) {
            wr32(rd32(self + 0xa4), rd32(rd32(self + 0x10)));
            wr32(self + 0xa4, rd32(self + 0xa4) + 4);
            wr32(self + 0x10, rd32(self + 0x10) + 4);
        }
        wr32(self + 8, rd32(self + 8) - static_cast<std::uint32_t>(done));
        wr32(self + 4, rd32(self + 4) - static_cast<std::uint32_t>(done));
        want -= done;
    }
    const std::int32_t whole = (want / 0x1c) * 0x1c;
    wr32(self + 0x94, static_cast<std::uint32_t>(whole));
    const std::int32_t rest = want % 0x1c;
    if (whole > 0) {
        decodexac(self + 0x94);
        wr32(self + 8, rd32(self + 8) + static_cast<std::uint32_t>((want / 0x1c) * -0x1c));
        done += whole;
        wr32(self + 0xa0, rd32(self + 0xa0) + static_cast<std::uint32_t>((whole / 0x1c) * 0xf));
    }
    if (rest > 0) {
        const Addr out = rd32(self + 0xa4);
        wr32(self + 0xa4, self + 0x24);
        wr32(self + 0x94, static_cast<std::uint32_t>(rest));
        if (rd32(self) == code::decodexac) {
            decodexac(self + 0x94);
        } else {
            std::fprintf(stderr, "sndsys: XA block decoder %08x unknown\n", rd32(self));
        }
        wr32(self + 8, rd32(self + 8) - static_cast<std::uint32_t>(rest));
        wr32(self + 0xa0, rd32(self + 0xa0) + 0xf);
        wr32(self + 0x10, rd32(self + 0xa4) + rd32(self + 0x94) * 4);
        wr32(self + 4, static_cast<std::uint32_t>(-rds32(self + 0x94)));
        Addr block = rd32(self + 0xa4) - 0x70;
        wr32(self + 0xa4, block);
        for (std::int32_t i = 0;;) {
            wr32(out + static_cast<Addr>(i) * 4, rd32(static_cast<Addr>(i) * 4 + block));
            ++i;
            if (rest == i) break;
            block = rd32(self + 0xa4);
        }
        done += rest;
    }
    if (rds32(self + 8) < 1) wr32(self + 4, 0);
    return done;
}

std::uint64_t CEAXABLKDecf_GetState(Addr self) { return rd64(self + 0x98); }   // @ 0x00595ec2
void CEAXABLKDecf_SetState(Addr self, Addr state) {                              // @ 0x00595ed6
    wr32(self + 0x98, rd32(state));
    wr32(self + 0x9c, rd32(state + 4));
}

}  // namespace SND

// SFILTER_unpackxaf @ 0x00593314: the one-shot XA unpacker; zero-fills past the end, -1 once everything was delivered.
std::int32_t SFILTER_unpackxaf(Addr self, std::int32_t frames, Addr, Addr out, std::int32_t) {
    if (!(rds32(self + 0x28) < rds32(self + 0x24))) return -1;
    Frame cursor(4);
    wr32(cursor, out);
    std::int32_t n = SND::CEAXABLKDecf_Decode(rd32(self + 0x1c), cursor, frames);
    wr32(self + 0x28, rd32(self + 0x28) + static_cast<std::uint32_t>(n));
    const Addr end = out + static_cast<Addr>(n) * 4;
    if (n < frames) {
        Memset(end, 0, static_cast<std::uint32_t>(frames - n) * 4);
        n += frames - n;
    }
    return n;
}

std::int32_t SFILTER_unpackgetframexaf(Addr self) { return rds32(self + 0x28); }   // @ 0x0059338e

// SFILTER_unpackxafrestore @ 0x0059339a
void SFILTER_unpackxafrestore(Addr self) {
    const Addr decoder = rd32(self + 0x1c);
    if (decoder == 0) return;
    SND::CEAXABLKDecf_delete(decoder);
}

// SFILTER_unpackxafinit @ 0x005933c6: the whole sample is fed at once (bytes = samples * 4 as the original passes).
void SFILTER_unpackxafinit(Addr self, Addr params) {
    wr32(self, code::SFILTER_unpackxaf);
    wr32(self + 4, code::SFILTER_unpackxafrestore);
    wr32(self + 0x20, rd32(params));
    wr32(self + 0x24, rd32(params + 0xc));
    wr32(self + 0x28, 0);
    wr32(self + 0x1c, SND::CEAXABLKDecf_new());
    wr32(params + 0x24, code::SFILTER_unpackgetframexaf);
    SND::CEAXABLKDecf_Feed(rd32(self + 0x1c), rd32(self + 0x20), rds32(self + 0x24) << 2, rds32(self + 0x24));
}

// SFILTER_unpackxalf @ 0x00598a9c: the looping XA unpacker. The first call feeds the blocks before the loop start (whole
// blocks only); whenever the decoder runs dry the loop region (from the block that holds the loop start to the loop
// end) is fed again. The first time the decoder's predictor history at the loop is saved (+0x3c), later passes restore
// it and decode the samples of the first block that lie before the loop start into a scratch buffer, dropping them.
std::int32_t SFILTER_unpackxalf(Addr self, std::int32_t frames, Addr, Addr out, std::int32_t) {
    Frame locals(0x70 + 8 + 8);
    const Addr scratch = locals.at();          // local_8c: 28 floats
    const Addr state = locals.at() + 0x70;     // local_1c
    const Addr cursor = locals.at() + 0x78;    // local_10 / local_14
    wr32(cursor, out);
    if (rd32(self + 0x30) == 0) {
        const std::int32_t blocks = rds32(self + 0x34) / 0x1c;
        SND::CEAXABLKDecf_Feed(rd32(self + 0x1c), rd32(self + 0x20), blocks * 0x70, blocks * 0x1c);
        wr32(self + 0x30, 1);
    }
    std::int32_t total = 0;
    while (frames != 0) {
        std::int32_t n = SND::CEAXABLKDecf_Decode(rd32(self + 0x1c), cursor, frames);
        total += n;
        wr32(cursor, rd32(cursor) + static_cast<Addr>(n) * 4);
        wr32(self + 0x28, rd32(self + 0x28) + static_cast<std::uint32_t>(n));
        if (n < frames) {
            frames -= n;
            const std::int32_t into = rds32(self + 0x34) % 0x1c;
            const std::int32_t start = rds32(self + 0x34) - into;
            const std::int32_t length = (rds32(self + 0x38) - start) + 1;
            wr32(self + 0x28, static_cast<std::uint32_t>(start));
            SND::CEAXABLKDecf_Feed(rd32(self + 0x1c), static_cast<Addr>((start / 0x1c) * 0xf) + rd32(self + 0x20),
                                   length * 4, length);
            if (rd32(self + 0x2c) == 0) {
                const std::uint64_t saved = SND::CEAXABLKDecf_GetState(rd32(self + 0x1c));
                wr64(self + 0x3c, saved);
                wr64(state, saved);
                n = SND::CEAXABLKDecf_Decode(rd32(self + 0x1c), cursor, frames);
                total += n;
                wr32(cursor, rd32(cursor) + static_cast<Addr>(n) * 4);
                wr32(self + 0x28, rd32(self + 0x28) + static_cast<std::uint32_t>(n));
                frames -= n;
                wr32(self + 0x2c, 1);
            } else {
                wr32(state, rd32(self + 0x3c));
                wr32(state + 4, rd32(self + 0x40));
                SND::CEAXABLKDecf_SetState(rd32(self + 0x1c), state);
                Frame skip(4);
                wr32(skip, scratch);
                n = SND::CEAXABLKDecf_Decode(rd32(self + 0x1c), skip, into);
                wr32(self + 0x28, rd32(self + 0x28) + static_cast<std::uint32_t>(n));
            }
        } else {
            frames -= n;
        }
    }
    return total;
}

std::int32_t SFILTER_unpackgetframexalf(Addr self) { return rds32(self + 0x28); }   // @ 0x00598c98

// SFILTER_unpackxalfrestore @ 0x00598ca4
void SFILTER_unpackxalfrestore(Addr self) {
    const Addr decoder = rd32(self + 0x1c);
    if (decoder == 0) return;
    SND::CEAXABLKDecf_delete(decoder);
}

// SFILTER_unpackxalfinit @ 0x00598cd0: nothing is fed yet (the first process call does it).
void SFILTER_unpackxalfinit(Addr self, Addr params) {
    wr32(self, code::SFILTER_unpackxalf);
    wr32(self + 4, code::SFILTER_unpackxalfrestore);
    wr32(self + 0x20, rd32(params));
    wr32(self + 0x24, rd32(params + 0xc));
    wr32(self + 0x28, 0);
    wr32(self + 0x2c, 0);
    wr32(self + 0x30, 0);
    wr32(self + 0x34, rd32(params + 0x10));
    wr32(self + 0x38, rd32(params + 0x14));
    wr32(self + 0x1c, SND::CEAXABLKDecf_new());
    wr32(params + 0x24, code::SFILTER_unpackgetframexalf);
}

// ---------------------------------------------------------------------------------------------------------------
// PCM
// ---------------------------------------------------------------------------------------------------------------

// _inits8toftable @ 0x005993ec: signed 8-bit sample -> float on the 16-bit scale.
void _inits8toftable() {
    const float scale = 256.0f;   // the literal at 0x00a70898
    std::uint32_t v = 0xffffff80u;
    do {
        wrf(g_s8toftable + (v & 0xffu) * 4, static_cast<float>(static_cast<std::int32_t>(v)) * scale);
        ++v;
    } while (v != 0x80);
}

// _decode8x87 @ 0x0059930c
void _decode8x87(std::int32_t count, Addr in, Addr out) {
    for (std::int32_t i = 0; i < count; ++i) {
        wr32(out + static_cast<Addr>(i) * 4, rd32(g_s8toftable + static_cast<Addr>(rd8(in + static_cast<Addr>(i))) * 4));
    }
}

// _decode16x87 @ 0x00598d64
void _decode16x87(std::int32_t count, Addr in, Addr out) {
    for (std::int32_t i = 0; i < count; ++i) {
        wrf(out + static_cast<Addr>(i) * 4, static_cast<float>(static_cast<std::int32_t>(rds16(in + static_cast<Addr>(i) * 2))));
    }
}

// SFILTER_unpackf @ 0x005948dc: the one-shot PCM unpacker (8-bit through the table, 16-bit through the mixer's
// decode16 routine at _sndmix+0x200).
std::int32_t SFILTER_unpackf(Addr self, std::int32_t frames, Addr, Addr out, std::int32_t) {
    const std::uint32_t at = rd32(self + 0x20);
    if (!(at < rd32(self + 0x24))) return -1;
    wr32(self + 0x20, at + static_cast<std::uint32_t>(frames));
    auto decode16 = [](std::int32_t count, Addr in, Addr o) {
        const std::uint32_t fn = rd32(g_sndmix + 0x200);
        if (fn == code::decode16x87) {
            _decode16x87(count, in, o);
        } else {
            std::fprintf(stderr, "sndsys: decode16 routine %08x unknown\n", fn);
        }
    };
    if (at + static_cast<std::uint32_t>(frames) < rd32(self + 0x24)) {
        if (rd32(self + 0x28) == 0) {
            _decode8x87(frames, at + rd32(self + 0x1c), out);
        } else {
            decode16(frames, rd32(self + 0x1c) + at * 2, out);
        }
    } else {
        const std::int32_t n = static_cast<std::int32_t>(rd32(self + 0x24) - at);
        if (rd32(self + 0x28) == 0) {
            _decode8x87(n, at + rd32(self + 0x1c), out);
        } else {
            decode16(n, rd32(self + 0x1c) + at * 2, out);
        }
        Memset(out + static_cast<Addr>(n) * 4, 0, static_cast<std::uint32_t>(frames - n) * 4);
    }
    return 1;
}

std::int32_t SFILTER_unpackfgetframe(Addr self) { return rds32(self + 0x20); }   // @ 0x005948d0

// SFILTER_unpacklf (GOG Windows build 0x00873440): the looped PCM sample. Frames are copied from the play position up to
// the loop end (inclusive); past it the position goes back to the loop start, until the request is filled.
std::int32_t SFILTER_unpacklf(Addr self, std::int32_t frames, Addr, Addr out, std::int32_t) {
    while (frames > 0) {
        const std::uint32_t at = rd32(self + 0x20);
        std::int32_t count = static_cast<std::int32_t>(rd32(self + 0x28) - at + 1);
        if (frames < count) count = frames;
        if (rd32(self + 0x2c) != 0) {
            const std::uint32_t fn = rd32(g_sndmix + 0x200);
            if (fn == code::decode16x87) _decode16x87(count, rd32(self + 0x1c) + at * 2, out);
            else std::fprintf(stderr, "sndsys: decode16 routine %08x unknown\n", fn);
        } else {
            _decode8x87(count, at + rd32(self + 0x1c), out);
        }
        const std::uint32_t next = at + static_cast<std::uint32_t>(count);
        frames -= count;
        wr32(self + 0x20, next);
        out += static_cast<Addr>(count) * 4;
        if (next > rd32(self + 0x28)) wr32(self + 0x20, rd32(self + 0x24));
    }
    return 1;
}

// SFILTER_unpacklfinit (GOG Windows build 0x008734b0): the sample, position 0, the loop start and end, the 16-bit flag;
// the frame position is read through the one-shot reader.
void SFILTER_unpacklfinit(Addr self, Addr params) {
    wr32(self, code::SFILTER_unpacklf);
    wr32(self + 0x1c, rd32(params));
    wr32(self + 0x20, 0);
    wr32(self + 0x24, rd32(params + 0x10));
    wr32(self + 0x28, rd32(params + 0x14));
    wr32(self + 0x2c, rd32(params + 0x18));
    wr32(params + 0x24, code::SFILTER_unpackfgetframe);
}

// SFILTER_unpackfinit @ 0x005949ce
void SFILTER_unpackfinit(Addr self, Addr params) {
    wr32(self, code::SFILTER_unpackf);
    wr32(self + 0x1c, rd32(params));
    wr32(self + 0x20, 0);
    wr32(self + 0x24, rd32(params + 0xc));
    wr32(self + 0x28, rd32(params + 0x18));
    wr32(params + 0x24, code::SFILTER_unpackfgetframe);
}

// ---------------------------------------------------------------------------------------------------------------
// calls through stored function pointers
// ---------------------------------------------------------------------------------------------------------------

std::int32_t CallFilterProcess(std::uint32_t fn, Addr state, std::int32_t frames, Addr in, Addr out, std::int32_t channel) {
    switch (fn) {
    case code::SFILTER_unpackxaf: return SFILTER_unpackxaf(state, frames, in, out, channel);
    case code::SFILTER_unpackxalf: return SFILTER_unpackxalf(state, frames, in, out, channel);
    case code::SFILTER_unpackf: return SFILTER_unpackf(state, frames, in, out, channel);
    case code::SFILTER_unpacklf: return SFILTER_unpacklf(state, frames, in, out, channel);
    case code::SFILTER_rsf: return SFILTER_rsf(state, frames, in, out, channel);
    case code::SFILTER_ft16: return SFILTER_ft16(state, frames, in, out, channel);
    case code::SFILTER_lpfRC: return SFILTER_lpfRC(state, frames, in, out, channel);
    case code::SFILTER_hpfFIR8: return SFILTER_hpfFIR8(state, frames, in, out, channel);
    default:
        std::fprintf(stderr, "sndsys: filter process %08x not ported\n", fn);
        return -1;
    }
}

void CallFilterRestore(std::uint32_t fn, Addr state) {
    switch (fn) {
    case 0: return;
    case code::SFILTER_unpackxafrestore: SFILTER_unpackxafrestore(state); return;
    case code::SFILTER_unpackxalfrestore: SFILTER_unpackxalfrestore(state); return;
    default: std::fprintf(stderr, "sndsys: filter restore %08x not ported\n", fn);
    }
}

void CallFilterInit(std::uint32_t fn, Addr state, Addr params) {
    switch (fn) {
    case code::SFILTER_unpackxafinit: SFILTER_unpackxafinit(state, params); return;
    case code::SFILTER_unpackxalfinit: SFILTER_unpackxalfinit(state, params); return;
    case code::SFILTER_unpackfinit: SFILTER_unpackfinit(state, params); return;
    case code::SFILTER_unpacklfinit: SFILTER_unpacklfinit(state, params); return;
    default: std::fprintf(stderr, "sndsys: filter init %08x not ported\n", fn);
    }
}

std::int32_t CallGetFrame(std::uint32_t fn, Addr state) {
    switch (fn) {
    case code::SFILTER_unpackgetframexaf: return SFILTER_unpackgetframexaf(state);
    case code::SFILTER_unpackgetframexalf: return SFILTER_unpackgetframexalf(state);
    case code::SFILTER_unpackfgetframe: return SFILTER_unpackfgetframe(state);
    default:
        std::fprintf(stderr, "sndsys: get-frame %08x not ported\n", fn);
        return 0;
    }
}

}  // namespace sndsys
