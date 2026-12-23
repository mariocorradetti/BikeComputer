#include "bike_computer.h"

// Stato condiviso del ciclocomputer. I dati sono ancora simulati.
Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

Screen currentScreen = DASHBOARD;

// =======================
// BIKE DATA
// =======================

bool rideRunning = false;
// Reset resta visibile via BLE fino al prossimo avvio.
bool rideReset = false;

float speedKmh = 0.0;
float distanceKm = 0.0;

float gpsAltitude = 185.0;
float baroAltitude = 185.0;

float temperature = 22.5;
float pressure = 1013.2;
float slope = 0.0;

float batteryVoltage = 3.95;
float batteryPercent = 85.0;

// =======================
// TIME MANAGEMENT
// =======================

unsigned long rideTimeMs = 0;
unsigned long lastUpdate = 0;

unsigned long lastTouchTime = 0;

bool touchWasPressed = false;
