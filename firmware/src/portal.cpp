#include "portal.h"

#include "boot_window.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <string.h>

#include "pins.h"
#include "shared.h"

// Cờ của core (cores/esp32/main.cpp): true khi enableLoopWDT() đã thêm loop task vào watchdog.
extern bool loopTaskWDTEnabled;

namespace portal {

namespace {

constexpr uint32_t kBlinkMs = 100;         // LED nháy nhanh trong cửa sổ
constexpr uint32_t kIdleTimeoutMs = 10UL * 60 * 1000;  // có cấu hình cũ, 10 phút không lưu
constexpr uint32_t kRestartDelayMs = 1000; // chờ gửi xong trang "đã lưu" rồi mới restart
constexpr const char* kApSsid = "Ner0bit-Setup";
constexpr uint8_t kLedOn = LOW;            // LED active-LOW
constexpr uint8_t kLedOff = HIGH;

const IPAddress kApIp(192, 168, 4, 1);
const IPAddress kApMask(255, 255, 255, 0);

NetConfig s_cfg;   // những gì đang lưu trong NVS
NetConfig s_next;  // bản nháp khi xử lý form (static: không chiếm stack loop task)
uint32_t s_lastActivity = 0;  // lần thêm/xoá/lưu gần nhất, tính hạn 10 phút
WebServer* s_server = nullptr;
DNSServer* s_dns = nullptr;
bool s_restartPending = false;
uint32_t s_restartAt = 0;

bool hasToken() { return s_cfg.token[0] != '\0'; }

// Thoát HTML cho giá trị chèn vào nội dung hoặc thuộc tính (value="...").
void appendEscaped(String& out, const String& s) {
    for (size_t i = 0; i < s.length(); ++i) {
        const char c = s[i];
        switch (c) {
            case '&': out += F("&amp;"); break;
            case '<': out += F("&lt;"); break;
            case '>': out += F("&gt;"); break;
            case '"': out += F("&quot;"); break;
            case '\'': out += F("&#39;"); break;
            default: out += c; break;
        }
    }
}

void sendPage(int code, const String& body) {
    String page;
    page.reserve(body.length() + 600);
    page += F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
              "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
              "<title>Ner0bit Setup</title><style>"
              "body{font-family:sans-serif;max-width:28em;margin:1em auto;padding:0 1em}"
              "label{display:block;margin:.8em 0 .2em}"
              "input{width:100%;box-sizing:border-box;padding:.4em;font-size:1em}"
              "button{margin-top:1.2em;padding:.6em 1.2em;font-size:1em}"
              ".net{display:flex;justify-content:space-between;align-items:center;margin:.4em 0}"
              ".net button{margin:0}.def{position:absolute;left:-9999px}h2{font-size:1.1em}"
              ".ok{color:#070}.err{color:#b00;font-weight:bold}.hint{color:#666;font-size:.9em}"
              "</style></head><body><h1>Ner0bit Setup</h1>");
    page += body;
    page += F("</body></html>");
    s_server->send(code, "text/html; charset=utf-8", page);
}

// Một form cho tất cả: danh sách WiFi (nút Xoá từng mạng), thêm WiFi, Server URL, Token. Các nút
// Xoá / Thêm gửi cùng form tới đường dẫn riêng nên URL đang gõ dở không mất. Không bao giờ điền
// lại hay hiện password/token.
void sendForm(int code, const char* error, const char* notice, const String& ssid,
              const String& url) {
    String b;
    b.reserve(3500);
    if (error) {
        b += F("<p class=\"err\">");
        appendEscaped(b, error);
        b += F("</p>");
    }
    if (notice) {
        b += F("<p class=\"ok\">");
        appendEscaped(b, notice);
        b += F("</p>");
    }
    b += F("<form method=\"post\" action=\"/save\"><h2>WiFi đã lưu (");
    b += String((unsigned)s_cfg.wifi.count);
    b += '/';
    b += String((unsigned)kMaxWifi);
    b += F(")</h2>");
    if (s_cfg.wifi.count == 0) b += F("<p class=\"hint\">Chưa có mạng nào.</p>");
    // Nút submit đầu tiên của form là nút nhận phím Enter: để nút "Lưu" ẩn ở đây, tránh Enter
    // bấm nhầm nút Xoá.
    b += F("<button type=\"submit\" class=\"def\" tabindex=\"-1\" aria-hidden=\"true\"></button>");
    for (uint8_t i = 0; i < s_cfg.wifi.count; ++i) {
        b += F("<div class=\"net\"><span>");
        appendEscaped(b, s_cfg.wifi.item[i].ssid);
        b += F("</span><button type=\"submit\" formaction=\"/wifi/del\" formnovalidate "
               "name=\"del\" value=\"");
        appendEscaped(b, s_cfg.wifi.item[i].ssid);
        b += F("\">Xoá</button></div>");
    }
    b += F("<h2>Thêm WiFi</h2><label for=\"ssid\">WiFi SSID (chỉ 2.4 GHz)</label>"
           "<input id=\"ssid\" name=\"ssid\" maxlength=\"32\" value=\"");
    appendEscaped(b, ssid);
    b += F("\"><label for=\"pass\">WiFi password</label>"
           "<input id=\"pass\" name=\"pass\" type=\"password\" maxlength=\"64\">"
           "<p class=\"hint\">Trùng tên mạng đã lưu ⇒ đổi mật khẩu (để trống = giữ mật khẩu cũ). "
           "Mạng mới để trống = mạng không mật khẩu.</p>"
           "<button type=\"submit\" formaction=\"/wifi/add\" formnovalidate>Thêm WiFi</button>"
           "<h2>Server</h2><label for=\"url\">Server URL</label>"
           "<input id=\"url\" name=\"url\" maxlength=\"199\" required "
           "placeholder=\"https://...\" value=\"");
    appendEscaped(b, url);
    b += F("\"><label for=\"token\">Token</label>"
           "<input id=\"token\" name=\"token\" maxlength=\"64\"");
    b += hasToken() ? F(" placeholder=\"để trống = giữ token cũ\"") : F(" required");
    b += F("><button type=\"submit\">Lưu &amp; khởi động lại</button></form>"
           "<p class=\"hint\">Server URL: https:// (khuyến nghị) hoặc http://. "
           "http:// chỉ để thử/demo — không mã hoá, ai cùng mạng cũng đọc được token "
           "và sửa được lịch tưới.</p>");
    sendPage(code, b);
}

void handleRoot() { sendForm(200, nullptr, nullptr, String(), String(s_cfg.url)); }

// Chép s (đã kiểm độ dài < N) vào mảng cố định, luôn kết thúc '\0'.
template <size_t N>
void copyField(char (&dst)[N], const String& s) {
    memset(dst, 0, N);
    memcpy(dst, s.c_str(), s.length());
}

// Thêm/cập nhật mạng trong form vào list. nullptr nếu được, ngược lại là câu báo lỗi.
const char* putFromForm(WifiList& list, const String& ssid, const String& pass) {
    if (ssid.length() == 0) return "Chưa điền WiFi SSID.";
    if (pass.length() == 0 && wifiFind(list, ssid.c_str()) >= 0) return nullptr;  // giữ mật khẩu cũ
    switch (wifiPut(list, ssid.c_str(), pass.c_str())) {
        case WifiPut::Full: return "Danh sách WiFi đã đầy, xoá bớt một mạng rồi thêm lại.";
        case WifiPut::Invalid:
            return "WiFi SSID tối đa 32 byte; password phải từ 8 đến 64 ký tự (hoặc để trống).";
        default: return nullptr;
    }
}

void handleWifiAdd() {
    s_lastActivity = millis();
    const String ssid = s_server->arg("ssid");
    const String url = s_server->arg("url");
    s_next = s_cfg;
    const char* error = putFromForm(s_next.wifi, ssid, s_server->arg("pass"));
    if (!error && !config::saveWifi(s_next.wifi)) error = "Lỗi ghi bộ nhớ, chưa lưu được.";
    if (error) {
        sendForm(400, error, nullptr, ssid, url);
        return;
    }
    s_cfg = s_next;
    nlog("[portal] đã lưu WiFi \"%s\"\n", ssid.c_str());
    sendForm(200, nullptr, "Đã lưu WiFi. Có thể thêm mạng khác.", String(), url);
}

void handleWifiDel() {
    s_lastActivity = millis();
    const String ssid = s_server->arg("del");
    const String url = s_server->arg("url");
    s_next = s_cfg;
    const char* error = nullptr;
    if (!wifiRemove(s_next.wifi, ssid.c_str())) {
        error = "Không có mạng này trong danh sách.";
    } else if (!config::saveWifi(s_next.wifi)) {
        error = "Lỗi ghi bộ nhớ, chưa xoá được.";
    }
    if (error) {
        sendForm(400, error, nullptr, String(), url);
        return;
    }
    s_cfg = s_next;
    nlog("[portal] đã xoá WiFi \"%s\"\n", ssid.c_str());
    sendForm(200, nullptr, "Đã xoá WiFi.", String(), url);
}

void handleSave() {
    s_lastActivity = millis();
    const String ssid = s_server->arg("ssid");
    const String pass = s_server->arg("pass");
    String url = s_server->arg("url");
    String token = s_server->arg("token");
    url.trim();
    token.trim();

    s_next = s_cfg;
    const char* error = nullptr;
    // Gõ WiFi mà bấm thẳng "Lưu" ⇒ thêm luôn mạng đó.
    if (ssid.length() > 0 || pass.length() > 0) error = putFromForm(s_next.wifi, ssid, pass);
    if (error) {
        // giữ lỗi WiFi
    } else if (s_next.wifi.count == 0) {
        error = "Chưa có WiFi nào, điền WiFi SSID.";
    } else if (!((url.startsWith("https://") && url.length() > 8) ||
                 (url.startsWith("http://") && url.length() > 7))) {
        error = "Server URL phải bắt đầu bằng https:// hoặc http://.";
    } else if (url.length() >= sizeof s_next.url) {
        error = "Server URL quá dài (tối đa 199 byte).";
    } else if (token.length() >= sizeof s_next.token) {
        error = "Token quá dài (tối đa 64 byte).";
    } else if (!hasToken() && token.length() == 0) {
        error = "Chưa điền Token.";
    } else if (token.length() == 0 && url != s_cfg.url) {
        // AP không mật khẩu: không cho đổi URL mà giữ token cũ — tránh bị trỏ sang server lạ
        // để thiết bị gửi token cũ đi.
        error = "Đổi Server URL thì phải nhập lại Token.";
    }
    if (!error) {
        copyField(s_next.url, url);
        if (token.length() > 0) copyField(s_next.token, token);  // để trống ⇒ giữ token cũ
        if (!config::save(s_next)) error = "Lỗi ghi bộ nhớ, chưa lưu được.";
    }
    if (error) {
        nlog("[portal] form lỗi: %s\n", error);
        sendForm(400, error, nullptr, ssid, url);
        return;
    }

    s_cfg = s_next;
    nlog("[portal] đã lưu cấu hình (%u WiFi), khởi động lại\n", (unsigned)s_cfg.wifi.count);
    sendPage(200, F("<p>Đã lưu. Thiết bị đang khởi động lại và nối WiFi.</p>"));
    s_restartPending = true;
    s_restartAt = millis() + kRestartDelayMs;
}

// Captive portal: mọi đường dẫn lạ (generate_204, hotspot-detect.html, ...) ⇒ chuyển về form.
void handleNotFound() {
    s_server->sendHeader("Location", "http://192.168.4.1/", true);
    s_server->send(302, "text/plain", "");
}

}  // namespace

