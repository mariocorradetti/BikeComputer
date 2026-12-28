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

#include <stdint.h>
// Archivio trasferibile: solo file CSV chiusi, mai la sessione attiva.
struct RideFileInfo {
    char name[48];
    uint32_t size;
    uint32_t crc32;
};
bool getRideFileInfo(const char* name, RideFileInfo& info);
bool listRideFile(unsigned index, RideFileInfo& info);
size_t readRideFile(const char* name, uint32_t offset, uint8_t* data, size_t length);
// Cancella solo se dimensione e CRC coincidono con il file sul dispositivo.
bool acknowledgeRideFile(const char* name, uint32_t size, uint32_t crc32);

void handleStorageSerial();

// SD browser: files only; deletion restricted to map files under /maps/detail.
struct SdBrowserEntry { String path; uint32_t size; uint32_t hash; bool removable; };
int sdBrowserEntry(unsigned index, SdBrowserEntry& entry); // 1 found, 0 end, -1 unavailable
bool sdBrowserDelete(unsigned index, uint32_t hash);
