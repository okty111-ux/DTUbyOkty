// SPDX-License-Identifier: GPL-2.0-or-later
#include "PvOutput.h"
#include "Config.h"
#include "Dtu.h"
#include "Net.h"
#include <esp_http_client.h>
#include <esp_log.h>

extern "C" esp_err_t esp_crt_bundle_attach(void* conf);

#undef TAG
static const char* TAG = "pvoutput";

PvOutputClass PvOutput;

#define PVO_URL "https://pvoutput.org/service/r2/addstatus.jsp"

void PvOutputClass::loop()
{
    const DtuConfig& c = Config.get();
    if (!c.pvoEnabled || c.pvoKey.isEmpty() || c.pvoSid == 0) {
        std::lock_guard<std::mutex> l(_mutex);
        _msg = c.pvoEnabled ? "brak klucza API lub numeru instalacji" : "wyłączone";
        return;
    }
    if (_busy || !Net.connected() || !Net.timeValid()) return;
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    const int minute = t.tm_hour * 60 + t.tm_min;
    const int slot = minute / c.pvoInterval;
    if (slot == _lastSlot) return;
    if (t.tm_min % c.pvoInterval != 0) return; // send on round times (PVOutput rounds them anyway)
    _lastSlot = slot;
    // nothing to say at night: the inverter is off and today's energy does not change
    if (!Dtu.valid() || (!Dtu.isDay() && !Dtu.producing())) return;

    char b[200];
    int n = snprintf(b, sizeof(b), "d=%04d%02d%02d&t=%02d:%02d&v1=%ld&v2=%ld", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
        t.tm_hour, t.tm_min, lroundf(Dtu.yieldDayWh()), lroundf(Dtu.producing() ? Dtu.powerW() : 0));
    const float temp = Dtu.temperature();
    if (!std::isnan(temp)) n += snprintf(b + n, sizeof(b) - n, "&v5=%.1f", temp);
    const float u = Dtu.acVoltage();
    if (!std::isnan(u) && u > 1) n += snprintf(b + n, sizeof(b) - n, "&v6=%.1f", u);
    {
        std::lock_guard<std::mutex> l(_mutex);
        _body = b;
    }
    _busy = true;
    if (xTaskCreatePinnedToCore(taskEntry, "pvo", 6144, this, 1, nullptr, 0) != pdPASS) {
        _busy = false;
        std::lock_guard<std::mutex> l(_mutex);
        _msg = "brak pamięci na zadanie";
        _ok = false;
    }
}

void PvOutputClass::taskEntry(void* arg)
{
    static_cast<PvOutputClass*>(arg)->send();
    static_cast<PvOutputClass*>(arg)->_busy = false;
    vTaskDelete(nullptr);
}

void PvOutputClass::send()
{
    String body, key;
    uint32_t sid;
    {
        std::lock_guard<std::mutex> l(_mutex);
        body = _body;
    }
    key = Config.get().pvoKey;
    sid = Config.get().pvoSid;
    char sidTxt[12];
    snprintf(sidTxt, sizeof(sidTxt), "%lu", (unsigned long)sid);

    esp_http_client_config_t cfg = {};
    cfg.url = PVO_URL;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = 15000;
    cfg.method = HTTP_METHOD_POST;
    cfg.user_agent = "DTUbyOkty";
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    int status = -1;
    String answer;
    if (c) {
        esp_http_client_set_header(c, "X-Pvoutput-Apikey", key.c_str());
        esp_http_client_set_header(c, "X-Pvoutput-SystemId", sidTxt);
        esp_http_client_set_header(c, "Content-Type", "application/x-www-form-urlencoded");
        if (esp_http_client_open(c, body.length()) == ESP_OK) {
            esp_http_client_write(c, body.c_str(), body.length());
            esp_http_client_fetch_headers(c);
            status = esp_http_client_get_status_code(c);
            char buf[160];
            const int n = esp_http_client_read(c, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = 0;
                answer = buf;
                answer.trim();
            }
        }
        esp_http_client_close(c);
        esp_http_client_cleanup(c);
    }
    std::lock_guard<std::mutex> l(_mutex);
    time(&_lastTry);
    _ok = status == 200;
    if (_ok) {
        _sent++;
        _lastOk = _lastTry;
        _msg = "wysłano";
    } else {
        _failed++;
        if (status < 0) _msg = "brak połączenia z pvoutput.org";
        else if (status == 401) _msg = "zły klucz API lub numer instalacji (" + answer + ")";
        else _msg = "błąd " + String(status) + (answer.length() ? ": " + answer : String());
    }
    ESP_LOGI(TAG, "status %d %s", status, answer.c_str());
}

void PvOutputClass::toJson(JsonObject o)
{
    std::lock_guard<std::mutex> l(_mutex);
    o["enabled"] = Config.get().pvoEnabled;
    o["ok"] = _ok;
    o["message"] = _msg;
    o["last_try"] = (uint32_t)_lastTry;
    o["last_ok"] = (uint32_t)_lastOk;
    o["sent"] = _sent;
    o["failed"] = _failed;
    o["last"] = _body;
}
