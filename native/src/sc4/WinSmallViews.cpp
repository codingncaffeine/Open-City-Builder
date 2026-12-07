#include "sc4/WinSmallViews.h"

#include "gz/RZServices.h"

namespace sc4 {

// ------------------------------------------------------------------------------------------------ game delay

cSC4WinGameDelay::cSC4WinGameDelay(std::uint32_t delay, DelayType type, cIGZWinMgr* mgr)
    : cGZWin(mgr), type_(type), delay_(delay), counter_(static_cast<std::int32_t>(delay)) {}

bool cSC4WinGameDelay::Init() {
    cGZWin::Init();
    timer_.Start();
    // Quirk kept: Init already consumes one paint of the counter, and the delay ends here when it was 1.
    if (--counter_ == 0) mgr_->EndDialog(kWinGameDelayEndCode, this, 0);
    return true;
}

bool cSC4WinGameDelay::GZPaint() {
    if (type_ == kDelayMilliseconds) {
        if (timer_.GetElapsedTimeU32() < delay_) return true;
    } else if (--counter_ != 0) {
        return true;
    }
    mgr_->EndDialog(kWinGameDelayEndCode, this, 0);
    return true;
}

void SC4GameDelay(int delay, bool timed) {
    cIGZWinMgr* manager = RZ::WM();
    auto* window = new cSC4WinGameDelay(static_cast<std::uint32_t>(delay), timed ? cSC4WinGameDelay::kDelayMilliseconds
                                                                                  : cSC4WinGameDelay::kDelayPaints, manager);
    window->AddRef();
    if (manager) manager->RunPopup(window);   // DoModalWin, vslot 0xa4
    window->Shutdown();
    window->Release();
}

// ------------------------------------------------------------------------------------------ gen transparent

bool cSC4WinGenTransparent::IsPointInWindowWindowCoordinates(int x, int y) const {
    if ((x | y) < 0 || x >= area_.right - area_.left || y >= area_.bottom - area_.top) return false;
    int cx = x, cy = y;
    WindowToScreenCoordinates(cx, cy);   // vslot 0x1e0
    ChildList* list = LockChildListRead();
    bool hit = false;
    for (cIGZWin* child : list->items) {
        if (child->IsVisible() && !child->GetFlag(kWinIgnoreCursor) && child->IsPointInWindowScreenCoordinates(cx, cy)) {
            hit = true;
            break;
        }
    }
    UnlockChildListRead(list);
    return hit;
}

}  // namespace sc4
