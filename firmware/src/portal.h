#pragma once

#include "config_store.h"

// Chế độ cấu hình: cửa sổ nút BOOT lúc boot + captive portal "Ner0bit-Setup".
namespace portal {

// Cửa sổ 5 s lúc boot: LED nháy nhanh (100 ms). true ngay khi nút BOOT được giữ liên tục ≥ 3 s.
// Hết cửa sổ (hoặc phát hiện giữ nút) thì LED tắt.
bool bootButtonHeld();

// AP mở "Ner0bit-Setup" + DNS captive về 192.168.4.1 + form danh sách WiFi / Server URL / Token.
// Thêm/xoá WiFi lưu ngay, không restart. "Lưu & khởi động lại" ⇒ config::save rồi restart.
// cfg = những gì đang lưu; complete = đã đủ để chạy (config::load trả true): để trống token ⇒ giữ
// token cũ, và 10 phút không thao tác ⇒ restart.
// Scheduler bơm vẫn tick trong vòng lặp portal. Không bao giờ return.
[[noreturn]] void run(const NetConfig& cfg, bool complete);

}  // namespace portal
