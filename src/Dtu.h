// SPDX-License-Identifier: GPL-2.0-or-later
// Hoymiles communication (CMT2300A), night handling and live data
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

class DtuClass {
public:
    void begin();
    void loop();
    void liveToJson(JsonObject o);
    // commands (from the web page); false + message when not possible
    bool setLimit(float value, bool percent, bool persistent, String& msg);
    bool setPower(bool on, String& msg);
    bool restartInverter(String& msg);

    // values for the history
    bool valid() const { return _valid; }
    float powerW();     // AC power now
    float yieldDayWh(); // today's energy from the inverter counters
    float yieldTotalKwh();
    bool producing();
    float temperature(); // NAN when unknown
    float acVoltage();   // NAN when unknown (3 phases: average)
    bool isDay() const { return _day; }
    String sunrise() const { return _sunriseTxt; }
    String sunset() const { return _sunsetTxt; }
    bool radioOk() const { return _radioOk; }

private:
    void updateSun();
    bool _valid = false;
    bool _radioOk = false;
    bool _day = true;
    int _sunYmd = -1;
    int _riseMin = 0, _setMin = 24 * 60;
    bool _sunKnown = false;
    String _sunriseTxt, _sunsetTxt;
    uint32_t _lastSettings = 0;
};

extern DtuClass Dtu;
