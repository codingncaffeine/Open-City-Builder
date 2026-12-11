// The application's own services on the native build. cSC4App::Init (i386 0x0000b686) makes the window location saver (GZCOM
// class 0xaa601692, else `new`) and calls its Init (slot 3) at once, and makes the feature manager just before SL::OnAppInit1 and
// calls its Init after it. The port's AppInit asks the app's service factories for the objects and calls the initialize hook at
// those two points: the hook runs the Init.
#include "app/NativeAppServices.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#include "app/NativeBoot.h"
#include "sc4/StringDetokenizer.h"
#include "gz/Cursor.h"
#include "app/NativeWinMgr.h"
#include "app/NativeGamePause.h"
#include "gz/RZServices.h"
#include "gz/cIGZFile.h"
#include "rz/LanguageManager.h"
#include "rz/cRZIniFile.h"
#include "rz/cRZString.h"
#include "sc4/App.h"
#include "sc4/AudioPreferencesWinProc.h"
#include "sc4/AutoHelpers.h"
#include "sc4/BusinessFeature.h"
#include "sc4/DialogWinProcs.h"
#include "sc4/MissingPluginDataReporter.h"
#include "sc4/GamePreferencesWinProc.h"
#include "sc4/ServiceLocator.h"
#include "sc4/ResourceAsFile.h"
#include "sc4/TimeDisplayMiniWindowWinProc.h"
#include "sc4/WinSC4App.h"
#include "sc4/ToolTipManager.h"
#include "sc4/WinCalloutBox.h"
#include "sc4audio/AudioAEMSEventSystem.h"
#include "sndsys/SndEngineHost.h"
#include "sc4/WinLocationSaver.h"
#include "gz/Buffer.h"

#if defined(__linux__)
namespace linuxapp {   // linux/GameAudioSDL.cpp
void AemsPcmSink(const std::int16_t* samples, std::size_t frames, std::uint32_t channels, std::uint32_t rate);
}  // namespace linuxapp
#endif

