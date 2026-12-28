#include <vector>
#include "storage.h"
#include "bike_computer.h"
#include "environment_sensor.h"
#include "weather.h"
#include "gps_diagnostic.h"
#include <LittleFS.h>
#include <SD_MMC.h>
#include <FS.h>
#include <esp_vfs_fat.h>
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

static bool flashReady = false, sdReady = false;
static fs::FS* activeFS = nullptr;
static File logFile;
static bool wasRunning = false;
static String sessionPath;
static unsigned long lastSample = 0;
static uint32_t sequence = 0;
static unsigned samplesSinceFlush = 0;
static bool sessionFailed = false;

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
        (unsigned long long)SD_MMC.usedBytes(), (unsigned long long)SD_MMC.totalBytes());
    Serial.printf("[STORAGE] Active: %s\n", storageName());
}

// Un file .part e' una sessione non ancora chiusa. Dopo un riavvio
// conserviamo i campioni gia' scritti, senza riprendere una pedalata da soli.
static void recoverSessions() {
    if (!activeFS) return;
    File dir = activeFS->open("/rides");
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }
    // Raccogliamo i nomi prima di rinominare: non modifichiamo la directory
    // mentre la stiamo scorrendo.
    String pending[64];
    size_t count = 0;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        String name = f.name();
        if (!f.isDirectory() && name.endsWith(".part") && count < 64) {
            if (!name.startsWith("/")) name = String("/rides/") + name;
            pending[count++] = name;
        }
        f.close();
    }
    dir.close();
    for (size_t i = 0; i < count; ++i) {
        String target = pending[i].substring(0, pending[i].length() - 5) + "_recovered.csv";
        if (!activeFS->exists(target) && activeFS->rename(pending[i], target))
            Serial.printf("[RIDE] Recovered %s\n", target.c_str());
        else Serial.printf("[RIDE] Recovery failed: %s\n", pending[i].c_str());
    }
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
    // Freenove FNK0104B: SDMMC, 4-bit bus. Never format automatically.
    if (SD_MMC.setPins(38, 40, 39, 41, 48, 47)) {
        sdReady = SD_MMC.begin("/sdcard", false, false) && SD_MMC.cardType() != CARD_NONE;
        if (!sdReady) SD_MMC.end();
    }
    Serial.printf("[SD] Mount: %s\n", sdReady ? "OK" : "FAILED");
    activeFS = sdReady ? (fs::FS*)&SD_MMC : flashReady ? (fs::FS*)&LittleFS : nullptr;
    recoverSessions();
    reportPartitions();
    reportStorage();
}

// Il file rimane .part fino al reset/chiusura esplicita della pedalata.
static bool openSession() {
    if (!activeFS) return false;
    if (!activeFS->exists("/rides") && !activeFS->mkdir("/rides")) return false;
    for (unsigned i = 0; i < 10000; ++i) {
        char base[40], path[40], completed[40], recovered[48];
        unsigned id = (unsigned)(sequence++ % 10000);
        snprintf(base, sizeof(base), "/rides/ride_%04u", id);
        snprintf(path, sizeof(path), "%s.part", base);
        snprintf(completed, sizeof(completed), "%s.csv", base);
        snprintf(recovered, sizeof(recovered), "%s_recovered.csv", base);
        if (activeFS->exists(path) || activeFS->exists(completed) || activeFS->exists(recovered)) continue;
        logFile = activeFS->open(path, FILE_WRITE);
        if (!logFile) return false;
        sessionPath = path;
        if (!logFile.println("elapsed_ms,speed_kmh,distance_km,altitude_m,grade_pct,temperature_c,pressure_hpa,humidity_pct,sea_pressure_hpa,dew_point_c,pressure_trend_3h_hpa,latitude_deg,longitude_deg,gps_valid")) {
            logFile.close();
            return false;
        }
        logFile.flush();
        samplesSinceFlush = 0;
        Serial.printf("[RIDE] Recording %s on %s\n", path, storageName());
        return true;
    }
    return false;
}

