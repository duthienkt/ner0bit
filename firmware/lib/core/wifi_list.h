#pragma once
// Danh sách WiFi đã biết và thứ tự thử kết nối (thuần, test native).
#include <stddef.h>
#include <stdint.h>

constexpr uint8_t kMaxWifi = 8;

struct WifiCred {
    char ssid[33];
    char pass[65];  // rỗng = mạng mở
};

struct WifiList {
    uint8_t count;
    WifiCred item[kMaxWifi];
};

enum class WifiPut : uint8_t { Added, Updated, Full, Invalid };

// Vị trí của ssid trong danh sách, -1 nếu không có.
int wifiFind(const WifiList& list, const char* ssid);
// Thêm mạng, hoặc đổi mật khẩu nếu SSID đã có. Invalid: SSID rỗng/dài > 32 byte, mật khẩu dài > 64
// byte hoặc 1–7 ký tự (WPA cần ít nhất 8). Full/Invalid ⇒ danh sách không đổi.
WifiPut wifiPut(WifiList& list, const char* ssid, const char* pass);
// Xoá mạng, giữ thứ tự các mạng còn lại. false nếu không có.
bool wifiRemove(WifiList& list, const char* ssid);
// Dữ liệu đọc từ flash: chặn count quá lớn, bảo đảm chuỗi có '\0'.
void wifiSanitize(WifiList& list);

// Một vòng thử: mạng thấy khi quét trước (sóng mạnh trước), rồi tới mạng không thấy (có thể là
// mạng ẩn) theo thứ tự danh sách. Mỗi mạng một lần.
class WifiOrder {
   public:
    // Vòng mới cho count mạng, chưa thấy mạng nào. Chưa gọi ⇒ next() trả false.
    void begin(uint8_t count);
    // Hết vòng ngay ⇒ next() trả false.
    void clear() { count_ = 0; }
    // Một kết quả quét; SSID lạ thì bỏ qua, nhiều AP cùng SSID thì lấy AP mạnh nhất.
    void onScan(const WifiList& list, const char* ssid, int rssi);
    // Mạng kế tiếp nên thử; false khi đã thử hết.
    bool next(uint8_t& index);

   private:
    uint8_t count_ = 0;
    bool tried_[kMaxWifi] = {};
    int rssi_[kMaxWifi] = {};
};
