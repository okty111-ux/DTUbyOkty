// SPDX-License-Identifier: GPL-2.0-or-later
#include "Net.h"
#include "Config.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_log.h>
#include <time.h>

#undef TAG
static const char* TAG = "net";

NetClass Net;

#define AP_PASS "dtubyokty"
#define AP_AFTER_MS 60000UL // own access point when the home network is gone this long

void NetClass::begin()
{
    const DtuConfig& c = Config.get();
    char id[7];
    snprintf(id, sizeof(id), "%06" PRIX32, (uint32_t)(ESP.getEfuseMac() & 0xFFFFFF));
    _apName = String("DTUbyOkty-") + id;

    WiFi.persistent(false);
    WiFi.setHostname(c.host.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // steady web server and radio timing
    if (c.ssid.length()) {
        WiFi.begin(c.ssid.c_str(), c.pass.c_str());
        _lastTry = millis();
        _lostSince = millis();
    } else {
        startAp();
    }
    configTzTime(c.tz.c_str(), c.ntp.c_str(), "time.google.com", "pool.ntp.org");
    ESP_LOGI(TAG, "Wi-Fi started, network '%s'", c.ssid.c_str());
}

void NetClass::startAp()
{
    if (_ap) return;
    WiFi.mode(Config.get().ssid.length() ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(_apName.c_str(), AP_PASS);
    _ap = true;
    ESP_LOGI(TAG, "access point %s started (192.168.4.1)", _apName.c_str());
}

void NetClass::stopAp()
{
    if (!_ap) return;
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    _ap = false;
    ESP_LOGI(TAG, "access point stopped");
}

void NetClass::loop()
{
    const DtuConfig& c = Config.get();
    const uint32_t now = millis();
    if (WiFi.status() == WL_CONNECTED) {
        _lostSince = 0;
        // keep the access point while somebody is connected to it (e.g. during the setup)
        if (_ap && WiFi.softAPgetStationNum() == 0 && c.ssid.length()) stopAp();
        if (!_mdns) {
            _mdns = MDNS.begin(c.host.c_str());
            if (_mdns) MDNS.addService("http", "tcp", 80);
        }
        return;
    }
    if (!c.ssid.length()) return;
    if (_lostSince == 0) _lostSince = now;
    if (now - _lastTry > 15000) { // try again
        _lastTry = now;
        WiFi.disconnect();
        WiFi.begin(c.ssid.c_str(), c.pass.c_str());
    }
    if (!_ap && now - _lostSince > AP_AFTER_MS) startAp();
}

bool NetClass::connected() const { return WiFi.status() == WL_CONNECTED; }

String NetClass::ip() const { return connected() ? WiFi.localIP().toString() : String(); }

int NetClass::rssi() const { return connected() ? WiFi.RSSI() : 0; }

bool NetClass::timeValid() const
{
    time_t t = time(nullptr);
    return t > 1700000000; // after 2023
}
