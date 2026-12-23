#include "ble_telemetry.h"
#include "bike_computer.h"
#include "environment_sensor.h"
#include <BLE.h>

// UUID invariati: compatibilita con l'app Android.
static const BLEUUID SERVICE_UUID("7e8a0001-6f43-4b9e-9f62-4b696b65434f");
static const BLEUUID DATA_UUID("7e8a0002-6f43-4b9e-9f62-4b696b65434f");
static BLECharacteristic telemetry;
static BLECharacteristic environmentTelemetry;
static unsigned long lastSent = 0;

void initBleTelemetry() {
    BTStatus status = BLE.begin("BikeComputer");
    if (!status) {
        Serial.printf("Errore inizializzazione BLE: %s\n", status.toString());
        return;
    }
    BLEServer server = BLE.createServer();
    if (!server) {
        Serial.println("Errore creazione server BLE");
        return;
    }
    BLEService service = server.createService(SERVICE_UUID);
    if (!service) {
        Serial.println("Errore creazione servizio BLE");
        return;
    }
    telemetry = service.createCharacteristic(DATA_UUID,
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    if (!telemetry) {
        Serial.println("Errore creazione caratteristica BLE");
        return;
    }
    environmentTelemetry = service.createCharacteristic(
        BLEUUID("7e8a0003-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    // Il descrittore CCCD viene creato automaticamente dalla libreria.
    server.advertiseOnDisconnect(true);
    status = server.start();
    if (!status) {
        Serial.printf("Errore avvio server BLE: %s\n", status.toString());
        return;
    }
    BLEAdvertising advertising = BLE.getAdvertising();
    advertising.addServiceUUID(SERVICE_UUID);
    advertising.setScanResponse(true);
    status = advertising.start();
    if (!status) {
        Serial.printf("Errore advertising BLE: %s\n", status.toString());
        return;
    }
    Serial.println("BLE BikeComputer pronto");
}

// 20 byte little endian: velocita (km/h), distanza (km), tempo e stato,
// quota (m), pendenza (%). Tutti float a 32 bit tranne il tempo uint32.
// Tempo: bit 0..29 = ms, bit 30 = running, bit 31 = reset.
// Invio a 1 Hz anche quando il display e in standby.
void updateBleTelemetry() {
    if (!telemetry) return;
    unsigned long now = millis();
    if (now - lastSent < 1000) return;
    lastSent = now;
    struct __attribute__((packed)) Packet {
        float speed;
        float distance;
        uint32_t timeMs;
        float altitude;
        float grade;
    } packet = {speedKmh, distanceKm,
        ((uint32_t)rideTimeMs & 0x3FFFFFFFUL) | (rideRunning ? 0x40000000UL : 0UL) | (rideReset ? 0x80000000UL : 0UL),
        gpsAltitude, slope};
    static_assert(sizeof(Packet) == 20, "Dimensione pacchetto BLE");
    telemetry.setValue((const uint8_t*)&packet, sizeof(packet));
    if (telemetry.getSubscribedCount() > 0) telemetry.notify();
    if (environmentTelemetry && environmentTelemetry.getSubscribedCount() > 0) {
        // 20 bytes: flags, temperature C, pressure hPa, RH %, ascent m.
        struct __attribute__((packed)) EnvPacket {
            uint32_t flags;
            float temperatureC, pressureHpa, humidityPct, ascentM;
        } env = {environmentValid ? 1UL : 0UL, temperature, pressure, humidity, ascentMeters};
        static_assert(sizeof(EnvPacket) == 20, "Environmental BLE packet");
        environmentTelemetry.setValue((const uint8_t*)&env, sizeof(env));
        environmentTelemetry.notify();
    }
}
