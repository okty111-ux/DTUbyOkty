// SPDX-License-Identifier: GPL-2.0-or-later
// Wi-Fi: home network (STA); own access point "DTUbyOkty-XXXX" when no network is set
// or the home network is not reachable, so the settings page can always be opened.
#pragma once
#include <Arduino.h>

class NetClass {
public:
    void begin();
    void loop();
    bool connected() const;
    bool apActive() const { return _ap; }
    String apName() const { return _apName; }
    String ip() const;
    int rssi() const;
    bool timeValid() const;

private:
    void startAp();
    void stopAp();
    bool _ap = false;
    String _apName;
    uint32_t _lostSince = 0;
    uint32_t _lastTry = 0;
    bool _mdns = false;
};

extern NetClass Net;
