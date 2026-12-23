#pragma once
#include <Arduino.h>

// SD SPI: -1 means no wired/configured slot. Do not guess GPIOs.
// The display already uses SPI pins 11/12/13; use a separate CS only
// after checking the actual board schematic and slot wiring.
#ifndef BIKE_SD_CS
#define BIKE_SD_CS -1
#endif

void initStorage();
void updateStorage();
void drawStorageInfo();
const char* storageName();

void reportStorage();
