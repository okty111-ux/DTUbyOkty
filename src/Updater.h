// SPDX-License-Identifier: GPL-2.0-or-later
// "Aktualizacja z GitHuba": releases v<N> of the configured repository,
// asset dtubyokty.bin verified with SHA256SUMS.txt before the boot partition is switched.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <mutex>

#define DTU_TAG_PREFIX "v"

enum class UpState : uint8_t { Idle, Checking, UpToDate, Available, Downloading, Verifying, Done, Error };

class UpdaterClass {
public:
    void begin();
    void loop();
    void toJson(JsonVariant root);
    bool requestCheck();   // async
    bool requestInstall(); // async, needs a found release
    bool updateAvailable();

private:
    static void taskEntry(void* arg);
    void startTask();
    void doCheck();
    void doInstall();
    bool fetchSha(const String& url, String& sha);
    void setState(UpState s, const String& msg = "");

    std::mutex _mutex;
    UpState _state = UpState::Idle;
    String _msg;
    int _latest = 0;
    String _tag, _name, _date, _notes, _binUrl, _shaUrl, _pageUrl;
    uint32_t _binSize = 0;
    uint32_t _done = 0, _total = 0;
    time_t _lastCheck = 0;
    uint32_t _bootMs = 0, _lastCheckMs = 0;
    bool _checkedOnce = false;
    volatile bool _busy = false;
    uint8_t _job = 0;
};

extern UpdaterClass Updater;
