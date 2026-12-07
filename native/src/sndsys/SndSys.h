// EA's SNDSYS/AEMS sound library, ported from the i386 build (0x00588d98..0x0059ab8c). The library runs over the 32-bit
// arena of SndArena.h: every pointer argument and result below is an arena address (Addr). Names are the original's.
//
// Map of the library (374 functions; the call graph from the AEMS event system down):
//   game  cSC4AudioAEMSEventSystem -> _SNDSYS_getopts/_setopts, _SNDSYSI_init, _SNDfxinitbus, _SNDmastervol,
//         _SNDSYS_entercritical/_leavecritical, _SNDSYS_restore, and the _SNDAEMS_* function pointers
//         (addsystem, addmodulebank, removemodulebank, removesystem, beginevent, endevent, setglobal)
//   SNDSYS    system: init / restore / options, the 100 Hz server (SNDSYSI_100hzserver: per-voice pitch, volume and
//             timing), voices (SNDVOICEI_*), effect buses (SNDCTRLI_*, _SNDfx*), pitch / volume math (iSNDcalc*),
//             random numbers, the pan law (SNDI_aztospkrvol), mutexes, 64-bit helpers
//   SNDMEMI   the allocator over the game's memory block (SndMem.cpp)
//   AEMS      the event interpreter: the system blob (events, layers, input parameters, triggers), module banks of
//             component graphs (_SNDAEMSI_resolvemodulebank), instances (_createinstance / _reordermodule*), event begin
//             and end (_stufftrigger / _stuffparam), the per-tick update of every component (_AEMSI_update*: oscillator,
//             envelope, random, counter, mux/demux, arithmetic, tables, delays, state generator, send, ramp, merge) and the
//             player components that start and steer bank patches (SNDAEMSI_updateplayerbank)
//   SNDBANK   sound banks (BANKVER5 inside the module bank file): _SNDbankadd / _SNDbankremove, patch lookup, the timbre
//             tag parser SNDI_parsetimbre (SndBank.cpp), and playback: _SNDBANK_play -> SNDBANKI_playpatch ->
//             SNDBANKI_playtimbre -> SNDPLATFORM_playtimbre -> SNDDRV_play
//   decoders  EA-XA (SND::CEAXABLKDecf, SND::decodexac; one-shot, looped and packet unpackers), MicroTalk (initmut /
//             decodemut and its bit reader, LPC filter and interpolator), PCM 8 / 16 bit (SndDecode.cpp)
//   SFILTER   the filter graph a software voice runs through: unpackers, the resampler (SFILTER_rsf), low / high / band
//             pass FIR8 and RC filters, resonator, splitter, amplifier, echo, the time stretcher, the mixer filter, the
//             "sarv" (software voice), "dsrv" (DirectSound hardware voice) and "dynrv" (streamed voice) drivers
//   MIX       the software mixer: voices (_MIX_playinit / _play / _stop), per-slice mixing with volume ramps
//             (_MIX_audioslice), reverb (_MIX_initreverb, SNDMIXI_fx*), interleaving into the output (_MIX_audio)
//   SNDDX / SNDDRV  the DirectSound driver: device caps, the streaming output buffer filled by SNDDX_serve from a timer
//             thread (SNDDRV_wintimer -> SNDDRV_directserver -> SNDDX_serve -> SNDDRV_mixaudio -> 100 Hz server + MIX),
//             hardware buffers for static timbres (SNDDX_create3dbuf -> SNDDX_createslot -> SNDDRV_convertsample)
//   SNDSTRM / SNDPKTPLAY  streams and packet players (AEMS stream records)
//
// What the shipped data uses: every one of the 904 timbres in the ~40 banks of SimCity_1.dat group 0x8a5971c5 is EA-XA
// (codec 10), mono or stereo, 22050 Hz. The output caps the Mac DirectSound layer reports give one render mode, 0x24 (the
// software mixer), so timbres play through MIX_playinit with the XA unpackers, never through hardware buffers.
#pragma once
#include <cstdint>

