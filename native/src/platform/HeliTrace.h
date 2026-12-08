// Debug (SC4_HELIDEBUG): a short trace window opened when a helicopter leaves player drive, so the helicopter and the 3D
// renderer can both log the frames after it (the smear a closed U-Drive-It helicopter leaves for a few seconds).
#pragma once
#include <cstdlib>

namespace platform {
inline bool HeliTraceEnabled() {
    static const bool on = std::getenv("SC4_HELIDEBUG") != nullptr;
    return on;
}
// SC4_HELIDEBUG=2: a driven helicopter logs every tick, not every 15th (for the smoothness of its flight).
inline bool HeliTraceEveryTick() {
    static const bool on = [] { const char* v = std::getenv("SC4_HELIDEBUG"); return v && v[0] == '2'; }();
    return on;
}
inline int g_heliTraceFrames = 0;   // frames of the window left (the helicopter counts it down once per tick)
inline bool HeliTraceOpen() { return HeliTraceEnabled() && g_heliTraceFrames > 0; }
}  // namespace platform
