#include "bike_computer.h"
#include "power_manager.h"

// Stato privato del gestore energetico.
static bool displayOn = true;
static bool ignoreTouchUntilRelease = false;
static unsigned long lastActivity = 0;

void initPowerManager()
{
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);
    displayOn = true;
    ignoreTouchUntilRelease = false;
    lastActivity = millis();
}

bool isDisplayOn()
{
    return displayOn;
}

void notifyDisplayInteraction()
{
    lastActivity = millis();
}

void updatePowerManager()
{
    // La sottrazione unsigned gestisce anche il rollover di millis().
    if (displayOn && millis() - lastActivity >= DISPLAY_IDLE_TIMEOUT_MS)
    {
        digitalWrite(TFT_BL, LOW);
        displayOn = false;
        ignoreTouchUntilRelease = true;
        Serial.println("Display standby");
    }
}

bool consumeWakeTouch(bool pressed)
{
    // Il primo tocco riaccende lo schermo senza premere pulsanti.
    if (!displayOn)
    {
        if (pressed)
        {
            digitalWrite(TFT_BL, HIGH);
            displayOn = true;
            lastActivity = millis();
            ignoreTouchUntilRelease = true;
            Serial.println("Display wake");
        }
        return true;
    }

    // Attendere il rilascio prima di accettare un nuovo comando.
    if (ignoreTouchUntilRelease)
    {
        if (!pressed)
            ignoreTouchUntilRelease = false;
        return true;
    }

    if (pressed)
        notifyDisplayInteraction();
    return false;
}