#include "sndsys/SndArena.h"
#include "sndsys/SndGlobals.h"

namespace sndsys {

// --- original code addresses stored as function pointers ---
namespace code {
constexpr std::uint32_t SFILTER_unpackxaf = 0x00593314;
constexpr std::uint32_t SFILTER_unpackgetframexaf = 0x0059338e;
constexpr std::uint32_t SFILTER_unpackxafrestore = 0x0059339a;
constexpr std::uint32_t SFILTER_unpackxafinit = 0x005933c6;
constexpr std::uint32_t SFILTER_unpackxalf = 0x00598a9c;
constexpr std::uint32_t SFILTER_unpackgetframexalf = 0x00598c98;
constexpr std::uint32_t SFILTER_unpackxalfrestore = 0x00598ca4;
constexpr std::uint32_t SFILTER_unpackxalfinit = 0x00598cd0;
constexpr std::uint32_t SFILTER_unpackf = 0x005948dc;
constexpr std::uint32_t SFILTER_unpackfgetframe = 0x005948d0;
constexpr std::uint32_t SFILTER_unpackfinit = 0x005949ce;
constexpr std::uint32_t decodexac = 0x00595b7c;
constexpr std::uint32_t decode16x87 = 0x00598d64;
constexpr std::uint32_t SNDI_New = 0x00594ffa;
constexpr std::uint32_t SNDI_Delete = 0x00595004;
constexpr std::uint32_t SNDbankremove = 0x00596480;
constexpr std::uint32_t SNDAEMSI_restore = 0x0058a890;
constexpr std::uint32_t AEMSI_timerupdate = 0x0058c80a;
constexpr std::uint32_t SNDAEMSI_updateplayerbank = 0x00596d52;
constexpr std::uint32_t SNDVOICEI_free = 0x0058a2aa;
constexpr std::uint32_t SNDDRV_setfx = 0x0058e234;
constexpr std::uint32_t SFILTER_sarvset3dpos = 0x0059775c;
constexpr std::uint32_t SFILTER_sarvsetfx = 0x005977d6;
constexpr std::uint32_t SFILTER_sarvsetpitch = 0x0059785e;
constexpr std::uint32_t SFILTER_sarvsettimemult = 0x005978aa;
constexpr std::uint32_t SFILTER_sarvsetlowpass = 0x005978e4;
constexpr std::uint32_t SFILTER_sarvsethighpass = 0x00597956;
constexpr std::uint32_t SFILTER_sarvgetframe = 0x00597990;
constexpr std::uint32_t SFILTER_sarvstop = 0x00597aee;
constexpr std::uint32_t mixc = 0x00595b0c;
constexpr std::uint32_t SFILTER_lpfRC = 0x00592a84;
constexpr std::uint32_t SFILTER_hpfFIR8 = 0x00593e4c;
constexpr std::uint32_t SNDMIXI_fxinit = 0x00594460;      // _sndmix+0x10 once a room is set
constexpr std::uint32_t SNDMIXI_fxadd = 0x005946b6;       // _sndmix+0x14 for a type 0 room
constexpr std::uint32_t SNDMIXI_modlapifxadd = 0x005944dc; // _sndmix+0x14 for a type 10 room
constexpr std::uint32_t SFILTER_ft16 = 0x00593fcc;
constexpr std::uint32_t SFILTER_rsf = 0x00598de4;
constexpr std::uint32_t rsflc = 0x00599558;
constexpr std::uint32_t rsfcc = 0x005990e0;
constexpr std::uint32_t rsfcsse = 0x00598dca;
constexpr std::uint32_t rsfc3dn = 0x00598dd0;
constexpr std::uint32_t SFILTER_unpacklfinit = 0x005994e0;
constexpr std::uint32_t SFILTER_unpacklf = 0x00873440;   // the GOG Windows build's address (no Mac one recorded)
constexpr std::uint32_t SFILTER_unpackpfinit = 0x0059864e;
constexpr std::uint32_t SFILTER_unpackxapfinit = 0x00598824;
constexpr std::uint32_t SFILTER_unpackmtfinit = 0x005909b6;
constexpr std::uint32_t SFILTER_unpackmtpfinit = 0x0059a3b4;
// Not an original address: the allocator the port's engine host hands _SNDAEMS_addmodulebank for the game's
// cSC4AudioAEMSSoundBank::modulebankmalloc (which returns the memory it is given).
constexpr std::uint32_t HostModuleBankMalloc = 0xfff00001;
}  // namespace code

// Filter calls through the function pointers a filter state keeps (+0 process, +4 restore) or an init table holds.
std::int32_t CallFilterProcess(std::uint32_t fn, Addr state, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
void CallFilterRestore(std::uint32_t fn, Addr state);
void CallFilterInit(std::uint32_t fn, Addr state, Addr params);
std::int32_t CallGetFrame(std::uint32_t fn, Addr state);

// --- system (SndSysCore.cpp) ---
void SNDI_mutexalloc();
void SNDI_mutexfree();
void SNDI_mutexlock();
void SNDI_mutexunlock();
void _SNDSYS_entercritical();
void _SNDSYS_leavecritical();
Addr _VirtualAlloc(Addr address, std::uint32_t bytes, std::uint32_t type, std::uint32_t protect);
void _VirtualFree(Addr address, std::uint32_t bytes, std::uint32_t type);

// --- SNDMEMI (SndMem.cpp) ---
void SNDMEMI_constrain(Addr offset, Addr gap);
void SNDMEMI_init(Addr block, std::int32_t size);
void SNDMEMI_restore();
Addr _SNDMEMI_allocz(std::int32_t bytes);
void _SNDMEMI_free(Addr p);
std::int32_t _SNDMEM_gethighwater();
Addr SNDI_New(std::uint32_t bytes);
void SNDI_Delete(Addr p);

// --- banks and timbres (SndBank.cpp) ---
std::int32_t SNDI_getb(Addr p, std::int32_t bytes);
std::int32_t SNDI_gettag(Addr info);                 // SNDTAGINFO: +0 cursor, +4 tag, +8 value, +0xc data, +0x10 length
std::int32_t SNDI_parsetimbre(Addr cursor, Addr header);   // cursor: Addr of the Addr; header: SNDIPATCHHEADER (0xa0)
std::int32_t SNDBANKI_alloc();
Addr SNDBANKI_getppatch(Addr bank, std::int32_t index);
void SNDBANKI_userdatacallback(Addr header, std::int32_t reason);
std::int32_t SNDBANKI_valid(std::int32_t bank);
std::int32_t _SNDbankadd(Addr outHandle, Addr bank);
std::int32_t _SNDbankremove(std::int32_t bank);
std::int32_t _SNDbankheadersize(std::int32_t bank);
std::int32_t _SNDbankheadercopy(Addr dst, std::int32_t bank);
std::uint32_t SNDI_validrendermode(Addr mode, Addr header);
std::int32_t SNDPLATFORM_resolvetimbre(Addr header, Addr bank);
std::int32_t SNDPLATFORM_removetimbre(Addr header);
Addr SNDDRV_addtimbre(std::uint32_t key);
void SNDDRV_removetimbre(std::uint32_t key);
Addr SNDDRV_lookuptimbre(std::uint32_t key);
std::int32_t SNDDRV_allochardwareslot();
std::int32_t SNDDX_create3dbuf(std::int32_t codec, std::int32_t rate, std::int32_t samples, std::int32_t loopStart,
                               std::int32_t loopEnd, Addr data);
std::int32_t SNDDX_createslot(std::int32_t slot);
std::int32_t SNDDX_removebuf(std::int32_t slot);
std::int32_t SNDDRV_convertsample(Addr data, std::int32_t codec, std::int32_t loopStart, std::int32_t loopEnd,
                                  std::int32_t samples, Addr out, std::int32_t bits);

// --- decoders (SndDecode.cpp) ---
namespace SND {
void CODASetNew(std::uint32_t fn);
void CODASetDelete(std::uint32_t fn);
void decodexac(Addr packet);                         // MXAPACKETF: +0 samples, +4/+8 history, +0xc source, +0x10 output
Addr CEAXABLKDecf_new();                             // operator new(0xa8) + the constructor
void CEAXABLKDecf_delete(Addr self);                 // the (empty) destructor + operator delete
std::int32_t CEAXABLKDecf_Feed(Addr self, Addr data, std::int32_t bytes, std::int32_t samples);
std::int32_t CEAXABLKDecf_Decode(Addr self, Addr outCursor, std::int32_t samples);
std::uint64_t CEAXABLKDecf_GetState(Addr self);
void CEAXABLKDecf_SetState(Addr self, Addr state);
}  // namespace SND
void _inits8toftable();
void _decode8x87(std::int32_t count, Addr in, Addr out);
void _decode16x87(std::int32_t count, Addr in, Addr out);
std::int32_t SFILTER_unpackxaf(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
std::int32_t SFILTER_unpackgetframexaf(Addr self);
void SFILTER_unpackxafrestore(Addr self);
void SFILTER_unpackxafinit(Addr self, Addr params);
std::int32_t SFILTER_unpackxalf(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
std::int32_t SFILTER_unpackgetframexalf(Addr self);
void SFILTER_unpackxalfrestore(Addr self);
void SFILTER_unpackxalfinit(Addr self, Addr params);
std::int32_t SFILTER_unpackf(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
std::int32_t SFILTER_unpackfgetframe(Addr self);
void SFILTER_unpackfinit(Addr self, Addr params);
std::int32_t SFILTER_unpacklf(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
void SFILTER_unpacklfinit(Addr self, Addr params);

// --- system (SndSystem.cpp) ---
void CallVoidHook(std::uint32_t fn, std::int32_t arg, bool withArg);
std::int32_t _SNDSYS_getopts(Addr options);
std::int32_t _SNDSYS_setopts(Addr options);
std::int32_t _SNDSYSI_init(Addr memory, std::uint32_t size);
std::int32_t _SNDSYS_inited();
std::int32_t _SNDSYS_restore();
void _SNDstopall();
std::int32_t _SNDstop(std::int32_t handle);
void SNDSYSI_100hzserver();
std::int32_t _SNDmastervol(std::int32_t volume);
std::int32_t iSNDdetunetolinear(std::int32_t cents);
void iSNDcalcpitch(std::int32_t voice);
void iSNDcalcvol(std::int32_t voice);
void SNDI_randomseed(std::uint32_t seed);
std::int32_t _iSNDrandom();
std::int32_t iSNDpatchkey(std::int32_t voice, Addr cursor);
std::int32_t SNDI_equalpower(std::int32_t x);
void SNDI_precalcaztospkrvol();
void SNDI_aztospkrvol(std::int32_t azimuth, Addr out);
std::int32_t SNDVOICEI_isreserved(std::int32_t voice, std::int32_t count);
std::int32_t SNDVOICEI_alloc(std::int32_t count, std::int32_t priority, Addr handle, std::int32_t first, std::int32_t end);
void SNDVOICEI_free(std::int32_t voice);
std::int32_t SNDVOICEI_get(std::int32_t handle);
Addr SNDCTRLI_getfxbus(std::int32_t bus, std::int32_t location);
std::uint32_t SNDCTRLI_fxbustoplayloc(std::int32_t bus);
std::int32_t _SNDfxmasterlevel(std::uint32_t bus, std::int32_t level);
std::int32_t _SNDfxinitbus(std::uint32_t bus, std::int32_t volume, std::int32_t type, std::int32_t a, std::int32_t b);
std::int32_t _SNDfxlevel(std::int32_t handle, std::int32_t bus, std::int32_t level);
std::int32_t _iSNDsin(std::uint32_t phase);
void _SNDSYS_add100hzclient(std::uint32_t fn);
void _SNDSYS_remove100hzclient(std::uint32_t fn);

// --- AEMS (SndAems.cpp, SndAemsComponents.cpp) ---
Addr CallModuleBankMalloc(std::uint32_t fn, Addr bank, std::uint32_t size, std::uint32_t total);
void _SNDAEMS_linkbank();
std::int32_t _SNDAEMSI_addsystem(Addr system);
std::int32_t _SNDAEMSI_removesystem();
void _SNDAEMSI_restore();
std::int32_t SNDAEMSI_addmodulebank(Addr bank, Addr name, std::int32_t user, std::uint32_t allocator);
void _SNDAEMSI_resolvemodulebank(Addr bank, Addr name, std::int32_t user);
std::int32_t _SNDAEMSI_removemodulebank(std::int32_t slot);
std::int32_t _SNDAEMSI_stuffparam(std::int32_t value, std::int32_t event, std::int32_t index, std::int32_t handle);
std::int32_t _SNDAEMSI_setglobal(std::int32_t index, std::int32_t value);
std::int32_t _SNDAEMSI_stufftrigger(std::int32_t event, std::int32_t kind, std::int32_t handle);
std::int32_t _SNDAEMSI_beginevent(Addr event);
std::int32_t _SNDAEMSI_endevent(std::int32_t handle, Addr event);
std::int32_t _SNDAEMSI_createinstance(Addr bank, Addr module, std::int32_t handle);
void _SNDAEMSI_reordermodule2(Addr module, Addr instance);
void _SNDAEMSI_reordermodule(Addr module, Addr instance);
std::int32_t _AEMSI_getcomponentvalue(Addr d, std::int32_t index);
Addr _AEMSI_getcomponentvaladdr(Addr d, std::int32_t index);
std::int32_t _SNDAEMSI_destroyinstance(Addr module, std::int32_t handle);
void _SNDAEMSI_updatemodule(std::int32_t bank, std::int32_t index, std::int32_t group);
void _SNDAEMSI_updatemodules(std::int32_t group);
void _AEMSI_timerupdate();
void CallComponentUpdate(std::uint32_t fn, Addr d, Addr module);
void CallPlayerHandler(std::uint32_t fn, Addr d);
std::uint32_t SNDAEMSI_getpatchnumber(std::uint32_t patch);
void SNDAEMSI_updateplayerbank(Addr d);

// --- playing (SndPlay.cpp) ---
std::int32_t CallVoiceControl(std::uint32_t fn, Addr state, std::int32_t a, std::int32_t b);
std::int32_t SNDI_clipint32(std::int32_t v, std::int32_t lo, std::int32_t hi);
std::int32_t randrange(std::int32_t range);
std::uint32_t SNDI_pantoazimuth(std::int32_t pan);
std::int32_t _SNDover(std::int32_t handle);
std::int32_t _SNDplaysetdef(Addr opts);
std::uint32_t SNDBANKI_findfreekey();
std::uint64_t iSNDmulu64(std::uint32_t a, std::uint32_t b);
std::int32_t iSNDdivu64(std::uint64_t value, std::uint32_t divisor);
std::int32_t _SNDtimeremaining(std::int32_t handle);
void SNDI_calcfxlevel(std::int32_t bus, std::int32_t voice);
std::int32_t _SNDCTRL_drylevel(std::int32_t handle, std::int32_t level);
std::int32_t _SNDBANK_play(std::int32_t bank, std::int32_t patch, Addr opts);
std::int32_t SNDBANKI_playpatch(Addr bank, Addr patch, std::int32_t bankIndex, std::int32_t patchIndex, Addr opts);
std::int32_t SNDBANKI_playtimbre(std::int32_t bankIndex, std::int32_t patchIndex, Addr bank, Addr opts, Addr h,
                                 std::int32_t key, std::int32_t velocity, std::int32_t detune);
std::int32_t SNDPLATFORM_playtimbre(Addr h, Addr bank, std::int32_t voice, std::int32_t, std::int32_t, std::int32_t lowpass,
                                    std::int32_t highpass);
std::int32_t SNDDRV_play(std::int32_t voice, std::int32_t loopStart, std::int32_t loopEnd, Addr, Addr, std::int32_t lowpass,
                         std::int32_t highpass, Addr data, std::int32_t extra, Addr extras, std::uint32_t key);
void SNDPLATFORM_getvoicerange(std::int32_t mode, Addr first, Addr end);
void SNDPLATFORM_setfxlevel(std::int32_t voice, std::int32_t bus);
std::int32_t SNDPLATFORM_stop(std::int32_t voice);
void SNDPLATFORM_setdrylevel(std::int32_t voice);
void iSNDserve();
std::int32_t SNDPLATFORM_setpitch(std::int32_t voice);
std::uint32_t SNDI_detectcpu();
void SNDPLATFORM_setvol(std::int32_t voice);
void SNDPLATFORM_lowpass(std::int32_t voice, std::int32_t value);
void SNDPLATFORM_highpass(std::int32_t voice, std::int32_t value);
std::int32_t SNDPLATFORM_timemult(std::int32_t voice, std::int32_t value);
void SNDPLATFORM_set3dpos(std::int32_t voice);
std::int32_t SNDPLATFORM_getcurframe(std::int32_t voice);
void SFILTER_sarvset3dpos(Addr s, std::int32_t azimuth, std::int32_t elevation);
void SFILTER_sarvsetfx(Addr s, std::int32_t);
void SFILTER_sarvsetpitch(Addr s, std::int32_t pitch);
void SFILTER_sarvsettimemult(Addr s, std::int32_t value);
void SFILTER_sarvsethighpass(Addr s, std::int32_t value);
void SFILTER_sarvsetlowpass(Addr s, std::int32_t value);
std::int32_t SFILTER_sarvgetframe(Addr s);
std::int32_t SFILTER_sarvinit(Addr s, Addr params);
std::int32_t SFILTER_sarvplay(Addr s);
void SFILTER_sarvstop(Addr s);
std::int32_t SNDDRV_getmastervoice(std::int32_t voice);
std::int32_t SNDDRV_getsamplechan(std::int32_t voice);

// --- mixer (SndMix.cpp) ---
void _MIX_reset();
void _MIXI_initunpack8();
void _MIXI_initunpack16();
void _MIXI_initunpackxa();
void _MIXI_initunpackmt();
void _SFILTER_add(Addr list, Addr node);
void _SFILTER_remove(Addr list, Addr node);
void _MIX_create(Addr opts);
void _MIX_destroy();
void _MIX_setresamplequality(std::uint32_t quality);
void _MIX_playinit(std::int32_t voice, std::int32_t codec, std::int32_t whole, Addr data, Addr extra, Addr stretch,
                   std::int32_t channels, std::int32_t samples, std::int32_t loopStart, std::int32_t loopEnd, std::int32_t,
                   std::int32_t, std::int32_t channel);
void _MIX_play(std::int32_t voice);
void _MIX_stop(std::int32_t voice);
void MIXI_stop(std::int32_t voice);
void _SNDMIX_setdrygain(std::int32_t voice, std::int32_t output, float gain);
void _SNDMIX_setwetgain(std::int32_t voice, std::int32_t bus, float gain);
std::int32_t _MIX_getframe(std::int32_t voice);
void _MIX_setpitch(std::int32_t voice, std::int32_t step);
void _MIX_settimemult(std::int32_t voice, std::int32_t value);
void _MIX_setlowpass(std::int32_t voice, float cutoff);
void _MIX_sethighpass(std::int32_t voice, std::int32_t cutoff);
void _SNDMIX_setmasterlowpass(float cutoff);
void _mixc(std::int32_t frames, float gain, Addr in, Addr out);
void CallMix(std::uint32_t fn, std::int32_t frames, float gain, Addr in, Addr out);
void MIXI_interpolateto0(Addr residual, Addr out);
void MIXI_interpolatemix(float from, float to, Addr in, Addr out);
std::int32_t SNDMIXI_volramp(Addr v);
void _MIX_audioslice(Addr outputs, std::int32_t frames);
void _MIX_audio(Addr outputs, std::int32_t frames);
void _MIXI_interleave(std::int32_t frames, Addr in, Addr out);
std::int32_t SFILTER_ft16(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t);
void SFILTER_ft16init(Addr self);
void SFILTER_rsfinit(Addr self, std::uint32_t cpu, std::int32_t cubic);
void SFILTER_rsfsetpitch(Addr self, std::int32_t step);
void _rsflc(std::int32_t frames, Addr in, Addr out, Addr index, Addr fraction, std::int32_t stepHigh, std::uint32_t stepLow);
void _rsfcc(std::int32_t frames, Addr in, Addr out, Addr index, Addr fraction, std::int32_t stepHigh, std::uint32_t stepLow);
std::int32_t SFILTER_rsf(Addr self, std::int32_t frames, Addr scratch, Addr out, std::int32_t);

// --- platform / DirectSound driver (SndDirect.cpp) ---
using PcmObserver = void (*)(const std::int16_t* samples, std::uint32_t count, std::uint32_t channels);
void SetManualServe(bool manual);          // tests: no service thread, the caller drives SNDDX_serve / SNDDRV_mixaudio
void SetPcmObserver(PcmObserver observer); // sees every block SNDDX_serve mixes
std::int32_t SNDDX_caps(Addr hardware, Addr eax);
void SNDDRV_3dcreate(std::int32_t probe);
void SNDDX_3drelease();
std::int32_t SNDPLATFORM_outputcaps();
std::int32_t SNDPLATFORM_outputset();
std::int32_t SNDPLATFORM_init();
std::int32_t SNDPLATFORM_restore();
std::int32_t SNDPLATFORM_fxinit(std::int32_t bus, std::int32_t location);
void SNDDRV_setfx(std::int32_t location);
std::int32_t SNDDX_fxinit(std::int32_t type, std::int32_t a, std::int32_t b);
void _MIX_restorereverb();
float SNDI_sin(float x);
float SNDI_cos(float x);
std::int32_t SFILTER_createLPFRC(Addr f);
void SFILTER_modifyLPFRC(Addr f, std::int32_t cutoff, std::int32_t rate, std::int32_t gain);
std::int32_t SFILTER_lpfRC(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
void SNDI_fir8init(Addr fir);
void calcFIRCoeffs(Addr fir, std::int32_t kind);
void SNDI_fir8(Addr fir, std::int32_t frames, Addr in, Addr out);
std::int32_t SFILTER_createHPFFIR8(Addr f);
void SFILTER_modifyHPFFIR8(Addr f, std::int32_t cutoff, std::int32_t rate);
std::int32_t SFILTER_hpfFIR8(Addr self, std::int32_t frames, Addr in, Addr out, std::int32_t channel);
void _MIX_initreverb(std::int32_t rate, Addr room);
std::int32_t findprime(std::int32_t rate, std::int32_t ms);
void _SNDMIXI_fxinit(Addr room);
void _SNDMIXI_fxadd(std::int32_t frames);
// Port diagnostics (not in the original): what _SNDMIXI_fxadd has done, for SC4_AEMSDEBUG's mix line and the tests.
struct ReverbStats {
    std::uint64_t slices = 0;   // slices the delay lines ran
    float wetPeak = 0.0f;       // largest wet-bus input seen
    float outPeak = 0.0f;       // largest reverb output added to the outputs
};
ReverbStats GetReverbStats();
void _MIXI_reverbblock(Addr line, std::int32_t frames, Addr in, Addr out);
std::int32_t SNDDRV_directcreate();
std::int32_t SNDDRV_directdestroy();
std::int32_t SNDDX_start();
std::int32_t SNDDX_stop();
void SNDDX_serve();
void SNDDRV_checklatency();
void SNDDRV_mixaudio(Addr outputs, std::int32_t frames);
void SNDPKTPLAYI_flushcallbackdata();
void SNDDRV_staticserve();
void SNDDRV_dynamicserve();
void SNDDRV_directserver();
void SNDDRV_wintimer();
void SNDDRV_createwintimer();
void SNDDRV_destroywintimer();

}  // namespace sndsys
