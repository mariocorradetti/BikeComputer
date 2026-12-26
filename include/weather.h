#pragma once
extern float weatherSeaPressure, weatherTrend3h, weatherDewPoint;
extern int weatherStatus; // 0 unavailable, 1 stable, 2 falling, 3 rising
extern float weatherTrendCurrent;
extern int weatherTrendMinutes;
void updateWeather();
