#pragma once
// Nhận "giữ nút liên tục kToggleHoldMs" lúc đang chạy (thuần, test native).
// Chỉ bắt đầu đếm sau khi đã thấy nút nhả ít nhất một lần (nút còn bị giữ từ cửa sổ boot thì bỏ
// qua). Mỗi lần giữ chỉ bắn một lần; phải nhả rồi nhấn lại mới bắn tiếp.
#include <stdint.h>

constexpr uint32_t kToggleHoldMs = 3000;

class HoldButton {
   public:
    // true đúng một lần mỗi lần giữ đủ kToggleHoldMs.
    bool update(uint32_t nowMs, bool pressed);
    // Đang giữ, chưa đủ thời gian (LED sáng liên tục báo đã nhận).
    bool holding() const { return holding_; }

   private:
    bool armed_ = false;  // đã thấy nút nhả
    bool holding_ = false;
    bool fired_ = false;  // lần giữ hiện tại đã bắn
    uint32_t pressedSince_ = 0;
};