static void finishSession() {
    if (logFile) { logFile.flush(); logFile.close(); }
    if (activeFS && sessionPath.length()) {
        String target = sessionPath.substring(0, sessionPath.length() - 5) + ".csv";
        if (!activeFS->exists(target) && activeFS->rename(sessionPath, target))
            Serial.printf("[RIDE] Saved %s\n", target.c_str());
        else Serial.printf("[RIDE] Could not finalize %s\n", sessionPath.c_str());
    }
    sessionPath = "";
    samplesSinceFlush = 0;
    sessionFailed = false;
}

void updateStorage() {
    // RESET chiude e conserva il file; non cancella le attivita' precedenti.
    if (rideReset) {
        if (wasRunning || sessionPath.length()) finishSession();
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
        sessionFailed = false;
        if (sessionPath.length() && activeFS) {
            logFile = activeFS->open(sessionPath, FILE_APPEND);
            if (logFile) Serial.printf("[RIDE] Resumed %s\n", sessionPath.c_str());
        } else if (!openSession()) sessionFailed = true;
        if (!logFile || sessionFailed) {
            sessionFailed = true;
            Serial.println("[RIDE] Cannot open recording; stop and start to retry");
        }
        lastSample = millis() - 1000;
    }
    if (sessionFailed || !logFile || millis() - lastSample < 1000) return;
    lastSample = millis();
    size_t written = logFile.printf("%lu,%.3f,%.5f,%.2f,%.2f,", rideTimeMs, speedKmh, distanceKm, baroAltitude, slope);
    if (environmentValid) {
        written += logFile.printf("%.2f,%.2f,", temperature, pressure);
        if (isfinite(humidity)) written += logFile.printf("%.2f", humidity);
    } else written += logFile.print(",,");
    // Append derived weather data; empty fields mean unavailable.
    written += logFile.print(",");
    if (isfinite(weatherSeaPressure)) written += logFile.printf("%.2f", weatherSeaPressure);
    written += logFile.print(",");
    if (isfinite(weatherDewPoint)) written += logFile.printf("%.2f", weatherDewPoint);
    written += logFile.print(",");
    if (isfinite(weatherTrend3h)) written += logFile.printf("%.2f", weatherTrend3h);
    // Store coordinates only when a fresh fix is available.
    if (BikeGps::fresh() && BikeGps::hasFix() &&
        isfinite(BikeGps::lat) && isfinite(BikeGps::lon) &&
        fabs(BikeGps::lat) <= 90 && fabs(BikeGps::lon) <= 180) {
        written += logFile.printf(",%.7f,%.7f,1", BikeGps::lat, BikeGps::lon);
    } else {
        written += logFile.print(",,,0");
    }
    written += logFile.println();
    if (!written || logFile.getWriteError()) {
        Serial.println("[RIDE] Write error; recording stopped");
        logFile.flush(); logFile.close();
        sessionFailed = true;
        return;
    }
    if (++samplesSinceFlush >= 10) { logFile.flush(); samplesSinceFlush = 0; }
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

// Archivio BLE: nomi semplici, nessun accesso a .part o percorsi arbitrari.
static bool ridePath(const char* name, String& path) {
    if (!name || strlen(name) >= 48) return false;
    String n(name);
    if (!n.startsWith("ride_") || !n.endsWith(".csv")) return false;
    for (unsigned i = 5; i < 9; ++i)
        if (i >= n.length() || n[i] < '0' || n[i] > '9') return false;
    if (n.length() != 13 && n != n.substring(0, 9) + "_recovered.csv") return false;
    path = String("/rides/") + n;
    return true;
}

bool getRideFileInfo(const char* name, RideFileInfo& info) {
    String path;
    if (!activeFS || !ridePath(name, path)) return false;
    File f = activeFS->open(path, FILE_READ);
    if (!f || f.isDirectory()) return false;
    uint32_t crc = 0xffffffffUL;
    uint32_t size = f.size();
    uint8_t buf[256];
    while (f.available()) {
        size_t n = f.read(buf, sizeof(buf));
        if (!n) { f.close(); return false; }
        for (size_t i = 0; i < n; ++i) {
            crc ^= buf[i];
            for (int j = 0; j < 8; ++j)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320UL : 0);
        }
    }
    f.close();
    strlcpy(info.name, name, sizeof(info.name));
    info.size = size;
    info.crc32 = crc ^ 0xffffffffUL;
    return true;
}

