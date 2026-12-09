// NativeAutoSave — Auto Save (not in the original): the city is saved every few minutes of play, as the Save menu item
// saves it but without the "saved" message. Set in the Play Options dialog under Expanded Tooltips (a check box and an
// interval slider, laid out by app/NativeMods.cpp from the dialog's own controls); kept in <documents>/autosave.conf, not
// in the retail preferences. Off out of the box.
#pragma once

#include <cstdint>
#include <string>

class cIGZWin;
struct cGZMessage;

namespace native {

// The Play Options dialog's Auto Save controls (ids of our own, next to the Mods window's).
constexpr std::uint32_t kAutoSaveLabelId = 0x4f43b0f0, kAutoSaveCheckBoxId = 0x4f43b0f1, kAutoSaveAmountId = 0x4f43b0f2,
                        kAutoSaveSliderId = 0x4f43b0f3;
// The interval: the slider steps in kAutoSaveStepMinutes, from one step to kAutoSaveMaxMinutes.
constexpr int kAutoSaveStepMinutes = 5, kAutoSaveMaxMinutes = 60, kAutoSaveDefaultMinutes = 10;

struct AutoSaveSettings {
    bool on = false;
    int minutes = kAutoSaveDefaultMinutes;   // clamped to the slider's range, in whole steps
};
AutoSaveSettings LoadAutoSaveSettings();
void SaveAutoSaveSettings(const AutoSaveSettings& settings);
AutoSaveSettings ParseAutoSaveSettings(const std::string& text);   // the file's text; unknown lines are ignored
std::string FormatAutoSaveSettings(const AutoSaveSettings& settings);
std::string AutoSaveCaption(int minutes);                           // "Every 10 minutes"

// The Play Options dialog: sets the controls from the file when it opens, updates the caption as the slider moves (true
// when the message was the slider's), writes the file on Accept.
void AutoSaveOptionsShown(cIGZWin* dialog);
bool AutoSaveOptionsMessage(cIGZWin* dialog, const cGZMessage& message);
void AutoSaveOptionsAccepted(cIGZWin* dialog);

// Once a frame. Play time counts while a city is open, its saves are allowed and the simulation runs (paused by the player
// or by a dialog, or a save of its own: no count); the save waits while the left mouse button is held (a drag under way).
// SC4_AUTOSAVEMS replaces the interval in milliseconds (kits).
void TickAutoSave(double nowMs, bool mouseHeld);

}  // namespace native
