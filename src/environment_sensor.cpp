#include <Arduino.h>
#include "bike_computer.h"
#include "environment_sensor.h"
#include "weather.h"
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME280.h>

// GPS accessors are defined in main.cpp (global namespace).
extern bool gpsHasFix();
extern float gpsAltitudeValue(), gpsHdop();

bool environmentValid = false;
float humidity = NAN, ascentMeters = 0, seaLevelPressure = 1013.25f;
namespace {
float altitudeFiltered = NAN, ascentAnchor = NAN, gradeAnchor = NAN, gradeDistance = 0;
float altitudeOffset = NAN;
unsigned long lastCorrection = 0;
unsigned long lastSaved = 0;
float savedOffset = NAN;
Preferences altitudePrefs;
bool prefsReady = false;
float lastGpsAltitude = NAN;
// HDOP is a horizontal-quality proxy, not a vertical accuracy estimate.
float gpsWeight(float hdop) {
    if (!isfinite(hdop) || hdop <= 0) return 0.1f;
    return fmaxf(0.1f, fminf(1.0f, 1.5f / hdop));
}
bool wasRunning = false;
void invalidateEnvironment() {
    environmentValid = false;
    humidity = NAN;
    altitudeFiltered = ascentAnchor = gradeAnchor = NAN;
    wasRunning = false;
}
// Quota barometrica in metri da pressione in hPa, atmosfera standard.
// Il riferimento fisso non e una calibrazione meteo: potra essere rivisto con il GPS.
float altitudeFromPressure(float p) {
    return 44330.0f * (1.0f - powf(p / seaLevelPressure, 0.19029495f));
}
// Filtro esponenziale (alpha 0,25); quota e pendenza restano stime.
// Il dislivello cresce per incrementi >= 3 m; la pendenza usa almeno 10 m di percorso.
void updateBarometer(float p) {
    float altitude = altitudeFromPressure(p);
    if (!isfinite(altitude)) return;
    if (!isfinite(altitudeFiltered)) altitudeFiltered = altitude;
    else altitudeFiltered += 0.25f * (altitude - altitudeFiltered);
    // GPS absolute reference, barometer for short-term changes.
    float gpsH = gpsAltitudeValue(), hdop = gpsHdop();
    lastGpsAltitude = gpsHasFix() && isfinite(gpsH) ? gpsH : NAN;
    unsigned long now = millis();
    if (gpsHasFix() && isfinite(gpsH) && gpsH > -500 && gpsH < 9000 &&
        true) {
        float target = gpsH - altitudeFiltered;
        if (!isfinite(altitudeOffset)) altitudeOffset = target;
        else {
            float dt = lastCorrection ? fminf((now - lastCorrection) / 1000.0f, 5.0f) : 1.0f;
            altitudeOffset += (1.0f - expf(-dt * gpsWeight(hdop) / 120.0f)) * (target - altitudeOffset);
        }
        lastCorrection = now;
        // Limit flash wear: save only meaningful changes, at most every 5 min.
        if (prefsReady && (!isfinite(savedOffset) ||
            (now - lastSaved >= 300000 && fabsf(altitudeOffset - savedOffset) >= 1.0f))) {
            if (altitudePrefs.putFloat("offset", altitudeOffset) == sizeof(float)) {
                savedOffset = altitudeOffset;
                lastSaved = now;
            }
        }
    } else lastCorrection = 0;
    baroAltitude = altitudeFiltered + (isfinite(altitudeOffset) ? altitudeOffset : 0.0f);
    Serial.printf("[ALT] GPS=%.1f baro=%.1f offset=%.1f final=%.1f HDOP=%.2f calibrated=%d\n",
                  gpsHasFix() ? gpsH : NAN, altitudeFiltered, altitudeOffset, baroAltitude,
                  hdop, isfinite(altitudeOffset));
    if (!rideRunning) {
        wasRunning = false;
        slope = 0;
        return;
    }
    if (!wasRunning) {
        ascentAnchor = gradeAnchor = altitudeFiltered;
        gradeDistance = distanceKm;
        wasRunning = true;
        slope = 0;
    }
    float dh = altitudeFiltered - ascentAnchor;
    if (dh >= 3.0f) { ascentMeters += dh; ascentAnchor = altitudeFiltered; }
    else if (dh <= -3.0f) ascentAnchor = altitudeFiltered;
    float dx = (distanceKm - gradeDistance) * 1000.0f;
    if (dx >= 10.0f) {
        slope = 100.0f * (altitudeFiltered - gradeAnchor) / dx;
        gradeAnchor = altitudeFiltered;
        gradeDistance = distanceKm;
    } else if (dx < 0) { gradeAnchor = altitudeFiltered; gradeDistance = distanceKm; slope = 0; }
}

Adafruit_BMP280 bmp;
Adafruit_BME280 bme;
enum class Sensor { None, BMP280, BME280 };
Sensor sensor = Sensor::None;
uint8_t sensorAddress = 0;
unsigned long lastRead = 0;

int readChipId(uint8_t address)
{
    Wire.beginTransmission(address);
    Wire.write(0xD0);
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(address, (uint8_t)1) != 1) return -1;
    return Wire.read();
}

