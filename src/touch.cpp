#include "bike_computer.h"
#include "environment_sensor.h"

void changeMapZoom(int delta);
void finishRideRecording();
void renderOfflineMap();
void drawMapZoomControls();

// Lettura del touch e gestione delle azioni dell'utente.
bool readTouch(int &x, int &y)
{
    Wire.beginTransmission(TOUCH_ADDR);
    Wire.write(0x02);

    if (Wire.endTransmission(false) != 0)
        return false;

    if (Wire.requestFrom(TOUCH_ADDR, 5) != 5)
        return false;

    uint8_t points = Wire.read() & 0x0F;

    uint8_t xh = Wire.read();
    uint8_t xl = Wire.read();

    uint8_t yh = Wire.read();
    uint8_t yl = Wire.read();

    if (points == 0)
        return false;

    x = ((xh & 0x0F) << 8) | xl;
    y = ((yh & 0x0F) << 8) | yl;

    x = constrain(x, 0, SCREEN_W - 1);
    y = constrain(y, 0, SCREEN_H - 1);

    return true;
}

void handleTouch(int x, int y)
{
    Serial.printf("Touch X: %d Y: %d\n", x, y);

    // DASHBOARD
    if (currentScreen == DASHBOARD)
    {
        if (y >= 263 && y <= 306)
        {
            // START / STOP
            if (x >= 3 && x <= 78)
            {
                rideRunning = !rideRunning;
                if (rideRunning) rideReset = false;

                lastUpdate = millis();

                if (!rideRunning)
                    speedKmh = 0.0;

                drawDashboard();

                Serial.println(
                    rideRunning ?
                    "Ride started" :
                    "Ride paused"
                );
            }

            // MAP
            else if (x >= 82 && x <= 157)
            {
                currentScreen = MAP_SCREEN;
                drawMap();
            }

            // SETUP
            else if (x >= 161 && x <= 237)
            {
                currentScreen = SETTINGS_SCREEN;
                drawSettings();
            }
        }
    }

    // MAP SCREEN
    else if (currentScreen == MAP_SCREEN)
    {
        if (y >= 270 && y <= 310 && x >= 3 && x <= 91)
        {
            changeMapZoom(x <= 45 ? -1 : 1);
            renderOfflineMap();
            drawMapZoomControls();
        }
        else if (y >= 270 && y <= 310 &&
            x >= 145 && x <= 237)
        {
            currentScreen = DASHBOARD;
            drawDashboard();
        }
    }

    else if (currentScreen == LOG_SCREEN) {
        if (x >= 35 && x <= 205 && y >= 270 && y <= 310) {
            currentScreen = SETTINGS_SCREEN;
            drawSettings();
        }
    }

    // SETTINGS SCREEN
    else if (currentScreen == SETTINGS_SCREEN)
    {
        if (x >= 25 && x <= 215 && y >= 215 && y <= 255) {
            currentScreen = LOG_SCREEN;
            drawSensorLog();
        }
        else if (x >= 25 && x <= 215 && y >= 45 && y <= 77) {
            finishRideRecording();
            currentScreen = DASHBOARD;
            drawDashboard();
        }
        // Reset ride
        if (x >= 25 && x <= 215 &&
            y >= 165 && y <= 205)
        {
            resetRide();

            currentScreen = DASHBOARD;
            drawDashboard();

            Serial.println("Ride reset");
        }

        // Back
        else if (x >= 35 && x <= 205 &&
                 y >= 270 && y <= 310)
        {
            currentScreen = DASHBOARD;
            drawDashboard();
        }
    }
}
