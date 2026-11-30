// SPDX-License-Identifier: GPL-2.0-or-later
// DTUbyOkty - settings stored in /config.json (LittleFS)
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#ifndef DTU_VERSION
#define DTU_VERSION 0
#endif
#define DTU_REPO_DEFAULT "okty111-ux/DTUbyOkty"
#define DTU_ASSET_NAME "dtubyokty.bin"

struct DtuConfig {
    // network
    String ssid;
    String pass;
    String host = "dtubyokty";
    String adminPass = "admin";
    String tz = "CET-1CEST,M3.5.0,M10.5.0/3";
    String ntp = "pool.ntp.org";

    // inverter
    uint64_t invSerial = 0;
    String invName = "Hoymiles";

    // CMT2300A (Ebyte E49) pins; -1 = not connected
    int8_t pinSdio = 23;
    int8_t pinClk = 18;
    int8_t pinCs = 19;
    int8_t pinFcs = 21;
    int8_t pinGpio2 = -1;
    int8_t pinGpio3 = 22;
    uint32_t frequency = 865000000; // Hz
    uint8_t country = 0;            // 0 = EU, 1 = US, 2 = BR
    int8_t paLevel = 0;             // dBm, -10 ... 20
    uint16_t pollInterval = 5;      // s

    // place (sunrise / sunset): no polling at night
    float lat = 0;
    float lon = 0;
    bool pollAtNight = false;

    // update from GitHub
    String repo = DTU_REPO_DEFAULT;
    bool autoCheck = true;

    // PVOutput.org (status every pvoInterval minutes)
    bool pvoEnabled = false;
    String pvoKey;
    uint32_t pvoSid = 0;
    uint8_t pvoInterval = 5;
};

class ConfigClass {
public:
    bool load();
    bool save();
    DtuConfig& get() { return _c; }
    void toJson(JsonObject o, bool withSecrets) const;
    // returns false on invalid values; restart tells whether a reboot is needed
    bool fromJson(JsonObjectConst o, bool& restart);
    static String serialToString(uint64_t s);
    static uint64_t serialFromString(const String& s);
    uint64_t dtuSerial() const;

private:
    DtuConfig _c;
};

extern ConfigClass Config;