// Identifica il chip tramite ID, non solo tramite indirizzo I2C.
void detectSensor()
{
    const uint8_t addresses[] = {0x76, 0x77};
    for (uint8_t address : addresses) {
        int id = readChipId(address);
        if (id == 0x58 && bmp.begin(address, 0x58)) {
            bmp.setSampling(Adafruit_BMP280::MODE_NORMAL, Adafruit_BMP280::SAMPLING_X2,
                            Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_OFF,
                            Adafruit_BMP280::STANDBY_MS_500);
            sensorAddress = address;
            sensor = Sensor::BMP280;
            Serial.printf("[ENV] BMP280 trovato a 0x%02X\n", address);
            return;
        }
        if (id == 0x60 && bme.begin(address, &Wire)) {
            bme.setSampling(Adafruit_BME280::MODE_NORMAL, Adafruit_BME280::SAMPLING_X2,
                            Adafruit_BME280::SAMPLING_X16, Adafruit_BME280::SAMPLING_X1,
                            Adafruit_BME280::FILTER_OFF, Adafruit_BME280::STANDBY_MS_500);
            sensorAddress = address;
            sensor = Sensor::BME280;
            Serial.printf("[ENV] BME280 trovato a 0x%02X\n", address);
            return;
        }
    }
    // Retry later if the sensor is disconnected.
}
}

void initEnvironmentSensor()
{
    seaLevelPressure = 1013.25f;
    prefsReady = altitudePrefs.begin("altitude", false);
    if (prefsReady && altitudePrefs.isKey("offset")) {
        float v = altitudePrefs.getFloat("offset", NAN);
        if (isfinite(v) && fabsf(v) < 3000.0f) altitudeOffset = savedOffset = v;
    }
    detectSensor();
    lastRead = millis();
}

void updateEnvironmentSensor()
{
    unsigned long now = millis();
    if (now - lastRead < 1000) return;
    lastRead = now;
    if (sensor == Sensor::None) {
        detectSensor();
        return;
    }
    // Raw register diagnostics: status, configuration and ADC data.
    uint8_t raw[12] = {};
    Wire.beginTransmission(sensorAddress);
    Wire.write(0xF3);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(sensorAddress, (uint8_t)12) != 12) {
        Serial.println("[ENV] I2C read failed; retry initialization");
        invalidateEnvironment();
        sensor = Sensor::None;
        sensorAddress = 0;
        return;
    }
    for (int i = 0; i < 12; ++i) raw[i] = Wire.read();
    // A disconnected or reset sensor can still return plausible compensated
    // values. Reject disabled ADC channels and the reset configuration.
    const uint32_t adcP = ((uint32_t)raw[4] << 16) | ((uint32_t)raw[5] << 8) | raw[6];
    const uint32_t adcT = ((uint32_t)raw[7] << 16) | ((uint32_t)raw[8] << 8) | raw[9];
    const bool normalMode = (raw[1] & 0x03) == 0x03;
    const bool channelsEnabled = (raw[1] & 0xE0) && (raw[1] & 0x1C);
    if (!normalMode || !channelsEnabled || adcP == 0x800000 || adcT == 0x800000) {
        Serial.printf("[ENV] Invalid/reset sensor (ctrl_meas=%02X); retry initialization\n", raw[1]);
        invalidateEnvironment();
        sensor = Sensor::None;
        sensorAddress = 0;
        return;
    }
    Serial.printf("[ENV RAW] status=%02X ctrl_meas=%02X config=%02X ADC P=%02X%02X%02X T=%02X%02X%02X\n",
                  raw[0], raw[1], raw[2], raw[4], raw[5], raw[6], raw[7], raw[8], raw[9]);
    float temperature = sensor == Sensor::BMP280 ? bmp.readTemperature() : bme.readTemperature();
    float pressure = (sensor == Sensor::BMP280 ? bmp.readPressure() : bme.readPressure()) / 100.0f;
    if (!isfinite(temperature) || !isfinite(pressure) || pressure <= 0) {
        Serial.println("[ENV] Invalid reading; retry initialization");
        invalidateEnvironment();
        sensor = Sensor::None;
        sensorAddress = 0;
        return;
    }
    ::temperature = temperature;
    ::pressure = pressure;
    humidity = sensor == Sensor::BME280 ? bme.readHumidity() : NAN;
    environmentValid = true;
    updateBarometer(pressure);
    updateWeather();
    Serial.printf("[ENV] T=%.2f C  P=%.2f hPa", temperature, pressure);
    if (sensor == Sensor::BME280) Serial.printf("  RH=%.1f %%", humidity);
    Serial.println();
}

void resetBarometerRide() {
    ascentMeters = 0;
    wasRunning = false;
    slope = 0;
}

// Diagnostic snapshot for BLE; values are metres, NAN means unavailable.
void altitudeDiagnostics(float& gps, float& baro, float& offset, float& result, uint32_t& flags) {
    gps = environmentValid && gpsHasFix() ? lastGpsAltitude : NAN;
    baro = environmentValid ? altitudeFiltered : NAN;
    offset = altitudeOffset;
    result = environmentValid ? baroAltitude : NAN;
    flags = (environmentValid ? 1UL : 0UL) | (isfinite(altitudeOffset) ? 2UL : 0UL) |
            (isfinite(gps) ? 4UL : 0UL);
}

// Equivalent QNH of the filtered barometric altitude and current GPS correction.
// This is an estimate, not an independent meteorological measurement.
float estimatedQnh() {
    if (!environmentValid || !isfinite(altitudeFiltered) || !isfinite(altitudeOffset)) return NAN;
    float a=1.0f-altitudeFiltered/44330.0f;
    float b=1.0f-(altitudeFiltered+altitudeOffset)/44330.0f;
    if (a<=0 || b<=0) return NAN;
    return seaLevelPressure*powf(a/b,5.255f);
}