bool listRideFile(unsigned index, RideFileInfo& info) {
    if (!activeFS) return false;
    File dir = activeFS->open("/rides");
    if (!dir || !dir.isDirectory()) return false;
    unsigned current = 0;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        String name = f.name();
        bool regular = !f.isDirectory();
        f.close();
        int slash = name.lastIndexOf('/');
        if (slash >= 0) name = name.substring(slash + 1);
        String path;
        if (regular && ridePath(name.c_str(), path) && current++ == index) {
            dir.close();
            return getRideFileInfo(name.c_str(), info);
        }
    }
    dir.close();
    return false;
}

size_t readRideFile(const char* name, uint32_t offset, uint8_t* data, size_t length) {
    String path;
    if (!activeFS || !data || !ridePath(name, path)) return 0;
    File f = activeFS->open(path, FILE_READ);
    if (!f || f.isDirectory() || offset > f.size() || !f.seek(offset)) return 0;
    size_t n = f.read(data, length);
    f.close();
    return n;
}

bool acknowledgeRideFile(const char* name, uint32_t size, uint32_t crc32) {
    RideFileInfo info;
    String path;
    if (!getRideFileInfo(name, info) || info.size != size || info.crc32 != crc32 ||
        !ridePath(name, path)) return false;
    bool ok = activeFS->remove(path);
    Serial.printf("[RIDE] Verified archive deletion %s: %s\n", name, ok ? "OK" : "failed");
    return ok;
}

// Explicit maintenance only. Never format flash or format automatically.
static void formatSD() {
    if (!sdReady || rideRunning || wasRunning || logFile || sessionPath.length()) {
        Serial.println("[SD] FORMAT refused: SD unavailable or ride/session active");
        return;
    }
    Serial.println("[SD] Formatting microSD; all files will be erased");
    activeFS = nullptr;
    sdReady = false;
    SD_MMC.end();
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = GPIO_NUM_38; slot.cmd = GPIO_NUM_40;
    slot.d0 = GPIO_NUM_39; slot.d1 = GPIO_NUM_41;
    slot.d2 = GPIO_NUM_48; slot.d3 = GPIO_NUM_47;
    slot.width = 4;
    esp_vfs_fat_mount_config_t cfg = {};
    cfg.format_if_mount_failed = false;
    cfg.max_files = 5;
    cfg.allocation_unit_size = 16 * 1024;
    sdmmc_card_t* card = nullptr;
    esp_err_t err = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &cfg, &card);
    if (err == ESP_OK) {
        err = esp_vfs_fat_sdcard_format("/sdcard", card);
        esp_vfs_fat_sdcard_unmount("/sdcard", card);
    }
    Serial.printf("[SD] FORMAT: %s (%s)\n", err == ESP_OK ? "OK" : "FAILED", esp_err_to_name(err));
    if (SD_MMC.setPins(38, 40, 39, 41, 48, 47))
        sdReady = SD_MMC.begin("/sdcard", false, false) && SD_MMC.cardType() != CARD_NONE;
    if (!sdReady) SD_MMC.end();
    activeFS = sdReady ? (fs::FS*)&SD_MMC : flashReady ? (fs::FS*)&LittleFS : nullptr;
    Serial.printf("[SD] Remount: %s\n", sdReady ? "YES" : "NO");
}

