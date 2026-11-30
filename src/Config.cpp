// SPDX-License-Identifier: GPL-2.0-or-later
#include "Config.h"
#include <LittleFS.h>

ConfigClass Config;

static const char* CFG_FILE = "/config.json";

String ConfigClass::serialToString(uint64_t s)
{
    char b[17];
    snprintf(b, sizeof(b), "%08" PRIx32 "%08" PRIx32, (uint32_t)(s >> 32), (uint32_t)(s & 0xFFFFFFFF));
    return String(b);
}

uint64_t ConfigClass::serialFromString(const String& in)
{
    String s = in;
    s.trim();
    s.replace(" ", "");
    uint64_t v = 0;
    for (size_t i = 0; i < s.length() && i < 16; i++) {
        const char c = tolower(s[i]);
        uint8_t d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else return 0;
        v = (v << 4) | d;
    }
    return v;
}

// DTU serial derived from the chip id, like OpenDTU does (199980010xxxxx)
uint64_t ConfigClass::dtuSerial() const
{
    uint32_t chipId = 0;
    for (uint8_t i = 0; i < 17; i += 8) chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
    uint64_t id = 0x199900000000ULL | 0x80000000ULL | 0x0100000ULL;
    for (uint8_t i = 0; i < 5; i++) {
        id |= (uint64_t)(chipId % 10) << (i * 4);
        chipId /= 10;
    }
    return id;
}

bool ConfigClass::load()
{
    File f = LittleFS.open(CFG_FILE, "r");
    if (!f) return false;
    JsonDocument d;
    const bool bad = deserializeJson(d, f) != DeserializationError::Ok;
    f.close();
    if (bad) return false;
    bool dummy;
    JsonObjectConst o = d.as<JsonObjectConst>();
    fromJson(o, dummy);
    // secrets are only taken from the file (fromJson keeps them when empty)
    return true;
}

bool ConfigClass::save()
{
    JsonDocument d;
    toJson(d.to<JsonObject>(), true);
    File f = LittleFS.open("/config.tmp", "w");
    if (!f) return false;
    const bool ok = serializeJson(d, f) > 0;
    f.close();
    if (!ok) return false;
    LittleFS.remove(CFG_FILE);
    return LittleFS.rename("/config.tmp", CFG_FILE);
}

void ConfigClass::toJson(JsonObject o, bool withSecrets) const
{
    o["ssid"] = _c.ssid;
    if (withSecrets) {
        o["pass"] = _c.pass;
        o["admin_pass"] = _c.adminPass;
        o["pvo_key"] = _c.pvoKey;
    } else {
        o["pass_set"] = _c.pass.length() > 0;
        o["pvo_key_set"] = _c.pvoKey.length() > 0;
    }
    o["host"] = _c.host;
    o["tz"] = _c.tz;
    o["ntp"] = _c.ntp;
    o["inv_serial"] = _c.invSerial ? serialToString(_c.invSerial) : String();
    o["inv_name"] = _c.invName;
    o["pin_sdio"] = _c.pinSdio;
    o["pin_clk"] = _c.pinClk;
    o["pin_cs"] = _c.pinCs;
    o["pin_fcs"] = _c.pinFcs;
    o["pin_gpio2"] = _c.pinGpio2;
    o["pin_gpio3"] = _c.pinGpio3;
    o["frequency"] = _c.frequency;
    o["country"] = _c.country;
    o["pa_level"] = _c.paLevel;
    o["poll"] = _c.pollInterval;
    o["lat"] = _c.lat;
    o["lon"] = _c.lon;
    o["poll_night"] = _c.pollAtNight;
    o["repo"] = _c.repo;
    o["auto_check"] = _c.autoCheck;
    o["pvo_enabled"] = _c.pvoEnabled;
    o["pvo_sid"] = _c.pvoSid;
    o["pvo_interval"] = _c.pvoInterval;
}

static bool pinOk(int v)
{
    // ESP32: usable GPIOs, no flash pins (6-11), 34-39 input only (fine for gpio2/gpio3)
    return v == -1 || (v >= 0 && v <= 39 && !(v >= 6 && v <= 11));
}

