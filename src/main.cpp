#include "bike_computer.h"
#include "power_manager.h"
#include "ble_telemetry.h"
#include "storage.h"
#include "gps_diagnostic.h"

// GPS state is owned by this translation unit.
bool gpsFresh() { return BikeGps::fresh(); }
float gpsSpeedKmh() { return BikeGps::speedKmh(); }
bool gpsHasFix() { return BikeGps::hasFix(); }
int gpsSatellites() { return BikeGps::satellites; }
double gpsLatitude() { return BikeGps::lat; }
double gpsLongitude() { return BikeGps::lon; }
float gpsAltitudeValue() { return BikeGps::altitude; }
float gpsHdop() { return BikeGps::hdop; }
int gpsFixQuality() { return BikeGps::fixQuality; }
uint32_t gpsFirstFixMs() { return BikeGps::firstFixSeen ? BikeGps::firstFixMs : UINT32_MAX; }
void updateGpsMap();
void initEnvironmentSensor();
void updateEnvironmentSensor();

// Logo BikeComputer: stesso motivo montagna/bicicletta dell'app Android.
// Coordinate del disegno vettoriale 108x108, scalate sul display 240x320.
#include <PNGdec.h>
#include "bike_logo_png.h"
static PNG bootPng;
// Render the shared PNG into a 200x200 area, using its actual dimensions.
// PNGdec requires a full-width RGB565 scanline buffer.
static int bootPngLine(PNGDRAW *line) {
    const int w = bootPng.getWidth();
    const int h = bootPng.getHeight();
    static uint16_t pixels[512];
    if (w <= 0 || w > 512 || h <= 0) return 0;
    bootPng.getLineAsRGB565(line, pixels, PNG_RGB565_LITTLE_ENDIAN, 0xffffffff);
    const int y0 = line->y * 200 / h;
    const int y1 = (line->y + 1) * 200 / h;
    if (y1 <= y0) return 1;
    for (int x = 0; x < w; ++x) {
        const int x0 = x * 200 / w;
        const int x1 = (x + 1) * 200 / w;
        if (x1 > x0) tft.fillRect(20+x0, 4+y0, x1-x0, y1-y0, pixels[x]);
    }
    return 1;
}
static void showBootSplash() {
    const uint16_t red=0xe126, white=0xffff, black=0x0000;
    tft.fillScreen(black);
    // PNGdec returns PNG_SUCCESS (zero) on success.
    int logoStatus = bootPng.openFLASH((uint8_t*)bikeLogoPng, sizeof(bikeLogoPng), bootPngLine);
    if (logoStatus == PNG_SUCCESS) {
        bootPng.decode(nullptr, 0);
        bootPng.close();
    } else {
        Serial.printf("[LOGO] PNG open failed: %d\n", logoStatus);
    }
    tft.setTextWrap(false);
    tft.setTextSize(3);
    tft.setTextColor(white,black);
    tft.setCursor(3,208); tft.print("BIKE COMPUTER");
    tft.setTextSize(2); tft.setTextColor(red,black);
    tft.setCursor(66,232); tft.print("Vai forte !");
    tft.fillRoundRect(30,252,180,48,9,red);
    tft.setTextColor(white,red); tft.setCursor(78,268); tft.print("ANDIAMO");
}

static void waitForBootTouch()
{
    showBootSplash();
    bool released = false;
    while (true) {
        BikeGps::update(); // Keep UART drained while waiting for ANDIAMO.
        int x, y;
        bool pressed = readTouch(x, y);
        if (!pressed) released = true;
        if (released && pressed && x >= 30 && x <= 210 && y >= 252 && y <= 300) {
            // Do not pass the boot press to the dashboard.
            do { delay(20); } while (readTouch(x, y));
            touchWasPressed = false;
            lastTouchTime = millis();
            return;
        }
        delay(20);
    }
}

// Punto di ingresso Arduino: inizializzazione e ciclo principale.
void setup()
{
    Serial.begin(115200);

    initPowerManager();

    SPI.begin(
        TFT_SCLK,
        TFT_MISO,
        TFT_MOSI,
        TFT_CS
    );

    tft.begin();
    tft.setRotation(0);
    initStorage();
    BikeGps::begin();

    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    initEnvironmentSensor();

    pinMode(TOUCH_RST, OUTPUT);

    digitalWrite(TOUCH_RST, LOW);
    delay(10);

    digitalWrite(TOUCH_RST, HIGH);
    delay(200);

    waitForBootTouch();
    Serial.println("[BLE] Inizializzazione dopo ANDIAMO");
    initBleTelemetry();
    lastUpdate = millis();

    drawDashboard();
    notifyDisplayInteraction();

    Serial.println("Bike Computer v0.1 ready");
}

// =======================
// MAIN LOOP
// =======================

void loop()
{
    handleStorageSerial();
    BikeGps::update();
    if (currentScreen == MAP_SCREEN) updateGpsMap();
    if (currentScreen == LOG_SCREEN) {
        static unsigned long lastLog = 0;
        if (millis() - lastLog >= 1000) { lastLog = millis(); drawSensorLog(); }
    }

    // Diagnostica USB periodica: non dipende dai messaggi di avvio.
    static unsigned long lastDiagnostic = 0;
    unsigned long now = millis();
    if (now - lastDiagnostic >= 5000) {
        lastDiagnostic = now;
        Serial.printf("[BikeComputer] Firmware attivo - uptime: %lu s\n", now / 1000);
    }

    static unsigned long lastStorageDiagnostic = 0;
    if (now - lastStorageDiagnostic >= 15000) {
        lastStorageDiagnostic = now;
        reportStorage();
    }

    int x, y;

    bool pressed = readTouch(x, y);

    // Il tocco di risveglio non deve attivare i pulsanti.
    if (consumeWakeTouch(pressed))
    {
        touchWasPressed = pressed;
        updateSimulation();
        updateStorage();
        updateEnvironmentSensor();
        updateBleTelemetry();
        updatePowerManager();
        delay(20);
        return;
    }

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
    updateStorage();
    updateBleTelemetry();
    updateEnvironmentSensor();
    updatePowerManager();

    delay(20);
}
int gpsVisible() { return BikeGps::gsvFresh() ? BikeGps::visible : -1; }
int gpsMaxSnr() { return BikeGps::maxSnr(); }
int gpsTrackedSnr() { return BikeGps::trackedSnr(); }
uint32_t gpsGgaCount() { return BikeGps::ggaCount; }
uint32_t gpsGsvCount() { return BikeGps::gsvCount; }
uint32_t gpsOverflowCount() { return BikeGps::overflowCount; }

int gpsSatelliteSnr(int prn) { return BikeGps::gsvFresh() && prn>=1 && prn<=32 ? BikeGps::snr[prn] : -1; }

// Copies of the most recently received original NMEA sentences.
void gpsRawSentence(uint8_t kind, char* out, size_t size) {
    if(kind==2) BikeGps::nextGsa(out,size);
    else strlcpy(out, kind==1 ? BikeGps::rawGsv : BikeGps::rawGga, size);
}

int gpsPowerMode() { return BikeGps::powerMode; }
uint32_t gpsFixLossCount() { return BikeGps::fixLossCount; }

// BLE diagnostic counters, defined in the GPS owner's translation unit.
uint32_t gpsChecksumOk() { return BikeGps::checksumOK; }
uint32_t gpsChecksumBad() { return BikeGps::checksumBad; }
uint32_t gpsChecksumMissing() { return BikeGps::checksumMissing; }
uint32_t gpsRxBytes() { return BikeGps::bytes; }
