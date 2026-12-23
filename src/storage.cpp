#include "storage.h"
#include "bike_computer.h"
#include "environment_sensor.h"
#include <LittleFS.h>
#include <SD.h>
#include <FS.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

static bool flashReady = false, sdReady = false;
static fs::FS* activeFS = nullptr;
static File logFile;
static bool wasRunning = false;
static String sessionPath;
static unsigned long lastSample = 0;
static uint32_t sequence = 0;

const char* storageName() {
    return sdReady ? "SD" : flashReady ? "FLASH" : "NONE";
}

static void reportPartitions() {
    Serial.println("[PART] Partition table (offset, size in bytes)");
    esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY,
        ESP_PARTITION_SUBTYPE_ANY, nullptr);
    while (it != nullptr) {
        const esp_partition_t* p = esp_partition_get(it);
        if (p) Serial.printf("[PART] %s type=0x%02x subtype=0x%02x offset=0x%08lx size=%lu\n",
            p->label, (unsigned)p->type, (unsigned)p->subtype,
            (unsigned long)p->address, (unsigned long)p->size);
        it = esp_partition_next(it);
    }
    const esp_partition_t* fs = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
    if (fs) Serial.printf("[PART] LittleFS default partition 'spiffs': %lu bytes\n", (unsigned long)fs->size);
    else Serial.println("[PART] No default 'spiffs' data partition found");
}

void reportStorage() {
    Serial.printf("[MEM] Flash %lu bytes; sketch %lu bytes; free sketch space %lu bytes\n",
        ESP.getFlashChipSize(), ESP.getSketchSize(), ESP.getFreeSketchSpace());
    Serial.printf("[MEM] Heap %lu/%lu free; PSRAM %lu/%lu free\n",
        ESP.getFreeHeap(), ESP.getHeapSize(), ESP.getFreePsram(), ESP.getPsramSize());
    const esp_partition_t* p = esp_ota_get_running_partition();
    if (p) Serial.printf("[MEM] Running partition %s: %lu bytes\n", p->label, p->size);
    if (flashReady) Serial.printf("[MEM] LittleFS used %lu / %lu bytes\n",
        (unsigned long)LittleFS.usedBytes(), (unsigned long)LittleFS.totalBytes());
    if (sdReady) Serial.printf("[MEM] SD used %llu / %llu bytes\n",
        (unsigned long long)SD.usedBytes(), (unsigned long long)SD.totalBytes());
    Serial.printf("[STORAGE] Active: %s\n", storageName());
}

void initStorage() {
    // Never auto-format: existing files must not be erased on mount failure.
    flashReady = LittleFS.begin(false);
    if (!flashReady) {
        Serial.println("[STORAGE] LittleFS mount failed");
#if defined(BIKE_INIT_LITTLEFS) && BIKE_INIT_LITTLEFS == 1
        // Explicit one-time maintenance build. Formatting erases all files.
        Serial.println("[STORAGE] Explicit format requested: erasing LittleFS");
        if (LittleFS.format()) {
            flashReady = LittleFS.begin(false);
            Serial.println(flashReady ? "[STORAGE] LittleFS formatted and mounted" : "[STORAGE] Mount after format failed");
        } else {
            Serial.println("[STORAGE] LittleFS format failed");
        }
#else
        Serial.println("[STORAGE] No automatic format; enable BIKE_INIT_LITTLEFS=1 for explicit initialization");
#endif
    }
#if BIKE_SD_CS >= 0
    // SPI is already initialized for the display. CS must be a free GPIO.
    sdReady = SD.begin(BIKE_SD_CS, SPI, 10000000) && SD.cardType() != CARD_NONE;
    if (!sdReady) SD.end();
#else
    Serial.println("[SD] Slot not configured (BIKE_SD_CS=-1)");
#endif
    activeFS = sdReady ? (fs::FS*)&SD : flashReady ? (fs::FS*)&LittleFS : nullptr;
    reportPartitions();
    reportStorage();
}

static bool openSession() {
    if (!activeFS) return false;
    // Unique filenames survive reboot; never overwrite existing sessions.
    if (!activeFS->exists("/rides") && !activeFS->mkdir("/rides")) return false;
    for (unsigned i = 0; i < 10000; ++i) {
        char path[40];
        snprintf(path, sizeof(path), "/rides/ride_%04u.csv", (unsigned)(sequence++ % 10000));
        if (activeFS->exists(path)) continue;
        logFile = activeFS->open(path, FILE_WRITE);
        if (!logFile) return false;
        sessionPath = path;
        logFile.println("elapsed_ms,speed_kmh,distance_km,altitude_m,grade_pct,temperature_c,pressure_hpa,humidity_pct");
        logFile.flush();
        Serial.printf("[STORAGE] Recording %s on %s\n", path, storageName());
        return true;
    }
    return false;
}

void updateStorage() {
    // A paused ride resumes in the same file. A reset starts a new file.
    if (rideReset) {
        if (logFile) { logFile.flush(); logFile.close(); }
        sessionPath = "";
        wasRunning = false;
        return;
    }
    if (!rideRunning) {
        if (wasRunning && logFile) { logFile.flush(); logFile.close(); }
        wasRunning = false;
        return;
    }
    if (!wasRunning) {
        wasRunning = true;
        if (sessionPath.length() && activeFS) logFile = activeFS->open(sessionPath, FILE_APPEND);
        else openSession();
        lastSample = millis() - 1000;
    }
    if (!logFile || millis() - lastSample < 1000) return;
    lastSample = millis();
    logFile.printf("%lu,%.3f,%.5f,%.2f,%.2f,", rideTimeMs, speedKmh, distanceKm, baroAltitude, slope);
    if (environmentValid) {
        logFile.printf("%.2f,%.2f,", temperature, pressure);
        if (isfinite(humidity)) logFile.printf("%.2f", humidity);
        logFile.println();
    } else logFile.println(",,");
    // Flush periodically rather than on every sample.
    static unsigned samples = 0;
    if (++samples >= 10) { logFile.flush(); samples = 0; }
}

void drawStorageInfo() {
    tft.setTextSize(1);
    tft.setTextColor(WHITE_COLOR, BG_COLOR);
    tft.setCursor(12, 103);
    tft.printf("Flash: %lu MB", ESP.getFlashChipSize() / 1048576);
    tft.setCursor(12, 116);
    tft.printf("PSRAM: %lu KB", ESP.getPsramSize() / 1024);
    tft.setCursor(12, 129);
    if (flashReady) tft.printf("FS free: %lu KB", (unsigned long)((LittleFS.totalBytes()-LittleFS.usedBytes())/1024));
    else tft.print("FS: not mounted");
    tft.setCursor(12, 142);
    tft.printf("Storage: %s", storageName());
}
