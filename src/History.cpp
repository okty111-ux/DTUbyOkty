// SPDX-License-Identifier: GPL-2.0-or-later
#include "History.h"
#include "Dtu.h"
#include "Net.h"
#include <LittleFS.h>
#include <esp_log.h>

#undef TAG
static const char* TAG = "history";

HistoryClass History;

#define F_DAYS "/days.bin"
#define F_MONTHS "/months.bin"
#define F_TODAY "/today.bin"
#define MAX_DAYS 400
#define MAX_MONTHS 240
#define SAVE_EVERY_MS (15UL * 60UL * 1000UL)

static bool localNow(struct tm& t)
{
    if (!Net.timeValid()) return false;
    time_t now = time(nullptr);
    localtime_r(&now, &t);
    return true;
}

template <typename T>
static void readVec(const char* path, std::vector<T>& v, size_t max)
{
    v.clear();
    File f = LittleFS.open(path, "r");
    if (!f) return;
    T r;
    while (v.size() < max && f.read((uint8_t*)&r, sizeof(r)) == sizeof(r)) v.push_back(r);
    f.close();
}

template <typename T>
static void writeVec(const char* path, const std::vector<T>& v)
{
    String tmp = String(path) + ".tmp";
    File f = LittleFS.open(tmp, "w");
    if (!f) return;
    if (!v.empty()) f.write((const uint8_t*)v.data(), v.size() * sizeof(T));
    f.close();
    LittleFS.remove(path);
    LittleFS.rename(tmp, path);
}

void HistoryClass::begin()
{
    memset(_curve, 0, sizeof(_curve));
    load();
}

void HistoryClass::load()
{
    readVec(F_DAYS, _days, MAX_DAYS);
    readVec(F_MONTHS, _months, MAX_MONTHS);
    File f = LittleFS.open(F_TODAY, "r");
    if (f) {
        uint32_t ymd = 0;
        if (f.read((uint8_t*)&ymd, 4) == 4 && f.read((uint8_t*)_curve, sizeof(_curve)) == sizeof(_curve)) {
            _ymd = ymd;
            f.read((uint8_t*)&_todayWh, sizeof(_todayWh));
            f.read((uint8_t*)&_integralWh, sizeof(_integralWh));
            f.read((uint8_t*)&_peak, sizeof(_peak));
        } else {
            memset(_curve, 0, sizeof(_curve));
        }
        f.close();
    }
    ESP_LOGI(TAG, "%u days, %u months, today %u", (unsigned)_days.size(), (unsigned)_months.size(), (unsigned)_ymd);
}

void HistoryClass::saveToday()
{
    File f = LittleFS.open(F_TODAY ".tmp", "w");
    if (!f) return;
    f.write((const uint8_t*)&_ymd, 4);
    f.write((const uint8_t*)_curve, sizeof(_curve));
    f.write((const uint8_t*)&_todayWh, sizeof(_todayWh));
    f.write((const uint8_t*)&_integralWh, sizeof(_integralWh));
    f.write((const uint8_t*)&_peak, sizeof(_peak));
    f.close();
    LittleFS.remove(F_TODAY);
    LittleFS.rename(F_TODAY ".tmp", F_TODAY);
}

void HistoryClass::saveDays() { writeVec(F_DAYS, _days); }
void HistoryClass::saveMonths() { writeVec(F_MONTHS, _months); }

