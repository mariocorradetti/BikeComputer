#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <math.h>

// Pin del display SPI e del touch I2C.
#define TFT_CS    10
#define TFT_DC    46
#define TFT_RST   -1
#define TFT_MOSI  11
#define TFT_MISO  13
#define TFT_SCLK  12
#define TFT_BL    45

// =======================
// TOUCH PINS
// =======================

#define TOUCH_SDA 16
#define TOUCH_SCL 15
#define TOUCH_RST 18
#define TOUCH_INT 17
#define TOUCH_ADDR 0x38

#define SCREEN_W 240
#define SCREEN_H 320

#define BG_COLOR      0x0841
#define PANEL_COLOR   0x18E3
#define CYAN_COLOR    0x07FF
#define WHITE_COLOR   0xFFFF
#define GRAY_COLOR    0xAD55
#define GREEN_COLOR   0x07E0
#define RED_COLOR     0xF800
#define YELLOW_COLOR  0xFFE0

enum Screen {
    DASHBOARD,
    MAP_SCREEN,
    SETTINGS_SCREEN,
    LOG_SCREEN
};

extern Adafruit_ILI9341 tft;
extern Screen currentScreen;
extern bool rideRunning;
extern bool rideReset;
extern float speedKmh, distanceKm, gpsAltitude, baroAltitude;
extern float temperature, pressure, slope, batteryVoltage, batteryPercent;
extern unsigned long rideTimeMs, lastUpdate, lastTouchTime;
extern bool touchWasPressed;

// Funzioni condivise tra i moduli.
bool readTouch(int &x, int &y);
void formatTime(char *buffer, size_t size);
void drawDashboard();
void drawMap();
void drawSettings();
void drawSpeed();
void drawData();
void resetRide();
void handleTouch(int x, int y);
void updateSimulation();

void drawSensorLog();
