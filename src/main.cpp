#include "bike_computer.h"

// Punto di ingresso Arduino: inizializzazione e ciclo principale.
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