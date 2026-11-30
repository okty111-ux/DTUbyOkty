// SPDX-License-Identifier: GPL-2.0-or-later
// Web page and JSON API. Reading is open; every change needs the admin password
// (HTTP Basic, user "admin").
#include "WebUi.h"
#include "Config.h"
#include "Dtu.h"
#include "History.h"
#include "Net.h"
#include "PvOutput.h"
#include "Updater.h"
#include "Util.h"
#include "WebPage.h"
#include <AsyncJson.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_log.h>

#undef TAG
static const char* TAG = "web";

WebUiClass WebUi;
static AsyncWebServer server(80);
static bool otaOk = false;
static String otaErr;

static bool auth(AsyncWebServerRequest* r)
{
    if (r->authenticate("admin", Config.get().adminPass.c_str())) return true;
    // no WWW-Authenticate header: the page asks for the password itself
    r->send(401, "application/json", "{\"ok\":false,\"message\":\"wymagane hasło administratora\",\"auth\":true}");
    return false;
}

static void sendJson(AsyncWebServerRequest* r, JsonDocument& d, int code = 200)
{
    auto* resp = r->beginResponseStream("application/json");
    resp->setCode(code);
    resp->addHeader("Cache-Control", "no-store");
    serializeJson(d, *resp);
    r->send(resp);
}

static void sendMsg(AsyncWebServerRequest* r, bool ok, const String& msg)
{
    JsonDocument d;
    d["ok"] = ok;
    d["message"] = msg;
    sendJson(r, d, ok ? 200 : 400);
}

void WebUiClass::begin()
{
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
        auto* resp = r->beginResponse(200, "text/html; charset=utf-8", WEB_PAGE_GZ, sizeof(WEB_PAGE_GZ));
        resp->addHeader("Content-Encoding", "gzip");
        resp->addHeader("Cache-Control", "no-cache");
        r->send(resp);
    });

    server.on("/api/live", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        Dtu.liveToJson(d.to<JsonObject>());
        d["ap"] = Net.apActive();
        d["ap_name"] = Net.apName();
        d["update"] = Updater.updateAvailable();
        PvOutput.toJson(d["pvo"].to<JsonObject>());
        sendJson(r, d);
    });

    server.on("/api/history/today", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        History.todayToJson(d.to<JsonObject>());
        sendJson(r, d);
    });
    server.on("/api/history/days", HTTP_GET, [](AsyncWebServerRequest* r) {
        int n = r->hasParam("n") ? r->getParam("n")->value().toInt() : 31;
        n = constrain(n, 1, 400);
        JsonDocument d;
        History.daysToJson(d.to<JsonObject>(), n);
        sendJson(r, d);
    });
    server.on("/api/history/months", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        History.monthsToJson(d.to<JsonObject>());
        sendJson(r, d);
    });
    server.on("/api/history/clear", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        History.clearAll();
        sendMsg(r, true, "historia wyczyszczona");
    });

    server.on("/api/config", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        Config.toJson(d.to<JsonObject>(), false);
        d["dtu_serial"] = Config.serialToString(Config.dtuSerial());
        sendJson(r, d);
    });
    server.addHandler(new AsyncCallbackJsonWebHandler("/api/config", [](AsyncWebServerRequest* r, JsonVariant& json) {
        if (r->method() != HTTP_POST) return sendMsg(r, false, "tylko POST");
        if (!auth(r)) return;
        bool restart = false;
        if (!Config.fromJson(json.as<JsonObjectConst>(), restart)) return sendMsg(r, false, "nieprawidłowe ustawienia");
        if (!Config.save()) return sendMsg(r, false, "zapis nie powiódł się");
        JsonDocument d;
        d["ok"] = true;
        d["restart"] = restart;
        d["message"] = restart ? "zapisano, ponowne uruchamianie" : "zapisano";
        sendJson(r, d);
        if (restart) requestRestart();
    }));

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/limit", [](AsyncWebServerRequest* r, JsonVariant& json) {
        if (!auth(r)) return;
        String msg;
        const bool ok = Dtu.setLimit(json["value"] | 0.0f, json["percent"] | true, json["persistent"] | false, msg);
        sendMsg(r, ok, msg);
    }));
    server.addHandler(new AsyncCallbackJsonWebHandler("/api/power", [](AsyncWebServerRequest* r, JsonVariant& json) {
        if (!auth(r)) return;
        String msg;
        const bool ok = Dtu.setPower(json["on"] | true, msg);
        sendMsg(r, ok, msg);
    }));
    server.on("/api/inverter_restart", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        String msg;
        const bool ok = Dtu.restartInverter(msg);
        sendMsg(r, ok, msg);
    });

    server.on("/api/restart", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        sendMsg(r, true, "ponowne uruchamianie");
        requestRestart();
    });

    server.on("/api/wifi_scan", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        const int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);
        d["running"] = n < 0;
        auto a = d["networks"].to<JsonArray>();
        if (n >= 0) {
            for (int i = 0; i < n && i < 30; i++) {
                auto o = a.add<JsonObject>();
                o["ssid"] = WiFi.SSID(i);
                o["rssi"] = WiFi.RSSI(i);
                o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
            }
            WiFi.scanDelete();
        }
        sendJson(r, d);
    });

    server.on("/api/update", HTTP_GET, [](AsyncWebServerRequest* r) {
        JsonDocument d;
        Updater.toJson(d.to<JsonVariant>());
        sendJson(r, d);
    });
    server.on("/api/update/check", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        const bool ok = Updater.requestCheck();
        sendMsg(r, ok, ok ? "sprawdzanie" : "trwa inne zadanie");
    });
    server.on("/api/update/install", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        const bool ok = Updater.requestInstall();
        sendMsg(r, ok, ok ? "pobieranie" : "brak wydania do instalacji albo trwa inne zadanie");
    });

    // manual update with a .bin file from the computer
    server.on(
        "/api/ota", HTTP_POST,
        [](AsyncWebServerRequest* r) {
            if (!auth(r)) return;
            sendMsg(r, otaOk, otaOk ? "wgrano, ponowne uruchamianie" : (otaErr.length() ? otaErr : String("błąd wgrywania")));
            if (otaOk) requestRestart();
        },
        [](AsyncWebServerRequest* r, const String& name, size_t index, uint8_t* data, size_t len, bool final) {
            if (!r->authenticate("admin", Config.get().adminPass.c_str())) return;
            if (index == 0) {
                otaOk = false;
                otaErr = "";
                if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) otaErr = Update.errorString();
            }
            if (otaErr.length()) return;
            if (Update.write(data, len) != len) {
                otaErr = Update.errorString();
                Update.abort();
                return;
            }
            if (final) {
                if (Update.end(true)) otaOk = true;
                else otaErr = Update.errorString();
            }
        });

    server.onNotFound([](AsyncWebServerRequest* r) {
        if (Net.apActive() && !r->url().startsWith("/api/")) { // captive-portal style: everything to the page
            r->redirect("http://192.168.4.1/");
            return;
        }
        r->send(404, "text/plain", "nie ma");
    });

    DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
    server.begin();
    ESP_LOGI(TAG, "web server started");
}

void WebUiClass::loop() {}