bool ConfigClass::fromJson(JsonObjectConst o, bool& restart)
{
    DtuConfig n = _c;
    restart = false;
    if (o["ssid"].is<const char*>()) n.ssid = o["ssid"].as<String>();
    if (o["pass"].is<const char*>() && strlen(o["pass"] | "") > 0) n.pass = o["pass"].as<String>();
    if (o["pass_clear"] | false) n.pass = "";
    if (o["admin_pass"].is<const char*>() && strlen(o["admin_pass"] | "") > 0) n.adminPass = o["admin_pass"].as<String>();
    if (o["host"].is<const char*>()) n.host = o["host"].as<String>();
    if (o["tz"].is<const char*>()) n.tz = o["tz"].as<String>();
    if (o["ntp"].is<const char*>()) n.ntp = o["ntp"].as<String>();
    if (o["inv_serial"].is<const char*>()) n.invSerial = serialFromString(o["inv_serial"].as<String>());
    if (o["inv_name"].is<const char*>()) n.invName = o["inv_name"].as<String>();
    n.pinSdio = o["pin_sdio"] | (int)n.pinSdio;
    n.pinClk = o["pin_clk"] | (int)n.pinClk;
    n.pinCs = o["pin_cs"] | (int)n.pinCs;
    n.pinFcs = o["pin_fcs"] | (int)n.pinFcs;
    n.pinGpio2 = o["pin_gpio2"] | (int)n.pinGpio2;
    n.pinGpio3 = o["pin_gpio3"] | (int)n.pinGpio3;
    n.frequency = o["frequency"] | n.frequency;
    n.country = o["country"] | n.country;
    n.paLevel = o["pa_level"] | (int)n.paLevel;
    n.pollInterval = o["poll"] | n.pollInterval;
    n.lat = o["lat"] | n.lat;
    n.lon = o["lon"] | n.lon;
    n.pollAtNight = o["poll_night"] | n.pollAtNight;
    if (o["repo"].is<const char*>()) n.repo = o["repo"].as<String>();
    n.autoCheck = o["auto_check"] | n.autoCheck;
    n.pvoEnabled = o["pvo_enabled"] | n.pvoEnabled;
    if (o["pvo_key"].is<const char*>() && strlen(o["pvo_key"] | "") > 0) n.pvoKey = o["pvo_key"].as<String>();
    n.pvoSid = o["pvo_sid"] | n.pvoSid;
    n.pvoInterval = o["pvo_interval"] | (int)n.pvoInterval;
    n.pvoKey.trim();

    n.host.trim();
    n.repo.trim();
    if (n.repo.startsWith("https://github.com/")) n.repo = n.repo.substring(19);
    while (n.repo.endsWith("/")) n.repo.remove(n.repo.length() - 1);
    if (n.repo.isEmpty()) n.repo = DTU_REPO_DEFAULT;
    if (n.host.isEmpty()) n.host = "dtubyokty";
    if (n.ssid.length() > 32 || n.pass.length() > 64 || n.adminPass.length() > 32 || n.invName.length() > 31) return false;
    for (int p : { (int)n.pinSdio, (int)n.pinClk, (int)n.pinCs, (int)n.pinFcs, (int)n.pinGpio2, (int)n.pinGpio3 })
        if (!pinOk(p)) return false;
    if (n.country > 2 || n.pollInterval < 2 || n.pollInterval > 600 || n.paLevel < -10 || n.paLevel > 20) return false;
    if (n.frequency < 860000000UL || n.frequency > 940000000UL) return false;
    if (n.pvoKey.length() > 64 || !(n.pvoInterval == 5 || n.pvoInterval == 10 || n.pvoInterval == 15)) return false;
    if (n.lat < -90 || n.lat > 90 || n.lon < -180 || n.lon > 180) return false;

    restart = n.ssid != _c.ssid || n.pass != _c.pass || n.host != _c.host || n.invSerial != _c.invSerial
        || n.pinSdio != _c.pinSdio || n.pinClk != _c.pinClk || n.pinCs != _c.pinCs || n.pinFcs != _c.pinFcs
        || n.pinGpio2 != _c.pinGpio2 || n.pinGpio3 != _c.pinGpio3 || n.country != _c.country || n.frequency != _c.frequency;
    _c = n;
    return true;
}
