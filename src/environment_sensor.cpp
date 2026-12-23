#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME280.h>

namespace {
Adafruit_BMP280 bmp;
Adafruit_BME280 bme;
enum class Sensor { None, BMP280, BME280 };
Sensor sensor = Sensor::None;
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
        if (id == 0x58 && bmp.begin(address, 0x58, &Wire)) {
            sensor = Sensor::BMP280;
            Serial.printf("[ENV] BMP280 trovato a 0x%02X\n", address);
            return;
        }
        if (id == 0x60 && bme.begin(address, &Wire)) {
            sensor = Sensor::BME280;
            Serial.printf("[ENV] BME280 trovato a 0x%02X\n", address);
            return;
        }
    }
    Serial.println("[ENV] Sensore non trovato (attesi BMP280/BME280 a 0x76 o 0x77)");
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
    float temperature = sensor == Sensor::BMP280 ? bmp.readTemperature() : bme.readTemperature();
    float pressure = (sensor == Sensor::BMP280 ? bmp.readPressure() : bme.readPressure()) / 100.0f;
    if (!isfinite(temperature) || !isfinite(pressure) || pressure <= 0) {
        Serial.println("[ENV] Lettura non valida");
        return;
    }
    Serial.printf("[ENV] T=%.2f C  P=%.2f hPa", temperature, pressure);
    if (sensor == Sensor::BME280) Serial.printf("  RH=%.1f %%", bme.readHumidity());
    Serial.println();
}
