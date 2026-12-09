#include "app/NativeAutoSave.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "app/NativeBoot.h"
#include "app/NativeCity.h"
#include "gz/WinBtn.h"
#include "gz/WinSlider.h"
#include "gz/WinText.h"
#include "rz/cRZString.h"
#include "sc4/App.h"
#include "sc4/ISC4City.h"
#include "sc4/Simulator.h"

namespace native {

namespace {

std::string SettingsPath() { return DocumentsDirectory() + "/autosave.conf"; }

int ClampMinutes(int minutes) {
    const int steps = (minutes + kAutoSaveStepMinutes / 2) / kAutoSaveStepMinutes;
    return std::clamp(steps, 1, kAutoSaveMaxMinutes / kAutoSaveStepMinutes) * kAutoSaveStepMinutes;
}

bool gCached = false;   // the tick's copy of the file; Accept refreshes it
AutoSaveSettings gSettings;

const AutoSaveSettings& Settings() {
    if (!gCached) {
        gSettings = LoadAutoSaveSettings();
        gCached = true;
    }
    return gSettings;
}

template <typename T>
T* Child(cIGZWin* dialog, std::uint32_t id, std::uint32_t iid) {
    T* child = nullptr;
    if (!dialog || !dialog->GetChildAsRecursive(id, iid, reinterpret_cast<void**>(&child)) || !child) return nullptr;
    child->Release();   // borrowed: the dialog keeps it
    return child;
}

// The caption beside the slider, as the slider stands (one slider step = kAutoSaveStepMinutes).
void ShowInterval(cIGZWin* dialog) {
    gz::cIGZWinSlider* slider = Child<gz::cIGZWinSlider>(dialog, kAutoSaveSliderId, gz::kGZIID_cIGZWinSlider);
    gz::cIGZWinText* text = Child<gz::cIGZWinText>(dialog, kAutoSaveAmountId, gz::kGZIID_cIGZWinText);
    if (slider && text) text->SetCaption(cRZString(AutoSaveCaption(slider->GetValue() * kAutoSaveStepMinutes).c_str()));
}

}  // namespace

AutoSaveSettings ParseAutoSaveSettings(const std::string& text) {
    AutoSaveSettings settings;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("on=", 0) == 0) settings.on = line.substr(3) == "1";
        else if (line.rfind("minutes=", 0) == 0) settings.minutes = ClampMinutes(std::atoi(line.c_str() + 8));
    }
    return settings;
}

std::string FormatAutoSaveSettings(const AutoSaveSettings& settings) {
    return "# Play Options: Auto Save, and the minutes of play between saves\non=" + std::string(settings.on ? "1" : "0") +
           "\nminutes=" + std::to_string(ClampMinutes(settings.minutes)) + "\n";
}

AutoSaveSettings LoadAutoSaveSettings() {
    std::ifstream in(SettingsPath());
    std::stringstream text;
    text << in.rdbuf();
    return ParseAutoSaveSettings(text.str());
}

void SaveAutoSaveSettings(const AutoSaveSettings& settings) {
    std::error_code error;
    std::filesystem::create_directories(DocumentsDirectory(), error);
    std::ofstream(SettingsPath(), std::ios::trunc) << FormatAutoSaveSettings(settings);
    gSettings = settings;
    gSettings.minutes = ClampMinutes(settings.minutes);
    gCached = true;
}

// Two spaces per word break, as the Mods window's captions (the interface fonts draw a single space a pixel narrow).
std::string AutoSaveCaption(int minutes) { return "Every  " + std::to_string(ClampMinutes(minutes)) + "  minutes"; }

void AutoSaveOptionsShown(cIGZWin* dialog) {
    const AutoSaveSettings& settings = Settings();
    if (gz::cIGZWinBtn* box = Child<gz::cIGZWinBtn>(dialog, kAutoSaveCheckBoxId, gz::kGZIID_cIGZWinBtn)) {
        if (settings.on) box->ToggleOn(); else box->ToggleOff();
    }
    if (gz::cIGZWinSlider* slider = Child<gz::cIGZWinSlider>(dialog, kAutoSaveSliderId, gz::kGZIID_cIGZWinSlider)) {
        slider->SetValue(ClampMinutes(settings.minutes) / kAutoSaveStepMinutes);
        slider->AsIGZWin()->SetNotificationTarget(dialog);
    }
    ShowInterval(dialog);
}

bool AutoSaveOptionsMessage(cIGZWin* dialog, const cGZMessage& message) {
    if (message.type != kGZMsgCommand || message.param1 != gz::kGZSliderValueChanged ||
        static_cast<std::uint32_t>(message.param2) != kAutoSaveSliderId)
        return false;
    ShowInterval(dialog);
    return true;
}

void AutoSaveOptionsAccepted(cIGZWin* dialog) {
    gz::cIGZWinBtn* box = Child<gz::cIGZWinBtn>(dialog, kAutoSaveCheckBoxId, gz::kGZIID_cIGZWinBtn);
    gz::cIGZWinSlider* slider = Child<gz::cIGZWinSlider>(dialog, kAutoSaveSliderId, gz::kGZIID_cIGZWinSlider);
    if (!box || !slider) return;   // the dialog was laid out without our rows
    SaveAutoSaveSettings({box->IsOn(), slider->GetValue() * kAutoSaveStepMinutes});
}

void TickAutoSave(double nowMs, bool mouseHeld) {
    static double last = 0, played = 0;
    static const cISC4City* city = nullptr;
    const double step = last > 0 ? std::clamp(nowMs - last, 0.0, 1000.0) : 0;   // a long stall (a load, a save) is not play
    last = nowMs;
    cSC4App* app = BootApplication();
    cISC4City* current = app ? app->GetCity() : nullptr;
    if (current != city) {   // a new city (or none) starts its own count
        city = current;
        played = 0;
    }
    if (!Settings().on || !current || current->IsSaveDisabled()) {
        played = 0;
        return;
    }
    const sc4::cSC4Simulator* simulator = CitySimulatorObject();
    if (!simulator || simulator->IsAnyPaused()) return;   // the player's pause, a dialog's, or the loader's hidden one
    played += step;
    static const char* testInterval = std::getenv("SC4_AUTOSAVEMS");
    const double interval = testInterval ? std::atof(testInterval) : Settings().minutes * 60000.0;
    if (played < interval || mouseHeld) return;
    played = 0;
    const bool saved = app->RequestSaveCity(false, false);
    if (std::getenv("SC4_DEBUG")) std::fprintf(stderr, "autosave: %s\n", saved ? "saved" : "not saved");
}

}  // namespace native