bool bootButtonHeld() {
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    pinMode(LED_PIN, OUTPUT);
    nlog("[main] chờ nút BOOT: nhấn trong %lu s đầu, giữ %lu s ⇒ setup (LED chớp nhanh)\n",
         (unsigned long)(kBootWindowMs / 1000), (unsigned long)(kBootHoldMs / 1000));

    const uint32_t t0 = millis();
    BootWindow w(t0);
    BootDecision d = BootDecision::Waiting;
    while (d == BootDecision::Waiting) {
        const uint32_t now = millis();
        // Đang giữ nút: LED sáng liên tục để báo đã nhận; chưa nhấn: chớp nhanh.
        const bool on = w.holding() || ((now - t0) / kBlinkMs) % 2 == 0;
        digitalWrite(LED_PIN, on ? kLedOn : kLedOff);
        d = w.update(now, digitalRead(BOOT_BUTTON_PIN) == LOW);
        delay(10);
    }
    digitalWrite(LED_PIN, kLedOff);
    return d == BootDecision::Setup;
}

void run(const NetConfig& cfg, bool complete) {
    s_cfg = cfg;
    digitalWrite(LED_PIN, kLedOn);  // LED sáng liên tục = đang ở chế độ cấu hình

    WiFi.persistent(false);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAPConfig(kApIp, kApIp, kApMask)) nlogln("[portal] lỗi softAPConfig");
    if (!WiFi.softAP(kApSsid)) nlogln("[portal] lỗi softAP");

    s_dns = new DNSServer;
    s_dns->setErrorReplyCode(DNSReplyCode::NoError);
    if (!s_dns->start(53, "*", kApIp)) nlogln("[portal] lỗi DNSServer");

    s_server = new WebServer(80);
    s_server->on("/", HTTP_GET, handleRoot);
    s_server->on("/save", HTTP_POST, handleSave);
    s_server->on("/wifi/add", HTTP_POST, handleWifiAdd);
    s_server->on("/wifi/del", HTTP_POST, handleWifiDel);
    s_server->onNotFound(handleNotFound);
    s_server->begin();

    nlog("[portal] AP \"%s\" (không mật khẩu), mở http://192.168.4.1/%s\n", kApSsid,
                  complete ? " — 10 phút không lưu sẽ khởi động lại" : "");

    // Vòng lặp này thay loop() (không bao giờ return) nên tự nuôi watchdog của loop task (setup()
    // đã bật, timeout 10 s). handleClient() xong trong vài ms với client bình thường; client cố ý
    // gửi rất chậm có thể giữ nó lâu hơn ⇒ watchdog reset (bơm tắt, boot lại) — chấp nhận.
    s_lastActivity = millis();
    for (;;) {
        if (loopTaskWDTEnabled) esp_task_wdt_reset();  // như core làm trước mỗi loop()
        s_dns->processNextRequest();
        s_server->handleClient();
        schedulerTick();

        if (s_restartPending && (int32_t)(millis() - s_restartAt) >= 0) {
            stopPumpForRestart();
            ESP.restart();
        }
        if (complete && !s_restartPending && millis() - s_lastActivity >= kIdleTimeoutMs) {
            nlogln("[portal] 10 phút không lưu, khởi động lại với cấu hình đã lưu");
            stopPumpForRestart();
            delay(100);  // cho Serial in xong
            ESP.restart();
        }
        delay(2);
    }
}

}  // namespace portal
