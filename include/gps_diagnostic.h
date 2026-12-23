#pragma once
#include <Arduino.h>

// FNK0104B: UART connector, ESP32-side signal names.
// USB CDC remains the debug console (ARDUINO_USB_CDC_ON_BOOT=1).
namespace BikeGps {
static HardwareSerial uart(0);
static constexpr int RX_PIN = 44;
static constexpr int TX_PIN = 43;
static constexpr uint32_t BAUD = 9600;
static uint32_t bytes = 0, lines = 0, lastReport = 0, lastByte = 0;
static char line[160];
static size_t used = 0;
static bool collecting = false;

inline void begin() {
    uart.begin(BAUD, SERIAL_8N1, RX_PIN, TX_PIN);
    Serial.println("[GPS] UART0: RX=44 TX=43, 9600 baud; USB CDC debug");
}

inline void update() {
    // Limit work per loop so the display and BLE remain responsive.
    for (int n = 0; n < 256 && uart.available(); ++n) {
        char c = (char)uart.read();
        ++bytes;
        lastByte = millis();
        if (c == '$') { used = 0; collecting = true; }
        if (!collecting) continue;
        if (c == '\n') {
            line[used] = 0;
            Serial.print("[GPS NMEA] ");
            Serial.println(line);
            ++lines;
            collecting = false;
        } else if (c != '\r') {
            if (used < sizeof(line)-1) line[used++] = c;
            else { collecting = false; used = 0; }
        }
    }
    uint32_t now = millis();
    if (now - lastReport >= 5000) {
        lastReport = now;
        Serial.printf("[GPS] bytes=%lu lines=%lu UART=%s\n",
            (unsigned long)bytes, (unsigned long)lines,
            bytes && now-lastByte < 3000 ? "RX attivo" : "nessun dato recente");
    }
}
}
