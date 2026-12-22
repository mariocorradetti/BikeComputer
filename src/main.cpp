#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <math.h>

// =======================
// DISPLAY PINS
// =======================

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

// =======================
// DISPLAY
// =======================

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

// =======================
// TOUCH READING
// =======================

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

// =======================
// FORMAT TIME
// =======================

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

    drawPanel(3, 160, "ALTITUDE", buffer);

    snprintf(buffer, sizeof(buffer),
             "%.1f%%", slope);

    drawPanel(123, 160, "SLOPE", buffer);

    snprintf(buffer, sizeof(buffer),
             "%.1f C", temperature);

    drawPanel(3, 207, "TEMP", buffer);

    snprintf(buffer, sizeof(buffer),
             "%.1f", pressure);

    drawPanel(123, 207, "PRESS hPa", buffer);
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

void drawMap()
{
    tft.fillScreen(BG_COLOR);

    tft.fillRect(
        0, 0, SCREEN_W, 35, PANEL_COLOR
    );

    drawCenteredText(
        "GPS MAP", 120, 9, 2, CYAN_COLOR
    );

    // Placeholder map area
    tft.drawRect(
        5, 42, 230, 215, GRAY_COLOR
    );

    // Grid
    for (int x = 25; x < 235; x += 25)
    {
        tft.drawFastVLine(
            x, 43, 213, PANEL_COLOR
        );
    }

    for (int y = 67; y < 257; y += 25)
    {
        tft.drawFastHLine(
            6, y, 228, PANEL_COLOR
        );
    }

    // Simulated position
    tft.fillCircle(
        120, 145, 7, CYAN_COLOR
    );

    tft.drawCircle(
        120, 145, 12, WHITE_COLOR
    );

    drawCenteredText(
        "GPS SIMULATED", 120, 215,
        1, GRAY_COLOR
    );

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

    drawCenteredText(
        "Simulation mode", 120, 120,
        2, GREEN_COLOR
    );

    drawButton(
        25, 165, 190, 40,
        "RESET RIDE", YELLOW_COLOR
    );

    drawButton(
        35, 270, 170, 40,
        "BACK", CYAN_COLOR
    );
}

// =======================
// RESET RIDE
// =======================

void resetRide()
{
    rideRunning = false;

    rideTimeMs = 0;
    distanceKm = 0.0;
    speedKmh = 0.0;
    slope = 0.0;

    baroAltitude = 185.0;
    gpsAltitude = 185.0;

    lastUpdate = millis();
}

// =======================
// TOUCH ACTIONS
// =======================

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
        if (y >= 270 && y <= 310 &&
            x >= 35 && x <= 205)
        {
            currentScreen = DASHBOARD;
            drawDashboard();
        }
    }

    // SETTINGS SCREEN
    else if (currentScreen == SETTINGS_SCREEN)
    {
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

// =======================
// SIMULATED DATA
// =======================

void updateSimulation()
{
    unsigned long now = millis();

    if (now - lastUpdate < 1000)
        return;

    unsigned long elapsed = now - lastUpdate;

    lastUpdate = now;

    if (rideRunning)
    {
        rideTimeMs += elapsed;

        float seconds = rideTimeMs / 1000.0;

        // Simulated speed: approximately 18-30 km/h
        speedKmh = 24.0 + 6.0 * sin(seconds / 10.0);

        // Distance in km
        distanceKm += speedKmh * elapsed / 3600000.0;

        // Simulated slope
        slope = 3.5 * sin(seconds / 20.0);

        // Simulated altitude
        float distanceMeters =
            speedKmh * elapsed / 3600.0;

        baroAltitude += distanceMeters * slope / 100.0;

        gpsAltitude = baroAltitude;

        // Simulated temperature
        temperature = 22.5 + 0.5 * sin(seconds / 60.0);

        // Simulated atmospheric pressure
        pressure = 1013.2 - (baroAltitude - 185.0) * 0.12;
    }

    if (currentScreen == DASHBOARD)
    {
        drawSpeed();
        drawData();
    }
}

// =======================
// SETUP
// =======================

void setup()
{
    Serial.begin(115200);

    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);

    SPI.begin(
        TFT_SCLK,
        TFT_MISO,
        TFT_MOSI,
        TFT_CS
    );

    tft.begin();
    tft.setRotation(0);

    Wire.begin(TOUCH_SDA, TOUCH_SCL);

    pinMode(TOUCH_RST, OUTPUT);

    digitalWrite(TOUCH_RST, LOW);
    delay(10);

    digitalWrite(TOUCH_RST, HIGH);
    delay(200);

    lastUpdate = millis();

    drawDashboard();

    Serial.println("Bike Computer v0.1 ready");
}

// =======================
// MAIN LOOP
// =======================

void loop()
{
    int x, y;

    bool pressed = readTouch(x, y);

    // One action per touch
    if (pressed && !touchWasPressed)
    {
        if (millis() - lastTouchTime > 200)
        {
            lastTouchTime = millis();

            handleTouch(x, y);
        }
    }

    touchWasPressed = pressed;

    updateSimulation();

    delay(20);
}