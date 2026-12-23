#include "bike_computer.h"
#include "environment_sensor.h"
#include "storage.h"
// Live GPS state from the main firmware.
bool gpsFresh();
bool gpsHasFix();
int gpsSatellites();
double gpsLatitude();
double gpsLongitude();
float gpsAltitudeValue();
float gpsHdop();

// Disegno delle schermate e formattazione dei dati.
void formatTime(char *buffer, size_t size)
{
    unsigned long seconds = rideTimeMs / 1000;

    unsigned long hours = seconds / 3600;
    unsigned long minutes = (seconds % 3600) / 60;
    unsigned long secs = seconds % 60;

    snprintf(buffer, size, "%02lu:%02lu:%02lu",
             hours, minutes, secs);
}

// =======================
// CENTERED TEXT
// =======================

void drawCenteredText(
    const char *text,
    int centerX,
    int y,
    int size,
    uint16_t color
)
{
    int16_t x1, y1;
    uint16_t w, h;

    tft.setTextSize(size);
    tft.setTextColor(color);

    tft.getTextBounds(text, 0, 0,
                      &x1, &y1, &w, &h);

    tft.setCursor(centerX - w / 2, y);
    tft.print(text);
}

// =======================
// HEADER
// =======================

void drawHeader()
{
    tft.fillRect(0, 0, SCREEN_W, 26, PANEL_COLOR);

    tft.setTextSize(2);
    tft.setTextColor(CYAN_COLOR);
    tft.setCursor(8, 6);
    tft.print("BIKE");

    // Ride status indicator
    tft.fillCircle(
        105, 13, 5,
        rideRunning ? GREEN_COLOR : GRAY_COLOR
    );

    // Battery icon
    tft.drawRect(199, 7, 29, 13, WHITE_COLOR);
    tft.fillRect(228, 11, 3, 5, WHITE_COLOR);

    tft.fillRect(202, 10, 21, 7, GREEN_COLOR);
}

// =======================
// SPEED
// =======================

void drawSpeed()
{
    tft.fillRect(0, 27, 240, 85, BG_COLOR);

    drawCenteredText(
        "SPEED", 120, 29, 2, GRAY_COLOR
    );

    char buffer[12];

    snprintf(buffer, sizeof(buffer),
             "%.1f", speedKmh);

    drawCenteredText(
        buffer, 120, 46, 6, WHITE_COLOR
    );

    drawCenteredText(
        "km/h", 120, 99, 1, CYAN_COLOR
    );
}

// =======================
// DATA PANEL
// =======================

void drawPanel(
    int x, int y,
    const char *label,
    const char *value
)
{
    tft.fillRoundRect(
        x, y, 114, 43, 5, PANEL_COLOR
    );

    tft.setTextSize(1);
    tft.setTextColor(GRAY_COLOR);
    tft.setCursor(x + 6, y + 5);
    tft.print(label);

    tft.setTextSize(2);
    tft.setTextColor(WHITE_COLOR);
    tft.setCursor(x + 6, y + 20);
    tft.print(value);
}

// =======================
// DATA
// =======================

void drawData()
{
    char buffer[24];

    snprintf(buffer, sizeof(buffer),
             "%.2f km", distanceKm);

    drawPanel(3, 113, "DISTANCE", buffer);

    formatTime(buffer, sizeof(buffer));

    drawPanel(123, 113, "TIME", buffer);

    snprintf(buffer, sizeof(buffer),
             "%.0f m", baroAltitude);

    drawPanel(3, 160, "BARO ALT", environmentValid ? buffer : "--");

    snprintf(buffer, sizeof(buffer),
             "%.1f%%", slope);

    drawPanel(123, 160, "SLOPE", buffer);

    if (environmentValid && isfinite(humidity))
        snprintf(buffer, sizeof(buffer), "%.1f%%", humidity);
    else snprintf(buffer, sizeof(buffer), "--");

    drawPanel(3, 207, "HUMIDITY", environmentValid && isfinite(humidity) ? buffer : "--");

    snprintf(buffer, sizeof(buffer),
             "%.1f", pressure);

    drawPanel(123, 207, "PRESS hPa", environmentValid ? buffer : "--");
    tft.fillRect(0, 250, SCREEN_W, 12, BG_COLOR);
    tft.setTextSize(1);
    tft.setTextColor(environmentValid ? CYAN_COLOR : GRAY_COLOR);
    tft.setCursor(5, 252);
    if (environmentValid && isfinite(humidity))
        tft.printf("TEMP %.1f C  UP %.0fm", temperature, ascentMeters);
    else if (environmentValid) tft.printf("UP %.0fm", ascentMeters);
    else tft.print("ENV offline");
}