// writes today's energy into the day list and the month total
void HistoryClass::updateRecords()
{
    if (!_ymd) return;
    const uint32_t wh = (uint32_t)lroundf(_todayWh > 0 ? _todayWh : _integralWh);
    if (wh == 0 && _peak == 0) return; // nothing produced (yet)
    if (_days.empty() || _days.back().ymd != _ymd) {
        if (!_days.empty() && _days.back().ymd > _ymd) return; // clock went back, ignore
        _days.push_back({ _ymd, wh, _peak, 0 });
        if (_days.size() > MAX_DAYS) _days.erase(_days.begin());
    } else {
        _days.back().wh = wh;
        _days.back().peak = _peak;
    }
    // month = sum of its days
    const uint32_t ym = _ymd / 100;
    uint32_t sum = 0;
    for (auto& d : _days)
        if (d.ymd / 100 == ym) sum += d.wh;
    if (_months.empty() || _months.back().ym != ym) {
        if (!_months.empty() && _months.back().ym > ym) return;
        _months.push_back({ ym, sum });
        if (_months.size() > MAX_MONTHS) _months.erase(_months.begin());
    } else {
        _months.back().wh = sum;
    }
}

void HistoryClass::newDay(uint32_t ymd)
{
    if (_ymd) {
        updateRecords();
        saveDays();
        saveMonths();
    }
    _ymd = ymd;
    memset(_curve, 0, sizeof(_curve));
    _todayWh = 0;
    _integralWh = 0;
    _peak = 0;
    _sum = 0;
    _n = 0;
    _slot = -1;
    saveToday();
}

void HistoryClass::loop()
{
    const uint32_t now = millis();
    if (now - _lastSample < 10000 && _lastSample) return;
    const uint32_t dt = _lastSample ? now - _lastSample : 0;
    _lastSample = now;
    struct tm t;
    if (!localNow(t)) return;
    const uint32_t ymd = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
    if (ymd != _ymd) newDay(ymd);

    const float p = Dtu.producing() ? Dtu.powerW() : 0;
    const int slot = (t.tm_hour * 60 + t.tm_min) / 5;
    if (slot != _slot) {
        _slot = slot;
        _sum = 0;
        _n = 0;
    }
    _sum += p;
    _n++;
    _curve[slot] = (uint16_t)lroundf(_sum / _n);
    if (p > _peak) _peak = (uint16_t)lroundf(p);
    if (dt > 0 && dt < 120000) _integralWh += p * dt / 3600000.0f;
    // the inverter counter is the reference; it is 0 until the inverter answers today
    const float yd = Dtu.yieldDayWh();
    if (Dtu.valid() && yd > _todayWh && yd < 200000) _todayWh = yd;

    if (now - _lastSave > SAVE_EVERY_MS) {
        _lastSave = now;
        updateRecords();
        saveToday();
        saveDays();
        saveMonths();
    }
}

void HistoryClass::todayToJson(JsonObject o)
{
    o["date"] = _ymd;
    o["step"] = 300;
    o["wh"] = lroundf(_todayWh > 0 ? _todayWh : _integralWh);
    o["peak"] = _peak;
    auto a = o["p"].to<JsonArray>();
    int last = _slot >= 0 ? _slot : SLOTS - 1;
    for (int i = 0; i <= last && i < SLOTS; i++) a.add(_curve[i]);
}

void HistoryClass::daysToJson(JsonObject o, int count)
{
    updateRecords();
    auto a = o["days"].to<JsonArray>();
    const int n = _days.size();
    for (int i = max(0, n - count); i < n; i++) {
        auto d = a.add<JsonArray>();
        d.add(_days[i].ymd);
        d.add(_days[i].wh);
        d.add(_days[i].peak);
    }
}

void HistoryClass::monthsToJson(JsonObject o)
{
    updateRecords();
    auto a = o["months"].to<JsonArray>();
    for (auto& m : _months) {
        auto d = a.add<JsonArray>();
        d.add(m.ym);
        d.add(m.wh);
    }
    o["total_kwh"] = Dtu.yieldTotalKwh();
}

void HistoryClass::clearAll()
{
    _days.clear();
    _months.clear();
    LittleFS.remove(F_DAYS);
    LittleFS.remove(F_MONTHS);
    const uint32_t y = _ymd;
    _ymd = 0;
    newDay(y);
}

void HistoryClass::flush()
{
    if (!_ymd) return;
    updateRecords();
    saveToday();
    saveDays();
    saveMonths();
}
