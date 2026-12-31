#include "wifi_list.h"

#include <string.h>

static constexpr int kUnseen = -1000;  // thấp hơn mọi RSSI thật

int wifiFind(const WifiList& list, const char* ssid) {
    for (uint8_t i = 0; i < list.count; ++i) {
        if (strcmp(list.item[i].ssid, ssid) == 0) return i;
    }
    return -1;
}

WifiPut wifiPut(WifiList& list, const char* ssid, const char* pass) {
    const size_t sl = strlen(ssid);
    const size_t pl = strlen(pass);
    if (sl == 0 || sl >= sizeof(WifiCred::ssid)) return WifiPut::Invalid;
    if (pl >= sizeof(WifiCred::pass) || (pl > 0 && pl < 8)) return WifiPut::Invalid;

    const int found = wifiFind(list, ssid);
    if (found < 0 && list.count >= kMaxWifi) return WifiPut::Full;
    WifiCred c;
    memset(&c, 0, sizeof c);
    memcpy(c.ssid, ssid, sl);
    memcpy(c.pass, pass, pl);
    list.item[found >= 0 ? found : list.count++] = c;
    return found >= 0 ? WifiPut::Updated : WifiPut::Added;
}

bool wifiRemove(WifiList& list, const char* ssid) {
    const int found = wifiFind(list, ssid);
    if (found < 0) return false;
    for (uint8_t i = (uint8_t)found; i + 1 < list.count; ++i) list.item[i] = list.item[i + 1];
    --list.count;
    memset(&list.item[list.count], 0, sizeof(WifiCred));  // không để sót mật khẩu
    return true;
}

void wifiSanitize(WifiList& list) {
    if (list.count > kMaxWifi) list.count = kMaxWifi;
    for (WifiCred& c : list.item) {
        c.ssid[sizeof c.ssid - 1] = '\0';
        c.pass[sizeof c.pass - 1] = '\0';
    }
}

void WifiOrder::begin(uint8_t count) {
    count_ = count > kMaxWifi ? kMaxWifi : count;
    for (uint8_t i = 0; i < kMaxWifi; ++i) {
        tried_[i] = false;
        rssi_[i] = kUnseen;
    }
}

void WifiOrder::onScan(const WifiList& list, const char* ssid, int rssi) {
    const int i = wifiFind(list, ssid);
    if (i >= 0 && i < count_ && rssi > rssi_[i]) rssi_[i] = rssi;
}

bool WifiOrder::next(uint8_t& index) {
    int best = -1;
    for (uint8_t i = 0; i < count_; ++i) {
        if (!tried_[i] && (best < 0 || rssi_[i] > rssi_[best])) best = i;
    }
    if (best < 0) return false;
    tried_[best] = true;
    index = (uint8_t)best;
    return true;
}
