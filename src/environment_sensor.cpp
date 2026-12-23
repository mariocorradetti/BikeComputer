#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME280.h>

namespace {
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
        sensor = Sensor::None;
        sensorAddress = 0;
        return;
    }
    Serial.printf("[ENV] T=%.2f C  P=%.2f hPa", temperature, pressure);
    if (sensor == Sensor::BME280) Serial.printf("  RH=%.1f %%", bme.readHumidity());
    Serial.println();
}
