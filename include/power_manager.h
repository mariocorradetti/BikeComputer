#pragma once
#include <Arduino.h>

// Standby della sola retroilluminazione; il microcontrollore resta attivo.
constexpr unsigned long DISPLAY_IDLE_TIMEOUT_MS = 30000UL;
void initPowerManager();
void updatePowerManager();
void notifyDisplayInteraction();
bool consumeWakeTouch(bool pressed);
bool isDisplayOn();
