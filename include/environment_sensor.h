#pragma once
void initEnvironmentSensor();
void updateEnvironmentSensor();
extern bool environmentValid;
extern float humidity, ascentMeters, seaLevelPressure;
void adjustBarometer(float deltaHpa);
void resetBarometerRide();
