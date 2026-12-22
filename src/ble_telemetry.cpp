#include "ble_telemetry.h"
#include "bike_computer.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// UUID condivisi con l'app Android.
static const char* SERVICE_UUID = "7e8a0001-6f43-4b9e-9f62-4b696b65434f";
static const char* DATA_UUID = "7e8a0002-6f43-4b9e-9f62-4b696b65434f";
static BLECharacteristic* telemetry = nullptr;
static volatile bool connected = false;
static unsigned long lastSent = 0;

class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer*) override { connected = true; }
    void onDisconnect(BLEServer* server) override {
        connected = false;
        server->startAdvertising();
    }
};

void initBleTelemetry() {
    BLEDevice::init("BikeComputer");
    BLEServer* server = BLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());
    BLEService* service = server->createService(SERVICE_UUID);
    telemetry = service->createCharacteristic(DATA_UUID,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
    telemetry->addDescriptor(new BLE2902());
    service->start();
    BLEAdvertising* advertising = BLEDevice::getAdvertising();
    advertising->addServiceUUID(SERVICE_UUID);
    advertising->setScanResponse(true);
    advertising->start();
    Serial.println("BLE BikeComputer pronto");
}

// 20 byte little endian: velocita (km/h), distanza (km), tempo (ms),
// quota (m), pendenza (%). Tutti float a 32 bit tranne il tempo uint32.
// Invio a 1 Hz anche quando il display e in standby.
void updateBleTelemetry() {
    if (!connected || !telemetry) return;
    unsigned long now = millis();
    if (now - lastSent < 1000) return;
    lastSent = now;
    struct __attribute__((packed)) Packet {
        float speed;
        float distance;
        uint32_t timeMs;
        float altitude;
        float grade;
    } packet = {speedKmh, distanceKm, (uint32_t)rideTimeMs, gpsAltitude, slope};
    static_assert(sizeof(Packet) == 20, "Dimensione pacchetto BLE");
    telemetry->setValue((uint8_t*)&packet, sizeof(packet));
    telemetry->notify();
}