// USB map upload: only fixed tile names and metadata under /maps/detail.
// Only remove the known map files, never rides or arbitrary SD contents.
static bool clearMapDirectory(const char* dir) {
    for (unsigned y=0; y<8; ++y) for (unsigned x=0; x<8; ++x) {
        String path = String(dir) + "/" + String(x) + "_" + String(y) + ".png";
        if (SD_MMC.exists(path) && !SD_MMC.remove(path)) return false;
    }
    String meta = String(dir) + "/metadata.json";
    if (SD_MMC.exists(meta) && !SD_MMC.remove(meta)) return false;
    return true;
}
static File mapUpload;
static String mapTarget;
static uint32_t mapExpectedSize = 0, mapWritten = 0, mapCrc = 0xffffffffUL;
static void abortMapUpload() {
    if (mapUpload) mapUpload.close();
    if (sdReady && SD_MMC.exists("/maps/upload.part")) SD_MMC.remove("/maps/upload.part");
    mapTarget = "";
}
static bool validMapName(const String& name) {
    if (name == "metadata.json" || name == "pyramid.json") return true;
    for (unsigned z=0; z<4; ++z) {
        unsigned n=1U<<z;
        for (unsigned y=0;y<n;++y) for (unsigned x=0;x<n;++x)
            if (name == String("z")+String(z)+"_"+String(x)+"_"+String(y)+".png") return true;
    }
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 8; ++x)
            if (name == String(x) + "_" + String(y) + ".png") return true;
    return false;
}
static void mapCommand(const String& cmd) {
    if (!sdReady || rideRunning || wasRunning || logFile || sessionPath.length()) {
        Serial.println("[MAP] ERR busy or SD unavailable"); return;
    }
    if (cmd == "MAP_CLEAR CONFIRM") {
        if (mapUpload) { Serial.println("[MAP] ERR upload active"); return; }
        bool ok = clearMapDirectory("/maps/detail");
        Serial.println(ok ? "[MAP] OK" : "[MAP] ERR clear");
    } else if (cmd == "MAP_CLEAR") {
        Serial.println("[MAP] ERR use MAP_CLEAR CONFIRM");
    } else if (cmd.startsWith("MAP_BEGIN ")) {
        if (mapUpload) { Serial.println("[MAP] ERR upload active"); return; }
        int p = cmd.indexOf(' ', 10);
        if (p < 0) { Serial.println("[MAP] ERR syntax"); return; }
        String name = cmd.substring(10, p);
        String sizeText = cmd.substring(p + 1);
        unsigned long size = sizeText.toInt();
        if (!validMapName(name) || !size || size > 1048576UL) {
            Serial.println("[MAP] ERR name or size"); return;
        }
        SD_MMC.mkdir("/maps"); SD_MMC.mkdir("/maps/detail");
        if (SD_MMC.exists("/maps/upload.part")) SD_MMC.remove("/maps/upload.part");
        mapUpload = SD_MMC.open("/maps/upload.part", FILE_WRITE);
        if (!mapUpload) { Serial.println("[MAP] ERR open"); return; }
        mapTarget = String("/maps/detail/") + name;
        mapExpectedSize = size; mapWritten = 0; mapCrc = 0xffffffffUL;
        Serial.println("[MAP] OK");
    } else if (cmd.startsWith("MAP_DATA ")) {
        if (!mapUpload) { Serial.println("[MAP] ERR no upload"); return; }
        String hex = cmd.substring(9);
        if (!hex.length() || hex.length() > 256 || hex.length() % 2 ||
            mapWritten + hex.length()/2 > mapExpectedSize) {
            abortMapUpload(); Serial.println("[MAP] ERR length"); return;
        }
        uint8_t buf[128]; size_t n = hex.length()/2;
        for (size_t i = 0; i < n; ++i) {
            int v = 0;
            for (int j = 0; j < 2; ++j) {
                char c = hex[2*i+j];
                int d = c >= '0' && c <= '9' ? c-'0' :
                    c >= 'a' && c <= 'f' ? c-'a'+10 : -1;
                if (d < 0) { abortMapUpload(); Serial.println("[MAP] ERR hex"); return; }
                v = v*16+d;
            }
            buf[i] = v;
        }
        if (mapUpload.write(buf,n) != n) { abortMapUpload(); Serial.println("[MAP] ERR write"); return; }
        for (size_t i=0; i<n; ++i) {
            mapCrc ^= buf[i];
            for (int j=0;j<8;++j) mapCrc=(mapCrc>>1)^((mapCrc&1)?0xedb88320UL:0);
        }
        mapWritten += n; Serial.println("[MAP] OK");
    } else if (cmd.startsWith("MAP_END ")) {
        if (!mapUpload) { Serial.println("[MAP] ERR no upload"); return; }
        uint32_t expected = strtoul(cmd.c_str()+8, nullptr, 16);
        mapUpload.flush(); bool writeOk = !mapUpload.getWriteError();
        mapUpload.close();
        if (!writeOk || mapWritten != mapExpectedSize || (mapCrc ^ 0xffffffffUL) != expected) {
            abortMapUpload(); Serial.println("[MAP] ERR integrity"); return;
        }
        if (SD_MMC.exists(mapTarget) && !SD_MMC.remove(mapTarget)) {
            abortMapUpload(); Serial.println("[MAP] ERR replace"); return;
        }
        if (!SD_MMC.rename("/maps/upload.part", mapTarget)) {
            abortMapUpload(); Serial.println("[MAP] ERR rename"); return;
        }
        mapTarget = ""; Serial.println("[MAP] OK");
    } else if (cmd == "MAP_ABORT") {
        abortMapUpload(); Serial.println("[MAP] OK");
    } else Serial.println("[MAP] ERR command");
}

