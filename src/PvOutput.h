// SPDX-License-Identifier: GPL-2.0-or-later
// PVOutput.org: power, energy of the day, temperature and voltage every 5/10/15 minutes
// (API "addstatus"; key and system id from pvoutput.org -> Settings).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <mutex>

class PvOutputClass {
public:
    void loop();
    void toJson(JsonObject o);

private:
    static void taskEntry(void* arg);
    void send();
    std::mutex _mutex;
    volatile bool _busy = false;
    int _lastSlot = -1;
    String _body;
    String _msg = "wyłączone";
    bool _ok = false;
    time_t _lastTry = 0, _lastOk = 0;
    uint32_t _sent = 0, _failed = 0;
};

extern PvOutputClass PvOutput;
