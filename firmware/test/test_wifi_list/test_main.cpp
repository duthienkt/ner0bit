#include <string.h>
#include <unity.h>
#include "wifi_list.h"

static WifiList l;
void setUp() { memset(&l, 0, sizeof l); }
void tearDown() {}

static void eq(WifiPut want, WifiPut got) { TEST_ASSERT_EQUAL((int)want, (int)got); }

void test_put_add_and_update() {
    eq(WifiPut::Added, wifiPut(l, "home", "password1"));
    eq(WifiPut::Added, wifiPut(l, "open", ""));
    eq(WifiPut::Updated, wifiPut(l, "home", "password2"));
    TEST_ASSERT_EQUAL(2, l.count);
    TEST_ASSERT_EQUAL_STRING("password2", l.item[0].pass);
}

void test_put_limits() {
    char s[70];
    memset(s, 'a', sizeof s);
    s[33] = '\0';
    eq(WifiPut::Invalid, wifiPut(l, s, ""));
    s[32] = '\0';
    eq(WifiPut::Added, wifiPut(l, s, ""));
    eq(WifiPut::Invalid, wifiPut(l, "", "password1"));
    eq(WifiPut::Invalid, wifiPut(l, "x", "1234567"));
    memset(s, 'b', sizeof s);
    s[65] = '\0';
    eq(WifiPut::Invalid, wifiPut(l, "x", s));
    s[64] = '\0';
    eq(WifiPut::Added, wifiPut(l, "x", s));
    TEST_ASSERT_EQUAL_STRING(s, l.item[1].pass);
    TEST_ASSERT_EQUAL(2, l.count);
}

// Đầy: không thêm được mạng mới nhưng vẫn đổi được mật khẩu mạng cũ.
void test_put_full() {
    char s[2] = "a";
    for (uint8_t i = 0; i < kMaxWifi; ++i, ++s[0]) eq(WifiPut::Added, wifiPut(l, s, ""));
    eq(WifiPut::Full, wifiPut(l, "new", ""));
    eq(WifiPut::Updated, wifiPut(l, "a", "password1"));
    TEST_ASSERT_EQUAL(kMaxWifi, l.count);
}

void test_remove() {
    wifiPut(l, "a", "password1");
    wifiPut(l, "b", "password2");
    wifiPut(l, "c", "password3");
    TEST_ASSERT_FALSE(wifiRemove(l, "z"));
    TEST_ASSERT_TRUE(wifiRemove(l, "a"));
    TEST_ASSERT_EQUAL(2, l.count);
    TEST_ASSERT_EQUAL_STRING("b", l.item[0].ssid);
    TEST_ASSERT_EQUAL_STRING("password3", l.item[1].pass);
    TEST_ASSERT_EQUAL_STRING("", l.item[2].pass);
}

void test_sanitize() {
    memset(&l, 0xFF, sizeof l);
    wifiSanitize(l);
    TEST_ASSERT_EQUAL(kMaxWifi, l.count);
    TEST_ASSERT_EQUAL(32, strlen(l.item[7].ssid));
    TEST_ASSERT_EQUAL(64, strlen(l.item[7].pass));
}

// Thấy được: mạnh trước (lấy AP mạnh nhất cùng SSID); không thấy: thử sau cùng.
void test_order() {
    wifiPut(l, "hidden", "");
    wifiPut(l, "weak", "");
    wifiPut(l, "strong", "");
    WifiOrder o;
    uint8_t i = 99;
    TEST_ASSERT_FALSE(o.next(i));
    o.begin(l.count);
    o.onScan(l, "weak", -80);
    o.onScan(l, "stranger", -20);
    o.onScan(l, "strong", -50);
    o.onScan(l, "strong", -90);
    TEST_ASSERT_TRUE(o.next(i));
    TEST_ASSERT_EQUAL(2, i);
    TEST_ASSERT_TRUE(o.next(i));
    TEST_ASSERT_EQUAL(1, i);
    TEST_ASSERT_TRUE(o.next(i));
    TEST_ASSERT_EQUAL(0, i);
    TEST_ASSERT_FALSE(o.next(i));
    o.begin(l.count);  // vòng mới, quét không thấy gì ⇒ theo thứ tự danh sách
    TEST_ASSERT_TRUE(o.next(i));
    TEST_ASSERT_EQUAL(0, i);
    o.clear();
    TEST_ASSERT_FALSE(o.next(i));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_put_add_and_update);
    RUN_TEST(test_put_limits);
    RUN_TEST(test_put_full);
    RUN_TEST(test_remove);
    RUN_TEST(test_sanitize);
    RUN_TEST(test_order);
    return UNITY_END();
}
