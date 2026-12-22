#include "bike_computer.h"

// Stato condiviso del ciclocomputer. I dati sono ancora simulati.
Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

#define SCREEN_W 240
#define SCREEN_H 320

// =======================
// COLORS
// =======================

#define BG_COLOR      0x0841
#define PANEL_COLOR   0x18E3
#define CYAN_COLOR    0x07FF
#define WHITE_COLOR   0xFFFF
#define GRAY_COLOR    0xAD55
#define GREEN_COLOR   0x07E0
#define RED_COLOR     0xF800
#define YELLOW_COLOR  0xFFE0

// =======================
// SCREEN MANAGEMENT
// =======================

enum Screen {
    DASHBOARD,
    MAP_SCREEN,
    SETTINGS_SCREEN
};

Screen currentScreen = DASHBOARD;

// =======================
// BIKE DATA
// =======================

bool rideRunning = false;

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