// Read-only recursive SD inventory.
struct SdInventory { uint32_t files=0, dirs=0; };
static uint64_t scanSdDirectory(const String& path, SdInventory& stats, bool verbose, unsigned depth) {
    if (depth > 24) { Serial.println("[SD] Directory depth limit reached"); return 0; }
    File dir=SD_MMC.open(path);
    if (!dir || !dir.isDirectory()) { if(dir) dir.close(); return 0; }
    uint64_t bytes=0;
    for (File f=dir.openNextFile(); f; f=dir.openNextFile()) {
        String name=f.name();
        if (!name.startsWith("/")) name=(path=="/" ? String("/") : path+"/")+name;
        bool isDir=f.isDirectory();
        uint64_t size=isDir ? 0 : f.size();
        f.close();
        if (isDir) {
            ++stats.dirs;
            if(verbose) Serial.printf("[SD] DIR %s\n",name.c_str());
            size=scanSdDirectory(name,stats,verbose,depth+1);
            if(verbose) Serial.printf("[SD] SIZE %s : %llu bytes\n",name.c_str(),(unsigned long long)size);
        } else {
            ++stats.files;
            if(verbose) Serial.printf("[SD] FILE %s : %llu bytes\n",name.c_str(),(unsigned long long)size);
        }
        bytes+=size;
    }
    dir.close();
    return bytes;
}
static void sdInventory(bool verbose) {
    if (!sdReady) { Serial.println("[SD] Not mounted"); return; }
    SdInventory stats;
    uint64_t bytes=scanSdDirectory("/",stats,verbose,0);
    uint64_t total=SD_MMC.totalBytes(), used=SD_MMC.usedBytes();
    Serial.printf("[SD] Total=%llu Used=%llu Free=%llu bytes\n",(unsigned long long)total,(unsigned long long)used,(unsigned long long)(total>=used?total-used:0));
    Serial.printf("[SD] Files=%lu Directories=%lu FileBytes=%llu\n",(unsigned long)stats.files,(unsigned long)stats.dirs,(unsigned long long)bytes);
}

