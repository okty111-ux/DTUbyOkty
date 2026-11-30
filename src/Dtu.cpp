// SPDX-License-Identifier: GPL-2.0-or-later
#include "Dtu.h"
#include "Config.h"
#include "Net.h"
#include <Hoymiles.h>
#include <SpiManager.h>
#include <sunset.h>
#include <esp_log.h>

#undef TAG
static const char* TAG = "dtu";

DtuClass Dtu;

static std::shared_ptr<InverterAbstract> inv()
{
    return Hoymiles.getNumInverters() ? Hoymiles.getInverterByPos(0) : nullptr;
}

void DtuClass::begin()
{
    const DtuConfig& c = Config.get();
    SpiManagerInst.register_bus(SPI2_HOST);
    SpiManagerInst.register_bus(SPI3_HOST);

    Hoymiles.init();
    if (c.pinSdio < 0 || c.pinClk < 0 || c.pinCs < 0 || c.pinFcs < 0) {
        ESP_LOGE(TAG, "CMT2300A pins not set");
        return;
    }
    Hoymiles.initCMT(c.pinSdio, c.pinClk, c.pinCs, c.pinFcs, c.pinGpio2, c.pinGpio3);
    Hoymiles.getRadioCmt()->setCountryMode(static_cast<CountryModeId_t>(c.country));
    Hoymiles.getRadioCmt()->setInverterTargetFrequency(c.frequency);
    Hoymiles.getRadioCmt()->setPALevel(c.paLevel);
    Hoymiles.getRadioCmt()->setDtuSerial(Config.dtuSerial());
    Hoymiles.getRadioNrf()->setDtuSerial(Config.dtuSerial());
    Hoymiles.setPollInterval(c.pollInterval);
    _radioOk = Hoymiles.getRadioCmt()->isInitialized();
    ESP_LOGI(TAG, "CMT2300A %s", _radioOk ? "ready" : "NOT found - check the wiring");

    if (c.invSerial) {
        auto i = Hoymiles.addInverter(c.invName.c_str(), c.invSerial);
        if (i) {
            i->setReachableThreshold(3);
            i->setZeroValuesIfUnreachable(true);  // night: 0 W instead of the last value
            i->setZeroYieldDayOnMidnight(true);
            i->setClearEventlogOnMidnight(true);
            ESP_LOGI(TAG, "inverter %s added (%s)", Config.serialToString(c.invSerial).c_str(), i->typeName().c_str());
        } else {
            ESP_LOGW(TAG, "inverter type not supported");
        }
    }
}

static int tzOffsetHours()
{
    time_t now = time(nullptr);
    struct tm lt, gt;
    localtime_r(&now, &lt);
    gmtime_r(&now, &gt);
    gt.tm_isdst = lt.tm_isdst;
    return (int)lround(difftime(mktime(&lt), mktime(&gt)) / 3600.0);
}

