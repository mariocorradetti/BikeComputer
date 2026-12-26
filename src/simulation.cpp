#include "bike_computer.h"
#include "power_manager.h"
#include "environment_sensor.h"

// Kept under the original function name for compatibility with the main loop.
// Speed is GNSS RMC speed over ground, not a simulated value.
extern float gpsSpeedKmh();

void resetRide()
{
    rideRunning = false;
    rideReset = true;
    rideTimeMs = 0;
    distanceKm = 0.0f;
    speedKmh = 0.0f;
    slope = 0.0f;
    resetBarometerRide();
    gpsAltitude = 185.0f;
    lastUpdate = millis();
}

void updateSimulation()
{
    unsigned long now = millis();
    if (now - lastUpdate < 1000) return;
    unsigned long elapsed = now - lastUpdate;
    lastUpdate = now;

    if (rideRunning) {
        rideTimeMs += elapsed;
        float measured = gpsSpeedKmh();
        // Reject stale/invalid fixes and suppress low-speed stationary noise.
        // Never bridge a fix loss with a position jump.
        speedKmh = isfinite(measured) && measured >= 1.5f ? measured : 0.0f;
        // A long main-loop stall must not create fictitious distance.
        if (elapsed <= 2500)
            distanceKm += speedKmh * elapsed / 3600000.0f;
    } else {
        speedKmh = 0.0f;
    }
    // Preserve the barometric altitude and grade computed by the sensor module.
    if (environmentValid) gpsAltitude = baroAltitude;

    if (isDisplayOn() && currentScreen == DASHBOARD) {
        drawSpeed();
        drawData();
    }
}