// Read-only enumeration. No arbitrary paths accepted from BLE.
static uint32_t sdPathHash(const String& path) {
    uint32_t h=2166136261UL;
    for (size_t i=0;i<path.length();++i) { h^=(uint8_t)path[i]; h*=16777619UL; }
    return h;
}
static bool sdFindEntry(const String& path, unsigned target, unsigned& count, SdBrowserEntry& e, unsigned depth) {
    if (depth>24) return false;
    File dir=SD_MMC.open(path);
    if (!dir || !dir.isDirectory()) return false;
    for (File f=dir.openNextFile(); f; f=dir.openNextFile()) {
        String name=f.name();
        if (!name.startsWith("/")) name=(path=="/" ? String("/") : path+"/")+name;
        bool isDir=f.isDirectory(); uint32_t size=f.size(); f.close();
        if (isDir) {
            if (sdFindEntry(name,target,count,e,depth+1)) { dir.close(); return true; }
        } else if (count++==target) {
            e.path=name; e.size=size; e.hash=sdPathHash(name);
            String leaf=name.substring(name.lastIndexOf('/')+1);
            e.removable=name.startsWith("/maps/detail/") && validMapName(leaf) &&
                name==String("/maps/detail/")+leaf;
            dir.close(); return true;
        }
    }
    dir.close(); return false;
}
// Cache the directory listing for one browsing session. Rebuild at index zero.
// Deletion still verifies the path against the live filesystem.
static std::vector<SdBrowserEntry> sdBrowserCache;
static bool sdBrowserCacheValid=false;
static bool sdCollect(const String& path, unsigned depth) {
    if (depth>24 || sdBrowserCache.size()>=10000) return false;
    File dir=SD_MMC.open(path);
    if (!dir || !dir.isDirectory()) return false;
    for (File f=dir.openNextFile(); f; f=dir.openNextFile()) {
        String name=f.name();
        if (!name.startsWith("/")) name=(path=="/" ? String("/") : path+"/")+name;
        bool isDir=f.isDirectory(); uint32_t size=f.size(); f.close();
        if (isDir) { if (!sdCollect(name,depth+1)) { dir.close(); return false; } }
        else {
            if (sdBrowserCache.size()>=10000) { dir.close(); return false; }
            SdBrowserEntry e; e.path=name; e.size=size; e.hash=sdPathHash(name);
            String leaf=name.substring(name.lastIndexOf('/')+1);
            e.removable=name.startsWith("/maps/detail/") && validMapName(leaf) &&
                name==String("/maps/detail/")+leaf;
            sdBrowserCache.push_back(e);
        }
    }
    dir.close(); return true;
}
int sdBrowserEntry(unsigned index, SdBrowserEntry& entry) {
    if (!sdReady || mapUpload) { sdBrowserCacheValid=false; return -1; }
    if (index==0 || !sdBrowserCacheValid) {
        sdBrowserCache.clear();
        sdBrowserCacheValid=sdCollect("/",0);
        if (!sdBrowserCacheValid) { sdBrowserCache.clear(); return -1; }
    }
    if (index>=sdBrowserCache.size()) return 0;
    entry=sdBrowserCache[index]; return 1;
}
bool sdBrowserDelete(unsigned index, uint32_t hash) {
    if (!sdReady || mapUpload || rideRunning || wasRunning || logFile || sessionPath.length()) return false;
    SdBrowserEntry e;
    unsigned count=0;
    if (!sdFindEntry("/",index,count,e,0) || !e.removable || e.hash!=hash) return false;
    sdBrowserCacheValid=false;
    return SD_MMC.remove(e.path);
}

// Non-blocking USB serial diagnostics and explicit maintenance.
void handleStorageSerial() {
    static String command;
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\n' || c == '\r') {
            command.trim();
            if (command.startsWith("MAP_")) {
                mapCommand(command);
            } else if (command == "SD_FORMAT CONFIRM") {
                formatSD();
            } else if (command == "SD_FORMAT") {
                Serial.println("[SD] Erases all SD files. Send SD_FORMAT CONFIRM");
            } else if (command == "SD_INFO") {
                sdInventory(false);
            } else if (command == "SD_LIST" || command == "SD_TREE") {
                sdInventory(true);
            }
            command = "";
        } else if (command.length() < 280) command += c;
        else command = "";
    }
}

// Close the current recording without clearing ride statistics or old files.
void finishRideRecording() {
    rideRunning = false;
    speedKmh = 0;
    if (sessionPath.length()) finishSession();
    wasRunning = false;
}
