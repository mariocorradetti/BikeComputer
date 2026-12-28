#pragma once
void initEnvironmentSensor();
void updateEnvironmentSensor();
extern bool environmentValid;
extern float humidity, ascentMeters, seaLevelPressure;
void resetBarometerRide();

// Estimated equivalent sea-level reference pressure, hPa; NAN until calibrated.
float estimatedQnh();
