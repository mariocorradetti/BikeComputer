#include "bike_computer.h"
#include "power_manager.h"
#include "ble_telemetry.h"
#include "storage.h"

void initEnvironmentSensor();
void updateEnvironmentSensor();

// Original sport-inspired boot mark; drawn directly on the TFT (no image assets).
static void showBootSplash()
{
    tft.fillScreen(0x0000);
    const uint16_t accent = 0x07FF;
    // Two forward-leaning chevrons, like a stylized racing emblem.
    tft.fillTriangle(56, 122, 91, 73, 113, 73, accent);
    tft.fillTriangle(56, 122, 113, 73, 79, 122, accent);
    tft.fillTriangle(93, 122, 128, 73, 150, 73, accent);
    tft.fillTriangle(93, 122, 150, 73, 116, 122, accent);
    tft.setTextWrap(false);
    tft.setTextSize(3);
    tft.setTextColor(0xFFFF, 0x0000);
    tft.setCursor(30, 150);
    tft.print("BIKE COMPUTER");
    tft.setTextSize(2);
    tft.setTextColor(accent, 0x0000);
    tft.setCursor(66, 202);
    tft.print("Vai forte !");
    delay(1800);
}

// Punto di ingresso Arduino: inizializzazione e ciclo principale.
void setup()
{
    Serial.begin(115200);

    initPowerManager();
    initBleTelemetry();

    SPI.begin(
        TFT_SCLK,
        TFT_MISO,
        TFT_MOSI,
        TFT_CS
    );

    tft.begin();
    tft.setRotation(0);
    showBootSplash();
    initStorage();

    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    initEnvironmentSensor();

    pinMode(TOUCH_RST, OUTPUT);

    digitalWrite(TOUCH_RST, LOW);
    delay(10);

    digitalWrite(TOUCH_RST, HIGH);
    delay(200);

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