void DtuClass::updateSun()
{
    const DtuConfig& c = Config.get();
    struct tm t;
    if (!Net.timeValid() || !getLocalTime(&t, 5) || (c.lat == 0 && c.lon == 0)) {
        _sunKnown = false;
        _day = true; // unknown place or time: poll all the time
        return;
    }
    const int ymd = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
    if (ymd != _sunYmd) {
        _sunYmd = ymd;
        SunSet sun;
        sun.setPosition(c.lat, c.lon, tzOffsetHours());
        sun.setCurrentDate(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        const double r = sun.calcCustomSunrise(SunSet::SUNSET_CIVIL);
        const double s = sun.calcCustomSunset(SunSet::SUNSET_CIVIL);
        if (std::isnan(r) || std::isnan(s)) {
            _sunKnown = false;
        } else {
            _riseMin = (int)r;
            _setMin = (int)s;
            _sunKnown = true;
            char b[8];
            snprintf(b, sizeof(b), "%02d:%02d", _riseMin / 60, _riseMin % 60);
            _sunriseTxt = b;
            snprintf(b, sizeof(b), "%02d:%02d", _setMin / 60, _setMin % 60);
            _sunsetTxt = b;
        }
    }
    const int m = t.tm_hour * 60 + t.tm_min;
    _day = !_sunKnown || (m >= _riseMin && m < _setMin);
}

void DtuClass::loop()
{
    Hoymiles.loop();
    const uint32_t now = millis();
    if (now - _lastSettings < 10000 && _lastSettings) return;
    _lastSettings = now;
    updateSun();
    auto i = inv();
    if (!i) return;
    // Fusion fix: no polling and no commands at night when the inverter has no power,
    // so there are no "no answer" errors and the radio stays quiet
    const bool active = _day || Config.get().pollAtNight;
    i->setEnablePolling(active);
    i->setEnableCommands(active);
    _valid = i->Statistics()->getLastUpdate() > 0;
}

float DtuClass::powerW()
{
    auto i = inv();
    return i && _valid ? i->Statistics()->getChannelFieldValue(TYPE_AC, CH0, FLD_PAC) : 0;
}

float DtuClass::yieldDayWh()
{
    auto i = inv();
    return i && _valid ? i->Statistics()->getChannelFieldValue(TYPE_AC, CH0, FLD_YD) : 0;
}

float DtuClass::yieldTotalKwh()
{
    auto i = inv();
    return i && _valid ? i->Statistics()->getChannelFieldValue(TYPE_AC, CH0, FLD_YT) : 0;
}

float DtuClass::temperature()
{
    auto i = inv();
    if (!i || !_valid || !i->isReachable()) return NAN;
    auto st = i->Statistics();
    return st->hasChannelFieldValue(TYPE_INV, CH0, FLD_T) ? st->getChannelFieldValue(TYPE_INV, CH0, FLD_T) : NAN;
}

float DtuClass::acVoltage()
{
    auto i = inv();
    if (!i || !_valid || !i->isReachable()) return NAN;
    auto st = i->Statistics();
    if (st->hasChannelFieldValue(TYPE_AC, CH0, FLD_UAC_1N))
        return (st->getChannelFieldValue(TYPE_AC, CH0, FLD_UAC_1N) + st->getChannelFieldValue(TYPE_AC, CH0, FLD_UAC_2N)
                   + st->getChannelFieldValue(TYPE_AC, CH0, FLD_UAC_3N)) / 3.0f;
    return st->hasChannelFieldValue(TYPE_AC, CH0, FLD_UAC) ? st->getChannelFieldValue(TYPE_AC, CH0, FLD_UAC) : NAN;
}

bool DtuClass::producing()
{
    auto i = inv();
    // Fusion fix: "producing" only with real power (the flag stays on at night otherwise)
    return i && i->isReachable() && i->isProducing() && powerW() > 0.5f;
}

void DtuClass::liveToJson(JsonObject o)
{
    const DtuConfig& c = Config.get();
    o["version"] = DTU_VERSION;
    o["dtu_serial"] = Config.serialToString(Config.dtuSerial());
    o["radio_ok"] = _radioOk;
    o["is_day"] = _day;
    o["sun_known"] = _sunKnown;
    o["sunrise"] = _sunriseTxt;
    o["sunset"] = _sunsetTxt;
    o["poll_active"] = _day || c.pollAtNight;
    o["uptime"] = (uint32_t)(millis() / 1000);
    o["heap"] = ESP.getFreeHeap();
    o["rssi"] = Net.rssi();
    o["ip"] = Net.ip();
    o["time_valid"] = Net.timeValid();
    auto i = inv();
    if (!i) {
        o["configured"] = false;
        return;
    }
    o["configured"] = true;
    o["name"] = i->name();
    o["serial"] = i->serialString();
    o["type"] = i->typeName();
    o["reachable"] = i->isReachable();
    o["producing"] = producing();
    auto st = i->Statistics();
    const uint32_t lu = st->getLastUpdate();
    o["valid"] = lu > 0;
    o["age_s"] = lu ? (uint32_t)((millis() - lu) / 1000) : 0;
    o["limit_pct"] = i->SystemConfigPara()->getLimitPercent();
    o["max_power"] = i->DevInfo()->getMaxPower();
    o["limit_cmd"] = (int)i->SystemConfigPara()->getLastLimitCommandSuccess();
    o["power_cmd"] = (int)i->PowerCommand()->getLastPowerCommandSuccess();

    auto ac = o["ac"].to<JsonObject>();
    auto put = [&](JsonObject t, const char* k, ChannelType_t ty, ChannelNum_t ch, FieldId_t f) {
        if (st->hasChannelFieldValue(ty, ch, f)) t[k] = st->getChannelFieldValue(ty, ch, f);
    };
    put(ac, "p", TYPE_AC, CH0, FLD_PAC);
    put(ac, "u", TYPE_AC, CH0, FLD_UAC);
    put(ac, "i", TYPE_AC, CH0, FLD_IAC);
    put(ac, "u1", TYPE_AC, CH0, FLD_UAC_1N);
    put(ac, "u2", TYPE_AC, CH0, FLD_UAC_2N);
    put(ac, "u3", TYPE_AC, CH0, FLD_UAC_3N);
    put(ac, "i1", TYPE_AC, CH0, FLD_IAC_1);
    put(ac, "i2", TYPE_AC, CH0, FLD_IAC_2);
    put(ac, "i3", TYPE_AC, CH0, FLD_IAC_3);
    put(ac, "f", TYPE_AC, CH0, FLD_F);
    put(ac, "pf", TYPE_AC, CH0, FLD_PF);
    put(ac, "q", TYPE_AC, CH0, FLD_Q);
    put(ac, "yd", TYPE_AC, CH0, FLD_YD);
    put(ac, "yt", TYPE_AC, CH0, FLD_YT);
    auto in = o["inv"].to<JsonObject>();
    put(in, "t", TYPE_INV, CH0, FLD_T);
    put(in, "pdc", TYPE_INV, CH0, FLD_PDC);
    put(in, "eff", TYPE_INV, CH0, FLD_EFF);
    put(in, "yd", TYPE_INV, CH0, FLD_YD);
    put(in, "yt", TYPE_INV, CH0, FLD_YT);

    auto dc = o["dc"].to<JsonArray>();
    for (auto& ch : st->getChannelsByType(TYPE_DC)) {
        auto d = dc.add<JsonObject>();
        d["ch"] = (int)ch + 1;
        put(d, "u", TYPE_DC, ch, FLD_UDC);
        put(d, "i", TYPE_DC, ch, FLD_IDC);
        put(d, "p", TYPE_DC, ch, FLD_PDC);
        put(d, "yd", TYPE_DC, ch, FLD_YD);
        put(d, "yt", TYPE_DC, ch, FLD_YT);
        put(d, "irr", TYPE_DC, ch, FLD_IRR);
    }
    auto r = o["radio"].to<JsonObject>();
    r["tx"] = i->RadioStats.TxRequestData;
    r["ok"] = i->RadioStats.RxSuccess;
    r["partial"] = i->RadioStats.RxFailPartialAnswer;
    r["none"] = i->RadioStats.RxFailNoAnswer;
    r["corrupt"] = i->RadioStats.RxFailCorruptData;
}

bool DtuClass::setLimit(float value, bool percent, bool persistent, String& msg)
{
    auto i = inv();
    if (!i) { msg = "brak falownika w ustawieniach"; return false; }
    if (!i->isReachable()) { msg = "falownik nie odpowiada (noc albo brak zasilania z paneli)"; return false; }
    if (percent ? (value < 2 || value > 100) : (value < 10 || value > 100000)) { msg = "nieprawidłowa wartość limitu"; return false; }
    const PowerLimitControlType t = percent ? (persistent ? RelativPersistent : RelativNonPersistent)
                                            : (persistent ? AbsolutPersistent : AbsolutNonPersistent);
    if (!i->sendActivePowerControlRequest(value, t)) { msg = "polecenie nie zostało wysłane"; return false; }
    msg = "polecenie limitu wysłane";
    return true;
}

bool DtuClass::setPower(bool on, String& msg)
{
    auto i = inv();
    if (!i) { msg = "brak falownika w ustawieniach"; return false; }
    if (!i->isReachable()) { msg = "falownik nie odpowiada"; return false; }
    if (!i->sendPowerControlRequest(on)) { msg = "polecenie nie zostało wysłane"; return false; }
    msg = on ? "polecenie włączenia wysłane" : "polecenie wyłączenia wysłane";
    return true;
}

bool DtuClass::restartInverter(String& msg)
{
    auto i = inv();
    if (!i) { msg = "brak falownika w ustawieniach"; return false; }
    if (!i->isReachable()) { msg = "falownik nie odpowiada"; return false; }
    if (!i->sendRestartControlRequest()) { msg = "polecenie nie zostało wysłane"; return false; }
    msg = "polecenie restartu wysłane";
    return true;
}
