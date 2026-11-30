// SPDX-License-Identifier: GPL-2.0-or-later
// DTUbyOkty - lightweight DTU for one Hoymiles inverter (ESP32 + CMT2300A / Ebyte E49)
#include "Config.h"
#include "Dtu.h"
#include "History.h"
#include "Net.h"
#include "PvOutput.h"
#include "Updater.h"
#include "Util.h"
#include "WebUi.h"
#include <LittleFS.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_sleep.h>
#include <esp_wifi.h>

#undef TAG
static const char* TAG = "main";

static volatile uint32_t restartAt = 0;

void requestRestart(uint32_t delayMs)
{
    uint32_t t = millis() + delayMs;
    restartAt = t ? t : 1;
}

void restartLoop()
{
    if (!restartAt || (int32_t)(millis() - restartAt) < 0) return;
    History.flush();
    LittleFS.end();
    esp_wifi_stop();
    delay(100);
    esp_sleep_enable_timer_wakeup(500000);
    esp_deep_sleep_start();
}

void setup()
{
    Serial.begin(115200);
    ESP_LOGI(TAG, "DTUbyOkty v%d", DTU_VERSION);
    if (!LittleFS.begin(true)) ESP_LOGE(TAG, "LittleFS not available");
    if (!Config.load()) {
        ESP_LOGI(TAG, "no settings yet - defaults, access point mode");
        Config.save();
    }
    Net.begin();
    Dtu.begin();
    History.begin();
    WebUi.begin();
    Updater.begin();
    // the new firmware started fine: no rollback
    esp_ota_mark_app_valid_cancel_rollback();
}

void loop()
{
    Net.loop();
    Dtu.loop();
    History.loop();
    Updater.loop();
    PvOutput.loop();
    restartLoop();
    delay(1);
}
