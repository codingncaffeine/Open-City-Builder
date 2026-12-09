// cSC4GamePreferencesWinProc — the in-game "Game Options" dialog (11 functions, 0x1003a2c42..0x1003a39f2). Script
// instance 0x0a7df315, window id 0x2a57db82. Five check boxes (0x4a7f19f2..f6) mirror bytes of the preference blob
// (0xf08, 0xf09, 0x4ec, 0xf0b, 0xf0a). Two tab buttons (0xea57db7e / 0xea5e99d9) show one of the two child pages
// (0x2a57db84 / 0x2a57dc83); 0xea57db7f asks the app to run its message 0xac3b3fa6 and closes; 0xea57da59 (OK) stores the
// check boxes, posts 0x231bbf91, saves the preferences and closes; 0x6a57da48 (Cancel) closes; 0x0a57da65 runs the
// credits dialog. The button 0xea5e99d9 is disabled while a city is loaded (it reports to the dialog otherwise).
// Quirk kept: ShowDialog answers false after building the dialog and true when it was already showing.
#pragma once
#include "platform/Hook.h"
#include <cstdint>
#include <functional>

#include "gz/WinGen.h"
#include "gz/WinProc.h"
#include "sc4/WinLocationSaver.h"

namespace sc4 {

struct GamePreferencesServices {
    platform::Hook<"GamePreferencesServices::windowManager", cIGZWinMgr*()> windowManager;
    platform::Hook<"GamePreferencesServices::preferences", std::uint8_t*()> preferences;                 // SL::spPreferences (the 0x1734-byte blob)
    platform::Hook<"GamePreferencesServices::cityLoaded", bool()> cityLoaded;                           // SL::spCity != 0
    platform::Hook<"GamePreferencesServices::appPresent", bool()> appPresent;                           // SL::spSC4 != 0
    platform::Hook<"GamePreferencesServices::postMessage", void(std::uint32_t type)> postMessage;        // SL::spMS2->MessagePost
    platform::Hook<"GamePreferencesServices::savePreferences", void()> savePreferences;                      // SL::spSC4 vslot 0x88
    platform::Hook<"GamePreferencesServices::sendAppMessage", void(std::uint32_t type)> sendAppMessage;     // SC4SendMessage2(type, 0, 0, 0, 0, null)
    platform::Hook<"GamePreferencesServices::locationSaver", cSLWinLocationSaver*()> locationSaver;
    platform::Hook<"GamePreferencesServices::showCredits", void()> showCredits;                          // builds, shows and runs cSC4CreditsWinProc
    platform::Hook<"GamePreferencesServices::showMods", void()> showMods;                             // native: the Mods window (app/NativeMods.cpp)
    platform::Hook<"GamePreferencesServices::gamePause", void(bool begin)> gamePause;                  // cSC4AutoGamePause(false, false, true, true)
    // native: Auto Save's rows (app/NativeAutoSave.h): set when the dialog opens, the slider's messages, stored on OK
    platform::Hook<"GamePreferencesServices::nativeShown", void(cIGZWin* dialog)> nativeShown;
    platform::Hook<"GamePreferencesServices::nativeMessage", bool(cIGZWin* dialog, const cGZMessage& message)> nativeMessage;
    platform::Hook<"GamePreferencesServices::nativeAccepted", void(cIGZWin* dialog)> nativeAccepted;
};
GamePreferencesServices& GetGamePreferencesServices();

class cSC4GamePreferencesWinProc final : public gz::cIGZWinProc {
public:
    enum eGameWindowType { kGameOptions = 0 };
    cSC4GamePreferencesWinProc() = default;
    bool QueryInterface(std::uint32_t iid, void** out) override;
    std::uint32_t AddRef() override { return ++refCount_; }
    std::uint32_t Release() override;
    bool DoWinProcMessage(cIGZWin* window, cGZMessage& message) override;
    virtual bool ShowDialog(eGameWindowType type);               // [5] @ 0x1003a2e8c
    virtual bool Shutdown();                                     // [6] @ 0x1003a3436

    bool DoModalWin();                                           // @ 0x1003a2c64
    void EndDialog();                                            // @ 0x1003a2dbe
    bool HandleControlMessage(std::uint32_t id);                 // @ 0x1003a357e
    static bool Displayed();

private:
    std::uint32_t refCount_ = 0;                                 // +0x18
    gz::cIGZWinGen* dialog_ = nullptr;                           // +8
    std::uint8_t* preferences_ = nullptr;                        // +0x10
};

}  // namespace sc4
