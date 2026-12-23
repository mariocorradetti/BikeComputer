#pragma once
void initEnvironmentSensor();
void updateEnvironmentSensor();
extern bool environmentValid;
extern float humidity, ascentMeters, seaLevelPressure;
void resetBarometerRide();
