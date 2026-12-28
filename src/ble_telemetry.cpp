#include "ble_telemetry.h"
#include "bike_computer.h"
#include "environment_sensor.h"
#include "weather.h"
#include <BLE.h>
#include "storage.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Archive commands stay <=20 bytes; replies can use negotiated ATT payload.
// Filename is encoded as numeric ride ID + recovered flag, never a path.
static BLECharacteristic archiveReply;
static QueueHandle_t archiveQueue = nullptr;
struct ArchiveRequest { uint8_t bytes[20]; size_t len; };

// UUID invariati: compatibilita con l'app Android.
static const BLEUUID SERVICE_UUID("7e8a0001-6f43-4b9e-9f62-4b696b65434f");
static const BLEUUID DATA_UUID("7e8a0002-6f43-4b9e-9f62-4b696b65434f");
static BLECharacteristic telemetry;
static BLECharacteristic environmentTelemetry;
static BLECharacteristic weatherTelemetry;
static BLECharacteristic altitudeTelemetry;
extern void altitudeDiagnostics(float&, float&, float&, float&, uint32_t&);
static BLECharacteristic gpsTelemetry;
static BLECharacteristic gpsDiagnostic;
static BLECharacteristic gpsSignal;
static BLECharacteristic gpsSatellitesDetail;
static BLECharacteristic gpsRaw;
extern void gpsRawSentence(uint8_t, char*, size_t);
extern uint32_t gpsChecksumOk(), gpsChecksumBad(), gpsChecksumMissing(), gpsRxBytes();
extern int gpsSatelliteSnr(int);
extern uint32_t gpsOverflowCount();
extern int gpsVisible(), gpsMaxSnr(), gpsTrackedSnr();
extern uint32_t gpsGgaCount(), gpsGsvCount(), gpsOverflowCount();
extern float gpsHdop();
extern int gpsFixQuality();
extern uint32_t gpsFirstFixMs();
extern int gpsPowerMode();
extern uint32_t gpsFixLossCount();
extern bool gpsHasFix();
extern bool gpsFresh();
extern int gpsSatellites();
extern double gpsLatitude();
extern double gpsLongitude();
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
    BLEService service = server.createService(SERVICE_UUID, 32);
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
    BLECharacteristic archiveCommand = service.createCharacteristic(
        BLEUUID("7e8a0004-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Write, BLEPermission::ReadWriteOpen);
    archiveReply = service.createCharacteristic(
        BLEUUID("7e8a0005-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    gpsTelemetry = service.createCharacteristic(
        BLEUUID("7e8a0006-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    gpsDiagnostic = service.createCharacteristic(
        BLEUUID("7e8a0007-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    gpsSignal = service.createCharacteristic(
        BLEUUID("7e8a0008-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    gpsSatellitesDetail = service.createCharacteristic(
        BLEUUID("7e8a0009-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    gpsRaw = service.createCharacteristic(
        BLEUUID("7e8a000a-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    weatherTelemetry = service.createCharacteristic(
        BLEUUID("7e8a000b-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    altitudeTelemetry = service.createCharacteristic(
        BLEUUID("7e8a000c-6f43-4b9e-9f62-4b696b65434f"),
        BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);
    Serial.printf("[BLE] Archive command=%s reply=%s environment=%s\n", archiveCommand ? "OK" : "FAIL", archiveReply ? "OK" : "FAIL", environmentTelemetry ? "OK" : "FAIL");
    archiveQueue = xQueueCreate(4, sizeof(ArchiveRequest));
    Serial.printf("[BLE] Archive queue=%s\n", archiveQueue ? "OK" : "FAIL");
    if (archiveCommand && archiveReply && archiveQueue) {
        archiveCommand.onWrite([](BLECharacteristic c, const BLEConnInfo&) {
            ArchiveRequest req = {};
            const uint8_t* p = c.getValue(&req.len);
            if (p && req.len <= sizeof(req.bytes)) {
                memcpy(req.bytes, p, req.len);
                xQueueSend(archiveQueue, &req, 0);
            }
        });
    }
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

// Stop-and-wait archive protocol. Commands: 1=list index (u32), 2=read offset
// (u32) + ID (u16) + recovered (u8), 3=ack size (u32), ID (u16),
// recovered (u8), CRC (u32). Replies: op|0x80, status (0=OK,1=end/error),
// followed by metadata (ID u16, recovered u8, size u32, CRC u32) or
// offset u32 + up to 14 data bytes. ACK response has no payload.
static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static void put32(uint8_t* p, uint32_t v) {
    for (int i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i));
}
static void archiveTick() {
    ArchiveRequest q;
    if (!archiveQueue || !archiveReply || xQueueReceive(archiveQueue,&q,0)!=pdTRUE) return;
    if (q.len<1 || archiveReply.getSubscribedCount()==0) return;
    uint8_t out[244] = {(uint8_t)(q.bytes[0]|0x80),1};
    size_t n=2; RideFileInfo info = {};
    if (q.bytes[0]==1 && q.len==5) {
        if (listRideFile(get32(q.bytes+1),info)) {
            unsigned id=atoi(info.name+5);
            out[1]=0; out[2]=id; out[3]=id>>8;
            out[4]=strstr(info.name,"_recovered")?1:0;
            put32(out+5,info.size); put32(out+9,info.crc32); n=13;
        }
    } else if (q.bytes[0]==5 && (q.len==7 || q.len==8)) {
        SdBrowserEntry e;
        int result=sdBrowserEntry(get32(q.bytes+1),e);
        out[1]=result==0?1:result<0?2:0;
        unsigned offset=q.bytes[5] | (q.bytes[6]<<8);
        if (result==1) {
            if (e.path.length()>65535 || offset>e.path.length()) out[1]=2;
            else {
                put32(out+2,e.size); put32(out+6,e.hash);
                out[10]=e.removable?1:0; out[11]=offset; out[12]=offset>>8;
                size_t limit=q.len==8 ? q.bytes[7] : 7;
                if(limit<7 || limit>231) limit=7;
                size_t len=e.path.length()-offset; if(len>limit) len=limit;
                memcpy(out+13,e.path.c_str()+offset,len); n=13+len;
            }
        }
    } else if (q.bytes[0]==6 && q.len==9) {
        out[1]=sdBrowserDelete(get32(q.bytes+1),get32(q.bytes+5))?0:2;
    } else if (q.bytes[0]==4 && q.len==5) {
        // Explicit user request: remove one closed ride per request; never .part.
        if (listRideFile(0,info)) {
            if (acknowledgeRideFile(info.name,info.size,info.crc32)) out[1]=0;
            else out[1]=2;
        }
    } else if ((q.bytes[0]==2 && (q.len==8 || q.len==9)) || (q.bytes[0]==3 && q.len==12)) {
        unsigned id=q.bytes[5] | (q.bytes[6]<<8);
        if (id<10000 && q.bytes[7]<=1) {
            char name[48]; snprintf(name,sizeof(name),"ride_%04u%s.csv",id,q.bytes[7]?"_recovered":"");
            uint32_t value=get32(q.bytes+1);
            if (q.bytes[0]==2) {
                // Optional requested data size; legacy clients receive 14 bytes.
                // Android sends at most negotiated ATT_MTU - 3 - 6.
                size_t limit=q.len==9 ? q.bytes[8] : 14;
                if (limit<1 || limit>238) limit=14;
                size_t got=readRideFile(name,value,out+6,limit);
                if (got) { out[1]=0; put32(out+2,value); n=6+got; }
            } else {
                // Synchronization confirms integrity only. Keep the original on
                // the card; deletion is reserved for explicit user requests.
                RideFileInfo verified = {};
                if (getRideFileInfo(name, verified) && verified.size == value &&
                    verified.crc32 == get32(q.bytes+8)) out[1]=0;
            }
        }
    }
    archiveReply.setValue(out,n);
    archiveReply.notify();
}

// 20 byte little endian: velocita (km/h), distanza (km), tempo e stato,
// quota (m), pendenza (%). Tutti float a 32 bit tranne il tempo uint32.
// Tempo: bit 0..29 = ms, bit 30 = running, bit 31 = reset.
// Invio a 1 Hz anche quando il display e in standby.
// Raw NMEA snapshots, fragmented into 20-byte notifications.
static void rawGpsTick() {
    static char line[160]={};
    static size_t offset=0, length=0;
    static uint32_t last=0;
    static uint8_t seq=0, kind=0;
    if (!gpsRaw || !gpsRaw.getSubscribedCount()) { length=offset=0; return; }
    uint32_t now=millis();
    if (now-last<50) return;
    if (!length) {
        kind = (kind+1)%3; // 0=GGA, 1=GSV, 2=GSA
        gpsRawSentence(kind,line,sizeof(line));
        length=strlen(line); offset=0; ++seq;
        if (!length) { last=now; return; }
    }
    uint8_t packet[20]={seq,kind};
    size_t n=length-offset; if(n>17) n=17;
    packet[2]=(uint8_t)(offset/17);
    if(offset+n==length) packet[2]|=0x80;
    memcpy(packet+3,line+offset,n);
    gpsRaw.setValue(packet,n+3); gpsRaw.notify();
    offset+=n; last=now;
    if(offset==length) { length=offset=0; last=now+0; }
}
void updateBleTelemetry() {
    rawGpsTick();
    archiveTick();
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
    if (gpsTelemetry && gpsTelemetry.getSubscribedCount() > 0) {
        // 20 bytes: lat/lon IEEE754 double LE, flags and satellite count u32 LE.
        struct __attribute__((packed)) GpsPacket { double lat, lon; uint32_t flags; };
        bool valid = gpsHasFix();
        int sats = gpsFresh() ? gpsSatellites() : -1;
        GpsPacket gps = {valid ? gpsLatitude() : 0.0, valid ? gpsLongitude() : 0.0,
            (valid ? 1UL : 0UL) | (sats >= 0 ? 2UL : 0UL) | ((uint32_t)(sats >= 0 ? sats : 0) << 8)};
        static_assert(sizeof(GpsPacket)==20, "GPS packet");
        gpsTelemetry.setValue((const uint8_t*)&gps,sizeof(gps));
        gpsTelemetry.notify();
    }
    if (gpsDiagnostic && gpsDiagnostic.getSubscribedCount() > 0) {
        // 20 bytes LE: uptime ms, first fix ms (UINT32_MAX if absent),
        // HDOP (NaN if unavailable), fix quality (-1 if unavailable), flags.
        struct __attribute__((packed)) Diagnostic {
            uint32_t uptime, firstFix;
            float hdop;
            int32_t quality;
            uint32_t flags;
        } d = {(uint32_t)now, gpsFirstFixMs(), gpsFresh() ? gpsHdop() : NAN,
               gpsFresh() ? gpsFixQuality() : -1,
               (gpsFresh() ? 1UL : 0UL) | (gpsHasFix() ? 2UL : 0UL) |
               ((uint32_t)(gpsPowerMode()<0 ? 255 : gpsPowerMode()) << 8) |
               ((gpsFixLossCount()>65535 ? 65535UL : gpsFixLossCount()) << 16)};
        static_assert(sizeof(Diagnostic)==20, "GPS diagnostic packet");
        gpsDiagnostic.setValue((const uint8_t*)&d,sizeof(d));
        gpsDiagnostic.notify();
    }
    if (gpsSignal && gpsSignal.getSubscribedCount() > 0) {
        struct __attribute__((packed)) Signal {
            int32_t visible, maxSnr, tracked;
            uint32_t gga, gsv;
        } v = {gpsVisible(),gpsMaxSnr(),gpsTrackedSnr(),gpsGgaCount(),gpsGsvCount()};
        static_assert(sizeof(Signal)==20, "GPS signal packet");
        gpsSignal.setValue((const uint8_t*)&v,sizeof(v)); gpsSignal.notify();
    }
    if (gpsSatellitesDetail && gpsSatellitesDetail.getSubscribedCount() > 0) {
        // Four strongest GPS PRNs: pairs of uint8 PRN, C/N0; zero = unavailable.
        struct __attribute__((packed)) Detail { uint32_t overflow; uint8_t pairs[2]; uint16_t missing; uint32_t ok, bad, bytes; } v = {};
        static_assert(sizeof(Detail)==20, "GPS detail packet");
        v.missing=gpsChecksumMissing()>65535 ? 65535 : gpsChecksumMissing();
        v.ok=gpsChecksumOk(); v.bad=gpsChecksumBad(); v.bytes=gpsRxBytes();
        v.overflow=gpsOverflowCount();
        bool used[33]={};
        for(int k=0;k<1;k++) {
            int best=-1, prn=0;
            for(int i=1;i<=32;i++) { int sn=gpsSatelliteSnr(i); if(!used[i] && sn>best && sn>0) { best=sn; prn=i; } }
            if(!prn) break;
            used[prn]=true; v.pairs[2*k]=prn; v.pairs[2*k+1]=best>255?255:best;
        }
        gpsSatellitesDetail.setValue((const uint8_t*)&v,sizeof(v)); gpsSatellitesDetail.notify();
    }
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
    if (altitudeTelemetry && altitudeTelemetry.getSubscribedCount() > 0) {
        struct __attribute__((packed)) AltPacket {
            uint32_t flags;
            float gps, baro, offset, result;
        } a = {};
        float gps, baro, offset, result; uint32_t flags;
        altitudeDiagnostics(gps, baro, offset, result, flags);
        a.flags=flags; a.gps=gps; a.baro=baro; a.offset=offset; a.result=result;
        static_assert(sizeof(AltPacket)==20, "Altitude diagnostic packet");
        altitudeTelemetry.setValue((const uint8_t*)&a, sizeof(a));
        altitudeTelemetry.notify();
    }
    if (weatherTelemetry && weatherTelemetry.getSubscribedCount() > 0) {
        struct __attribute__((packed)) WeatherPacket {
            uint32_t status;
            float seaPressure, dewPoint, trend3h, estimatedQnh;
        } w = {(uint32_t)weatherStatus, weatherSeaPressure, weatherDewPoint, weatherTrend3h, estimatedQnh()};
        static_assert(sizeof(WeatherPacket)==20, "Weather packet");
        weatherTelemetry.setValue((const uint8_t*)&w, sizeof(w));
        weatherTelemetry.notify();
    }
}
