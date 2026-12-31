#include "config_store.h"

#include <Preferences.h>
#include <stdlib.h>
#include <string.h>

#include "shared.h"
#if __has_include("wifi_defaults.h")
#include "wifi_defaults.h"  // gitignore, xem wifi_defaults.example.h
static constexpr const WifiCred* kDefaults = kWifiDefaults;
static constexpr size_t kDefaultCount = sizeof kWifiDefaults / sizeof kWifiDefaults[0];
#else
static constexpr const WifiCred* kDefaults = nullptr;
static constexpr size_t kDefaultCount = 0;
#endif

namespace config {

static constexpr const char* kNs = "ner0bit";
static constexpr const char* kSsid = "ssid";    // kiểu cũ (một WiFi), chỉ đọc để chuyển
static constexpr const char* kPass = "pass";    // kiểu cũ
static constexpr const char* kWifis = "wifis";  // blob WifiList
static constexpr const char* kSeed = "wseed";   // dấu của bộ mặc định đã nhập
static constexpr const char* kUrl = "url";
static constexpr const char* kToken = "token";
static constexpr const char* kSched = "sched";
static constexpr const char* kFetchDay = "fday";

template <size_t N>
static void getField(Preferences& p, const char* key, char (&out)[N]) {
    if (!p.isKey(key) || p.getString(key, out, N) == 0) out[0] = '\0';
    out[N - 1] = '\0';
}

// Chép ra buffer tạm để chắc chắn có '\0' dù caller điền tràn mảng.
template <size_t N>
static bool putField(Preferences& p, const char* key, const char (&in)[N]) {
    char tmp[N];
    memcpy(tmp, in, N);
    tmp[N - 1] = '\0';
    return p.putString(key, tmp) == strlen(tmp);
}

static bool putWifi(Preferences& p, const WifiList& list) {
    return p.putBytes(kWifis, &list, sizeof list) == sizeof list;
}

// Dấu vân tay (FNV-1a) của bộ mặc định, để biết đã nhập vào danh sách chưa.
static uint32_t defaultsHash() {
    uint32_t h = 2166136261u;
    const uint8_t* b = reinterpret_cast<const uint8_t*>(kDefaults);
    for (size_t i = 0; i < kDefaultCount * sizeof(WifiCred); ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

// Nhập bộ mặc định nếu chưa nhập. Ghi danh sách trước dấu: mất điện giữa chừng ⇒ nhập lại, vô hại.
static void seedDefaults(WifiList& list) {
    if (kDefaultCount == 0) return;
    const uint32_t hash = defaultsHash();
    Preferences p;
    if (!p.begin(kNs, false)) return;
    if (!p.isKey(kSeed) || p.getUInt(kSeed, 0) != hash) {
        for (size_t i = 0; i < kDefaultCount; ++i) {
            const WifiPut r = wifiPut(list, kDefaults[i].ssid, kDefaults[i].pass);
            if (r == WifiPut::Full || r == WifiPut::Invalid) {
                nlog("[cfg] bỏ qua WiFi mặc định \"%s\": %s\n", kDefaults[i].ssid,
                     r == WifiPut::Full ? "danh sách đầy" : "SSID/mật khẩu không hợp lệ");
            }
        }
        if (putWifi(p, list)) p.putUInt(kSeed, hash);
    }
    p.end();
}

// Đọc danh sách; chưa có mà còn WiFi đơn kiểu cũ ⇒ chuyển sang. Ghi khoá mới xong mới xoá khoá cũ.
static void loadWifi(WifiList& list) {
    Preferences p;
    if (!p.begin(kNs, true)) return;  // namespace chưa tồn tại (lần đầu)
    if (p.isKey(kWifis)) {
        if (p.getBytesLength(kWifis) != sizeof list ||
            p.getBytes(kWifis, &list, sizeof list) != sizeof list) {
            memset(&list, 0, sizeof list);
        }
        p.end();
        wifiSanitize(list);
        return;
    }
    WifiCred old;
    getField(p, kSsid, old.ssid);
    getField(p, kPass, old.pass);
    p.end();
    if (old.ssid[0] == '\0') return;
    list.item[0] = old;  // chép nguyên, không kiểm lại: đang chạy được thì giữ
    list.count = 1;
    if (!p.begin(kNs, false)) return;
    if (putWifi(p, list)) {
        p.remove(kSsid);
        if (p.isKey(kPass)) p.remove(kPass);
    }
    p.end();
}

bool load(NetConfig& cfg) {
    memset(&cfg, 0, sizeof cfg);
    loadWifi(cfg.wifi);
    seedDefaults(cfg.wifi);
    Preferences p;
    if (!p.begin(kNs, true)) return false;
    getField(p, kUrl, cfg.url);
    getField(p, kToken, cfg.token);
    p.end();
    return cfg.wifi.count > 0 && cfg.url[0] != '\0';
}

bool saveWifi(const WifiList& list) {
    Preferences p;
    if (!p.begin(kNs, false)) return false;
    const bool ok = putWifi(p, list);
    p.end();
    return ok;
}

bool save(const NetConfig& cfg) {
    Preferences p;
    if (!p.begin(kNs, false)) return false;
    bool ok = putWifi(p, cfg.wifi);
    ok = putField(p, kUrl, cfg.url) && ok;
    ok = putField(p, kToken, cfg.token) && ok;
    p.end();
    return ok;
}

bool loadSchedule(char* body, size_t cap, uint32_t& fetchDay) {
    if (!body || cap == 0) return false;
    body[0] = '\0';
    Preferences p;
    if (!p.begin(kNs, true)) return false;
    bool ok = p.isKey(kSched) && p.getString(kSched, body, cap) > 1;
    if (ok) {
        fetchDay = p.isKey(kFetchDay) ? p.getUInt(kFetchDay, 0) : 0;
    } else {
        body[0] = '\0';
    }
    p.end();
    return ok;
}

// true nếu chuỗi đã lưu ở key giống hệt s.
static bool sameString(Preferences& p, const char* key, const char* s) {
    if (!p.isKey(key)) return false;
    const size_t want = strlen(s) + 1;
    if (p.getStringLength(key) != want) return false;
    char* old = (char*)malloc(want);
    if (!old) return false;  // không so được ⇒ coi như khác, ghi đè
    const bool same = p.getString(key, old, want) == want && memcmp(old, s, want) == 0;
    free(old);
    return same;
}

void saveScheduleIfChanged(const char* body, uint32_t fetchDay, bool hasLine2) {
    if (!body) return;
    Preferences p;
    if (!p.begin(kNs, false)) return;
    // Ghi body trước fetchDay: mất điện giữa chừng thì body mới + ngày cũ ⇒ dòng 2 bị coi là
    // cũ (an toàn), không bao giờ body cũ + ngày mới (dòng 2 cũ bị áp cho hôm nay).
    if (!sameString(p, kSched, body)) p.putString(kSched, body);
    if (hasLine2 && (!p.isKey(kFetchDay) || p.getUInt(kFetchDay, 0) != fetchDay)) {
        p.putUInt(kFetchDay, fetchDay);
    }
    p.end();
}

void clearSchedule() {
    Preferences p;
    if (!p.begin(kNs, true)) return;  // namespace chưa có ⇒ không có gì để xoá
    const bool has = p.isKey(kSched) || p.isKey(kFetchDay);
    p.end();
    if (!has || !p.begin(kNs, false)) return;
    // Xoá body trước: mất điện giữa chừng ⇒ loadSchedule thấy không có cache.
    if (p.isKey(kSched)) p.remove(kSched);
    if (p.isKey(kFetchDay)) p.remove(kFetchDay);
    p.end();
}

}  // namespace config
