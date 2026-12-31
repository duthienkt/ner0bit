#pragma once
// Mẫu WiFi mặc định. Chép thành wifi_defaults.h (đã gitignore) rồi điền mật khẩu thật.
// Không có wifi_defaults.h ⇒ firmware vẫn build, chỉ là không có mạng mặc định.
// ESP32-C3 chỉ bắt 2.4 GHz. Mật khẩu nằm dạng rõ trong file .bin: đừng chia sẻ file đó.
#include "wifi_list.h"

static const WifiCred kWifiDefaults[] = {
    {"ten-wifi", "mat-khau"},
};
