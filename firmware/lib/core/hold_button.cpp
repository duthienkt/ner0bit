#include "hold_button.h"

bool HoldButton::update(uint32_t nowMs, bool pressed) {
    if (!pressed) {
        armed_ = true;
        holding_ = false;
        fired_ = false;
        return false;
    }
    if (!armed_ || fired_) return false;
    if (!holding_) {
        holding_ = true;
        pressedSince_ = nowMs;
    }
    if (nowMs - pressedSince_ < kToggleHoldMs) return false;
    holding_ = false;
    fired_ = true;
    return true;
}