// =======================
// BUTTON
// =======================

void drawButton(
    int x, int y,
    int w, int h,
    const char *label,
    uint16_t color
)
{
    tft.fillRoundRect(
        x, y, w, h, 5, PANEL_COLOR
    );

    tft.drawRoundRect(
        x, y, w, h, 5, color
    );

    drawCenteredText(
        label, x + w / 2,
        y + (h - 16) / 2,
        2, color
    );
}

// =======================
// DASHBOARD BUTTONS
// =======================

void drawButtons()
{
    drawButton(
        3, 263, 75, 43,
        rideRunning ? "STOP" : "START",
        rideRunning ? RED_COLOR : GREEN_COLOR
    );

    drawButton(
        82, 263, 75, 43,
        "MAP", CYAN_COLOR
    );

    drawButton(
        161, 263, 76, 43,
        "SETUP", CYAN_COLOR
    );
}

// =======================
// DASHBOARD
// =======================

void drawDashboard()
{
    tft.fillScreen(BG_COLOR);

    drawHeader();
    drawSpeed();
    drawData();
    drawButtons();
}

// =======================
// MAP SCREEN
// =======================

void updateGpsMap()
{
    static unsigned long last = 0;
    unsigned long now = millis();
    if (now - last < 500 && last != 0) return;
    last = now;
    tft.fillRect(0, 38, SCREEN_W, 225, BG_COLOR);
    bool fresh = gpsFresh();
    bool fix = gpsHasFix();
    char buf[40];
    drawCenteredText(fix ? "FIX GPS OK" : (fresh ? "RICERCA SATELLITI" : "GPS: NO DATA"),
                     120, 45, 2, fix ? GREEN_COLOR : YELLOW_COLOR);
    drawCenteredText("Satelliti agganciati", 120, 72, 1, GRAY_COLOR);
    if (fresh && gpsSatellites() >= 0)
        snprintf(buf, sizeof(buf), "%d", gpsSatellites());
    else snprintf(buf, sizeof(buf), "--");
    drawCenteredText(buf, 120, 85, 3, WHITE_COLOR);
    drawCenteredText("LATITUDINE", 120, 117, 1, GRAY_COLOR);
    if (fix) snprintf(buf, sizeof(buf), "%.6f", gpsLatitude());
    else snprintf(buf, sizeof(buf), "--");
    drawCenteredText(buf, 120, 130, 2, WHITE_COLOR);
    drawCenteredText("LONGITUDINE", 120, 156, 1, GRAY_COLOR);
    if (fix) snprintf(buf, sizeof(buf), "%.6f", gpsLongitude());
    else snprintf(buf, sizeof(buf), "--");
    drawCenteredText(buf, 120, 169, 2, WHITE_COLOR);
    if (fix && isfinite(gpsAltitudeValue()))
        snprintf(buf, sizeof(buf), "ALT %.1f m", gpsAltitudeValue());
    else snprintf(buf, sizeof(buf), "ALT --");
    drawCenteredText(buf, 120, 200, 1, CYAN_COLOR);
    if (fresh && isfinite(gpsHdop()))
        snprintf(buf, sizeof(buf), "HDOP %.2f", gpsHdop());
    else snprintf(buf, sizeof(buf), "HDOP --");
    drawCenteredText(buf, 120, 218, 1, CYAN_COLOR);
}

void drawMap()
{
    tft.fillScreen(BG_COLOR);

    tft.fillRect(
        0, 0, SCREEN_W, 35, PANEL_COLOR
    );

    drawCenteredText(
        "GPS MAP", 120, 9, 2, CYAN_COLOR
    );

    // GPS diagnostic page: live values are refreshed in updateGpsMap().
    updateGpsMap();

    drawButton(
        35, 270, 170, 40,
        "BACK", CYAN_COLOR
    );
}

// =======================
// SETTINGS SCREEN
// =======================

void drawSettings()
{
    tft.fillScreen(BG_COLOR);

    tft.fillRect(
        0, 0, SCREEN_W, 35, PANEL_COLOR
    );

    drawCenteredText(
        "SETTINGS", 120, 9, 2, CYAN_COLOR
    );

    drawCenteredText(
        "BIKE COMPUTER", 120, 60,
        2, WHITE_COLOR
    );

    drawCenteredText(
        "Version 0.1", 120, 85,
        1, GRAY_COLOR
    );


    drawStorageInfo();

    drawButton(
        25, 165, 190, 40,
        "RESET RIDE", YELLOW_COLOR
    );

    drawButton(
        35, 270, 170, 40,
        "BACK", CYAN_COLOR
    );
}
