#include <unity.h>
#include "hold_button.h"

void setUp() {}
void tearDown() {}

// Giữ đủ 3 s ⇒ bắn đúng một lần, đúng lúc đủ 3 s.
void test_fires_once_after_hold() {
    HoldButton b;
    TEST_ASSERT_FALSE(b.update(0, false));
    TEST_ASSERT_FALSE(b.update(1000, true));
    TEST_ASSERT_FALSE(b.update(3999, true));
    TEST_ASSERT_TRUE(b.update(4000, true));
    TEST_ASSERT_FALSE(b.update(9000, true));  // giữ tiếp không bắn lại
}

// Nhả trước 3 s ⇒ không bắn; lần nhấn sau đếm lại từ đầu.
void test_release_early_resets() {
    HoldButton b;
    b.update(0, false);
    b.update(100, true);
    TEST_ASSERT_FALSE(b.update(3000, false));
    TEST_ASSERT_FALSE(b.update(3100, true));
    TEST_ASSERT_FALSE(b.update(6000, true));
    TEST_ASSERT_TRUE(b.update(6100, true));
}

// Phải nhả ra rồi nhấn lại mới bắn lần nữa.
void test_needs_release_between_fires() {
    HoldButton b;
    b.update(0, false);
    b.update(0, true);
    TEST_ASSERT_TRUE(b.update(3000, true));
    b.update(3100, false);
    b.update(3200, true);
    TEST_ASSERT_TRUE(b.update(6200, true));
}

// Nút đang bị giữ sẵn lúc bắt đầu theo dõi (giữ từ cửa sổ boot) ⇒ bỏ qua tới khi nhả.
void test_ignores_press_held_from_start() {
    HoldButton b;
    TEST_ASSERT_FALSE(b.update(0, true));
    TEST_ASSERT_FALSE(b.update(5000, true));
    TEST_ASSERT_FALSE(b.holding());
    b.update(5100, false);
    b.update(5200, true);
    TEST_ASSERT_TRUE(b.update(8200, true));
}

// holding(): true khi đang giữ và chưa bắn (để LED sáng liên tục báo đã nhận).
void test_holding_flag() {
    HoldButton b;
    b.update(0, false);
    TEST_ASSERT_FALSE(b.holding());
    b.update(10, true);
    TEST_ASSERT_TRUE(b.holding());
    b.update(3010, true);
    TEST_ASSERT_FALSE(b.holding());
    b.update(3100, false);
    TEST_ASSERT_FALSE(b.holding());
}

// millis() tràn (sau ~49 ngày) vẫn đếm đúng.
void test_millis_wraparound() {
    HoldButton b;
    b.update(0xFFFFF000u, false);
    b.update(0xFFFFFF00u, true);
    TEST_ASSERT_FALSE(b.update(0x00000500u, true));
    TEST_ASSERT_TRUE(b.update(0x00000AB8u, true));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_fires_once_after_hold);
    RUN_TEST(test_release_early_resets);
    RUN_TEST(test_needs_release_between_fires);
    RUN_TEST(test_ignores_press_held_from_start);
    RUN_TEST(test_holding_flag);
    RUN_TEST(test_millis_wraparound);
    return UNITY_END();
}
