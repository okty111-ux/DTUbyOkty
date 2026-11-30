// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <Arduino.h>

// Restart from the main loop after the history is written. The restart itself goes
// through a short deep sleep: a full reset of the chip and the radio
// (Fusion fix: after a plain esp_restart() the board sometimes did not come back).
void requestRestart(uint32_t delayMs = 1500);
void restartLoop();
