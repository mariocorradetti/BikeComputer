#include "bike_computer.h"
#include "environment_sensor.h"
#include "weather.h"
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

    drawPanel(3, 160, "ALT GPS+BARO", environmentValid ? buffer : "--");

    snprintf(buffer, sizeof(buffer),
             "%.1f%%", slope);

    drawPanel(123, 160, "SLOPE", buffer);

    if (environmentValid && isfinite(humidity))
        snprintf(buffer, sizeof(buffer), "%.1f%%", humidity);
    else snprintf(buffer, sizeof(buffer), "--");

    drawPanel(3, 207, "HUMIDITY", environmentValid && isfinite(humidity) ? buffer : "--");

    snprintf(buffer, sizeof(buffer), "%.1f C", temperature);
    drawPanel(123, 207, "TEMP", environmentValid ? buffer : "--");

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

void renderOfflineMap();
int getMapZoom();
void drawMapZoomControls();
void updateGpsMap()
{
    static unsigned long last = 0;
    unsigned long now = millis();
    if (last && now - last < 3000) return;
    last = now;
    renderOfflineMap();
    drawMapZoomControls();
}

void drawMapZoomControls() {
    drawButton(3, 270, 42, 40, "-", CYAN_COLOR);
    drawButton(49, 270, 42, 40, "+", CYAN_COLOR);
    tft.fillRect(95, 270, 44, 40, PANEL_COLOR);
    char label[8]; snprintf(label, sizeof(label), "Z%d", getMapZoom());
    drawCenteredText(label, 117, 283, 2, WHITE_COLOR);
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

    drawButton(145, 270, 92, 40, "BACK", CYAN_COLOR);
    drawMapZoomControls();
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
    drawButton(25, 45, 190, 32, "END RIDE", RED_COLOR);

    drawButton(25, 215, 190, 40, "SENSOR LOG", CYAN_COLOR);

    drawButton(
        25, 165, 190, 40,
        "RESET RIDE", YELLOW_COLOR
    );

    drawButton(
        35, 270, 170, 40,
        "BACK", CYAN_COLOR
    );
}

 // Live diagnostic page. Pressure is station pressure, not sea-level pressure.
 void drawSensorLog() {
    tft.fillScreen(BG_COLOR);
    tft.fillRect(0, 0, SCREEN_W, 35, PANEL_COLOR);
    drawCenteredText("SENSOR LOG", 120, 9, 2, CYAN_COLOR);
    tft.setTextSize(2);
    tft.setTextColor(WHITE_COLOR, BG_COLOR);
    tft.setCursor(8, 48); tft.printf("T: %.1f C", temperature);
    tft.setCursor(8, 72); tft.printf("RH: %.1f %%", humidity);
    tft.setCursor(8, 96); tft.printf("P: %.1f hPa", pressure);
    tft.setCursor(8, 120); tft.printf("GPS: %.0f m", gpsHasFix() ? gpsAltitudeValue() : NAN);
    tft.setCursor(8, 144); tft.printf("ALT: %.0f m", environmentValid ? baroAltitude : NAN);
    tft.setCursor(8, 168); tft.printf("HDOP: %.1f", gpsHdop());
    tft.setCursor(8, 192); tft.printf("P0: %.2f hPa", seaLevelPressure);
    tft.setCursor(8, 216); tft.printf("ENV: %s", environmentValid ? "OK" : "ERROR");
    drawButton(35, 270, 170, 40, "BACK", CYAN_COLOR);
 }