namespace native {
cIGZUnknown* NativeCreateNetCommandGenerator();               // app/NativeNetCommandGenerator.cpp
void NativeShutdownNetCommandGenerator(cIGZUnknown* object);
}
namespace native {
namespace {

// Where the AEMS engine's mixed PCM goes: the SDL playback device on Linux; elsewhere nothing yet (the queue still runs
// the DirectSound clock).
sndsys::QueueSink NativeAemsPcmSink() {
#if defined(__linux__)
    return &linuxapp::AemsPcmSink;
#else
    return nullptr;
#endif
}

// cSC4FeatureManager::StaticInit's resources: {type 0, group 0x8a5971c5, instance 0x2b563701 + pack index} opened as a file
// (SC4GetResourceAsFile) and enumerated as an ini file's "Features" section (cRZIniFile::EnumEntries).
class FeatureHost final : public sc4::IFeatureHost {
public:
    bool LoadFeatureEntries(unsigned index, std::vector<std::pair<std::string, std::string>>& entries) override {
        cIGZFile* file = nullptr;
        const cGZPersistResourceKey key{0, 0x8a5971c5, 0x2b563701u + index};
        if (!sc4::SC4GetResourceAsFile(key, &file, false) || !file) return false;
        {
            cRZIniFile ini(file);
            ini.EnumEntries(cRZString("Features"), [](const cRZString& name, const cRZString& value, void* context) {
                static_cast<std::vector<std::pair<std::string, std::string>>*>(context)->emplace_back(name.ToChar(), value.ToChar());
            }, &entries);
        }
        file->Release();
        return true;
    }
} g_featureHost;

// RZ::GS() vslot 0x20 for the callout boxes (the tool tips, the catalog's item callouts, the query tool's hover box): a fresh,
// uninitialised buffer (the box sizes it itself).
class CalloutServices final : public sc4::IWinCalloutBoxServices {
public:
    cIGZBuffer* CreateBuffer() override { auto* buffer = new cGZBuffer(); buffer->AddRef(); return buffer; }
} g_calloutServices;

}  // namespace

void InstallCommandSupportHosts();   // app/NativeCommandSupport.cpp

void InstallAppServices(cSC4App& app) {
    InstallCommandSupportHosts();   // the scripted command layer's hosts (app/NativeCommandSupport.cpp)
    InstallGamePauseServices();
    // cSC4App::FullGamePause (i386 0x00005d20): SC4GamePause(pause, true, true, true, true); the options dialog (i386 0x002bec4a)
    // runs under cSC4AutoGamePause(false, false, true, true).
    app.StartupHooks().gamePause = [](bool pause) { sc4::SC4GamePause(pause, true, true, true, true); };
    sc4::GetGamePreferencesServices().gamePause = [](bool begin) { sc4::SC4GamePause(begin, false, false, true, true); };
    sc4::SetFeatureHost(&g_featureHost);
    sc4::SetCalloutBoxServices(&g_calloutServices);
    app.SetServiceFactory("cSC4ToolTipManager", []() -> cIGZUnknown* { return new cSC4ToolTipManager(); });
    app.SetServiceFactory("cSC4MissingPluginDataReporter", []() -> cIGZUnknown* { return new sc4::cSC4MissingPluginDataReporter(); });
    // SL::spWinLocationSaver, where the dialogs and the game options put themselves back and remember their place.
    auto saver = [] { return static_cast<cSLWinLocationSaver*>(SL::spWinLocationSaver); };
    sc4::GetDialogServices().locationSaver = saver;
    // cRZAutoCursor(0xf) around attaching a dialog's procedure: the window manager's cursor manager shows the wait cursor
    // (PushAutoCursor) and puts the previous one back (PopAutoCursor).
    sc4::GetDialogServices().busyCursor = [](bool begin) {
        WinMgr* manager = ActiveWinMgr();
        cIGZCursorManager* cursors = manager ? manager->GetCursorManager() : nullptr;
        if (!cursors) return;
        if (begin) cursors->PushAutoCursor(0xf);
        else cursors->PopAutoCursor();
    };
    // TranslateTokensInCaption: the string detokenizer service (#City#, #Mayor# ... in a dialog caption).
    sc4::GetDialogServices().detokenize = [](const cIGZString& in, cIGZString& out) {
        if (sc4::cSCStringDetokenizer* detokenizer = NativeDetokenizer()) detokenizer->Detokenize(in, out);
        else out.Copy(in);
    };
    sc4::GetGamePreferencesServices().locationSaver = saver;
    // The wall clock window (the ShowTime cheat): under the app window, its place kept by the location saver, the time
    // formatted by the language utility (MakeTimeString(hour, minute, -1): no seconds).
    sc4::TimeDisplayServices& clock = sc4::GetTimeDisplayServices();
    clock.appWindow = []() -> cIGZWin* {   // SL::spWinSC4AppWin: the app window under the window manager's root
        cIGZWinMgr* windows = RZ::WM();
        cIGZWin* root = windows ? windows->GetMainWindow() : nullptr;
        return root ? root->GetChildWindowFromID(sc4::kWinSC4AppId) : nullptr;
    };
    clock.locationSaver = saver;
    clock.now = [] { return std::time(nullptr); };   // the original calls time() itself
    // The audio options read SL::spPreferences, as the original does; the dialog's host may hand in its own source.
    sc4::GetAudioPreferencesServices().preferences = []() -> std::uint8_t* { return SL::spPreferences; };
    clock.preferences = []() -> std::uint8_t* { return native::BootApplication() ? native::BootApplication()->GetPreferences() : nullptr; };
    clock.formatTime = [](std::uint32_t hour, std::uint32_t minute) {
        cRZString text;
        cIGZLanguageManager* languages = RZ::LM();
        cIGZLanguageUtility* utility = languages ? languages->GetLanguageUtility(0) : nullptr;
        if (utility) utility->MakeTimeString(static_cast<int>(hour), static_cast<int>(minute), -1, text);
        return std::string(text.ToChar(), text.Strlen());
    };
    app.SetServiceFactory("cSLWinLocationSaver", []() -> cIGZUnknown* { return new cSLWinLocationSaver(); });
    // cSC4App::AddSystemServices (i386 0x0000ae9f): new cSC4AudioAEMSEventSystem, added to the framework as a service (its Init
    // runs with the post-app services and needs the AEMS engine, SC4Audio::SetAemsEngineHost).
    app.SetServiceFactory("cSC4AudioAEMSEventSystem", []() -> cIGZUnknown* {
        // The engine underneath is the ported SNDSYS/AEMS library; its DirectSound plays through the audio queue, which
        // hands the mixed PCM to the platform's output.
        sndsys::InstallAudioQueue(NativeAemsPcmSink());
        SC4Audio::SetAemsEngineHost(sndsys::AemsEngine());
        return static_cast<cIGZSndEventHandler*>(new cSC4AudioAEMSEventSystem());   // the +0 base (the original AddRefs that view)
    });
    app.SetServiceFactory("cSC4FeatureManager", []() -> cIGZUnknown* { return static_cast<sc4::cISC4FeatureManager*>(new sc4::cSC4FeatureManager()); });
    app.StartupHooks().initializeManager = [](const char* name, cIGZUnknown* object) {
        std::printf("  init %s\n", name);
        if (!object) return;
        if (std::strcmp(name, "cSLWinLocationSaver") == 0) static_cast<cSLWinLocationSaver*>(object)->Init();
        // vslot 0x10 (RZ::WCM()'s system font 0xa2cae9df, 3, 1): the arguments are not read
        else if (std::strcmp(name, "cSC4ToolTipManager") == 0) static_cast<cSC4ToolTipManager*>(object)->Init(nullptr, 3, 1);
        else if (std::strcmp(name, "cSC4MissingPluginDataReporter") == 0) static_cast<sc4::cSC4MissingPluginDataReporter*>(object)->Init();
        else if (std::strcmp(name, "cSC4FeatureManager") == 0) {
            auto* features = static_cast<sc4::cSC4FeatureManager*>(static_cast<sc4::cISC4FeatureManager*>(object));
            features->Init();
            if (std::getenv("SC4_DEBUG")) {
                unsigned packs = 0;
                for (int pack = 1; pack <= 32; ++pack)
                    if (features->IsExpansionPackInstalled(pack)) packs |= 1u << (pack - 1);
                std::printf("features: packs %#x, current %d\n", packs, features->GetCurrentExpansionPack());
            }
        }
    };
    // cSC4App::Shutdown (i386 0x0000b1e6): slot 4 (Shutdown) of each, then the app releases it.
    // -NetCommandGenerator:on|enabled (cSC4App::PostFrameWorkInit, Windows 0x0045338d)
    app.StartupHooks().createNetCommandGenerator = [] { return NativeCreateNetCommandGenerator(); };
    app.StartupHooks().shutdownManager = [](const char* name, cIGZUnknown* object) {
        if (!object) return;
        if (std::strcmp(name, "cSLWinLocationSaver") == 0) static_cast<cSLWinLocationSaver*>(object)->Shutdown();
        else if (std::strcmp(name, "cRZNetCommandGenerator") == 0) NativeShutdownNetCommandGenerator(object);
        else if (std::strcmp(name, "cSC4MissingPluginDataReporter") == 0) static_cast<sc4::cSC4MissingPluginDataReporter*>(object)->Shutdown();
        else if (std::strcmp(name, "cSC4FeatureManager") == 0)
            static_cast<sc4::cSC4FeatureManager*>(static_cast<sc4::cISC4FeatureManager*>(object))->Shutdown();
    };
}

}  // namespace native
