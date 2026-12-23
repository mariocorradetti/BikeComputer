#include "bike_computer.h"
#include "power_manager.h"
#include "environment_sensor.h"

// Simulazione dei dati e azzeramento della pedalata.
void resetRide()
{
    rideRunning = false;
    rideReset = true;

    rideTimeMs = 0;
    distanceKm = 0.0;
    speedKmh = 0.0;
    slope = 0.0;

    resetBarometerRide();
    if (!environmentValid) baroAltitude = 185.0;
    gpsAltitude = 185.0;

    lastUpdate = millis();
}

// La velocita e la distanza sono ancora simulate; il barometro prevale
// sui valori ambientali simulati quando il sensore e disponibile.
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
        if (!environmentValid) slope = 3.5 * sin(seconds / 20.0);

        // Simulated altitude
        float distanceMeters =
            speedKmh * elapsed / 3600.0;

        if (!environmentValid) baroAltitude += distanceMeters * slope / 100.0;

        gpsAltitude = baroAltitude;

        // Simulated temperature
        if (!environmentValid) temperature = 22.5 + 0.5 * sin(seconds / 60.0);

        // Simulated atmospheric pressure
        if (!environmentValid) pressure = 1013.2 - (baroAltitude - 185.0) * 0.12;
    }

    if (isDisplayOn() && currentScreen == DASHBOARD)
    {
        drawSpeed();
        drawData();
    }
}
