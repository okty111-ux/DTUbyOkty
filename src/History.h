// SPDX-License-Identifier: GPL-2.0-or-later
// Energy history in LittleFS: today's power curve (5 min), days (up to 400) and months.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

struct DayRec {
    uint32_t ymd;  // 20261130
    uint32_t wh;   // energy of the day
    uint16_t peak; // highest power, W
    uint16_t res;
};

struct MonthRec {
    uint32_t ym; // 202611
    uint32_t wh;
};

class HistoryClass {
public:
    void begin();
    void loop();
    void todayToJson(JsonObject o);
    void daysToJson(JsonObject o, int count);
    void monthsToJson(JsonObject o);
    void clearAll();
    void flush(); // write everything (before a restart)

private:
    void load();
    void saveDays();
    void saveMonths();
    void saveToday();
    void newDay(uint32_t ymd);
    void updateRecords();

    static const int SLOTS = 288; // 24 h / 5 min
    uint32_t _ymd = 0;
    uint16_t _curve[SLOTS];
    float _sum = 0;
    uint16_t _n = 0;
    int _slot = -1;
    float _todayWh = 0;    // from the inverter counter (max seen today)
    float _integralWh = 0; // own integration, used when the counter is missing
    uint16_t _peak = 0;
    uint32_t _lastSample = 0, _lastSave = 0;
    std::vector<DayRec> _days;
    std::vector<MonthRec> _months;
    bool _dirty = false;
};

extern HistoryClass History;
