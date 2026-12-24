#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <math.h>

namespace BikeGps {
static HardwareSerial uart(0);
static constexpr int RX_PIN = 44, TX_PIN = 43;
static constexpr uint32_t BAUD = 9600;
static uint32_t bytes=0, lines=0, lastReport=0, lastByte=0;
static char line[160], command[40];
static size_t used=0, cmdUsed=0;
static bool collecting=false, recording=false, fsOK=false;
static File logFile;
static uint32_t started=0, lastSample=0, lastGga=0;
static int satellites=-1, fixQuality=-1;
static uint32_t ggaCount=0, gsvCount=0, overflowCount=0;
static uint32_t gsvLast=0, gsvCycle=0;
static int visible=-1, snr[33], pendingSnr[33];
static bool gsvActive=false;
static char rawGga[160]={}, rawGsv[160]={};
static uint32_t firstFixMs=0;
static bool firstFixSeen=false;
static float hdop=NAN, altitude=NAN;
static double lat=NAN, lon=NAN;
static const char* const path="/gps_diagnostic.csv";
static constexpr uint32_t maxBytes=128*1024;

inline void begin() {
    uart.begin(BAUD, SERIAL_8N1, RX_PIN, TX_PIN);
    fsOK=LittleFS.totalBytes()>0;
    Serial.println("[GPS] UART0 RX44 TX43 9600; USB CDC debug");
    Serial.println("[GPS] Commands: GPS_START GPS_STOP GPS_LOG GPS_CLEAR");
}
inline void stopLog() {
    if(logFile) { logFile.flush(); logFile.close(); }
    recording=false;
}
inline void handleCommand(const char* cmd) {
    if(!strcmp(cmd,"GPS_START")) {
        if(recording) { Serial.println("[GPS] Already recording"); return; }
        if(!fsOK) { Serial.println("[GPS] LittleFS unavailable"); return; }
        if(LittleFS.exists(path)) { Serial.println("[GPS] Existing log: GPS_LOG or GPS_CLEAR first"); return; }
        logFile=LittleFS.open(path,FILE_WRITE);
        if(!logFile) { Serial.println("[GPS] Cannot open log"); return; }
        logFile.println("elapsed_ms,satellites,fix_quality,hdop,latitude,longitude,altitude_m");
        logFile.flush(); started=millis(); lastSample=started-1000; recording=true;
        Serial.println("[GPS] Recording started");
    } else if(!strcmp(cmd,"GPS_STOP")) {
        stopLog(); Serial.println("[GPS] Recording stopped");
    } else if(!strcmp(cmd,"GPS_LOG")) {
        if(recording) { Serial.println("[GPS] Stop recording first"); return; }
        if(!fsOK) { Serial.println("[GPS] LittleFS unavailable"); return; }
        File f=LittleFS.open(path,FILE_READ);
        if(!f) { Serial.println("[GPS] No log"); return; }
        Serial.println("[GPS LOG BEGIN]");
        while(f.available()) { uint8_t b[128]; size_t n=f.read(b,sizeof(b)); if(!n) break; Serial.write(b,n); }
        f.close(); Serial.println("[GPS LOG END]");
    } else if(!strcmp(cmd,"GPS_CLEAR")) {
        if(recording) { Serial.println("[GPS] Stop recording first"); return; }
        Serial.println(fsOK && LittleFS.remove(path) ? "[GPS] Log deleted" : "[GPS] No log deleted");
    } else Serial.println("[GPS] Unknown command");
}
inline void commands() {
    for(int n=0;n<64 && Serial.available();++n) {
        char c=(char)Serial.read();
        if(c=='\r' || c=='\n') {
            if(cmdUsed) { command[cmdUsed]=0; handleCommand(command); cmdUsed=0; }
        } else if(cmdUsed<sizeof(command)-1) command[cmdUsed++]=c;
        else cmdUsed=0;
    }
}
// GGA fields: time, latitude, N/S, longitude, E/W, fix, satellites, HDOP, altitude.
// Empty fields remain invalid; never present a stale position as a valid fix.
inline double coordinate(const char* s, const char* hemisphere) {
    if(!s || !*s || !hemisphere || !*hemisphere) return NAN;
    double v=atof(s); int degrees=(int)(v/100);
    double result=degrees+(v-degrees*100)/60;
    if(*hemisphere=='S'||*hemisphere=='W') result=-result;
    return result;
}
inline void parseGga(const char* src) {
    if(strncmp(src,"$GPGGA,",7) && strncmp(src,"$GNGGA,",7)) return;
    char copy[160]; strlcpy(copy,src,sizeof(copy));
    char* fields[11]={}; int count=0; char* p=copy;
    while(count<11 && p) { fields[count++]=p; char* comma=strchr(p,','); if(comma) { *comma=0; p=comma+1; } else p=nullptr; }
    if(count<10) return;
    lastGga=millis();
    fixQuality=*fields[6]?atoi(fields[6]):-1;
    satellites=*fields[7]?atoi(fields[7]):-1;
    hdop=*fields[8]?atof(fields[8]):NAN;
    lat=lon=altitude=NAN;
    if(fixQuality>0) {
        lat=coordinate(fields[2],fields[3]); lon=coordinate(fields[4],fields[5]);
        altitude=*fields[9]?atof(fields[9]):NAN;
        if(!firstFixSeen && isfinite(lat) && isfinite(lon)) { firstFixMs=millis(); firstFixSeen=true; }
    }
}
// GPS GSV only (GP talker); signal strength in dB-Hz, PRN 1..32.
inline void parseGsv(const char* src) {
    if(strncmp(src,"$GPGSV,",7)) return;
    char copy[160]; strlcpy(copy,src,sizeof(copy));
    char* f[24]={}; int n=0; char* p=copy;
    while(n<24 && p) { f[n++]=p; char* c=strchr(p,','); if(c) { *c=0; p=c+1; } else p=nullptr; }
    if(n<4) return;
    int total=atoi(f[1]), part=atoi(f[2]), count=atoi(f[3]);
    if(total<1 || total>16 || part<1 || part>total || count<0 || count>32) return;
    ++gsvCount;
    if(part==1) { for(int i=0;i<33;i++) pendingSnr[i]=-1; gsvActive=true; gsvCycle=millis(); }
    if(!gsvActive || millis()-gsvCycle>5000) return;
    for(int i=4;i+3<n;i+=4) {
        int prn=atoi(f[i]); if(prn>=1 && prn<=32)
            pendingSnr[prn]=*f[i+3]?atoi(f[i+3]):-1;
    }
    if(part==total) {
        for(int i=0;i<33;i++) snr[i]=pendingSnr[i];
        visible=count; gsvLast=millis(); gsvActive=false;
    }
}
inline bool gsvFresh() { return gsvLast && millis()-gsvLast<5000; }
inline int maxSnr() { int m=-1; if(gsvFresh()) for(int i=1;i<=32;i++) if(snr[i]>m) m=snr[i]; return m; }
inline int trackedSnr() { int n=0; if(!gsvFresh()) return -1; for(int i=1;i<=32;i++) if(snr[i]>0) ++n; return n; }
inline bool fresh() { return lastGga && millis()-lastGga<3000; }
inline bool hasFix() { return fresh() && fixQuality>0 && isfinite(lat) && isfinite(lon); }
inline void update() {
    commands();
    for(int n=0;n<256 && uart.available();++n) {
        char c=(char)uart.read(); ++bytes; lastByte=millis();
        if(c=='$') { used=0; collecting=true; }
        if(!collecting) continue;
        if(c=='\n') {
            line[used]=0; if(!strncmp(line,"$GPGGA,",7) || !strncmp(line,"$GNGGA,",7)) ++ggaCount;
            // Capture any talker ID, even if the diagnostic parser does not support it.
            if(strlen(line)>=7 && line[0]=='
            parseGga(line); parseGsv(line);
            // Raw NMEA logging disabled to avoid blocking the main loop.
            ++lines; collecting=false;
        } else if(c!='\r') {
            if(used<sizeof(line)-1) line[used++]=c;
            else { collecting=false; used=0; ++overflowCount; }
        }
    }
    uint32_t now=millis();
    if(recording && now-lastSample>=1000) {
        lastSample=now;
        if(!lastByte || now-lastByte>3000) { satellites=fixQuality=-1; hdop=lat=lon=altitude=NAN; }
        logFile.printf("%lu,%d,%d,",(unsigned long)(now-started),satellites,fixQuality);
        if(isfinite(hdop)) logFile.printf("%.2f",hdop);
        logFile.print(',');
        if(isfinite(lat)) logFile.printf("%.7f",lat);
        logFile.print(',');
        if(isfinite(lon)) logFile.printf("%.7f",lon);
        logFile.print(',');
        if(isfinite(altitude)) logFile.printf("%.2f",altitude);
        logFile.println(); logFile.flush();
        if(logFile.getWriteError() || logFile.size()>=maxBytes) {
            stopLog(); Serial.println("[GPS] Recording stopped: limit or write error");
        }
    }
    if(now-lastReport>=5000) {
        lastReport=now;
        Serial.printf("[GPS] bytes=%lu lines=%lu UART=%s sats=%d fix=%d\n",
            (unsigned long)bytes,(unsigned long)lines,
            bytes && now-lastByte<3000?"RX attivo":"nessun dato recente",satellites,fixQuality);
    }
}
}
 && line[6]==',') {
                if(!strncmp(line+3,"GGA,",4)) strlcpy(rawGga,line,sizeof(rawGga));
                if(!strncmp(line+3,"GSV,",4)) strlcpy(rawGsv,line,sizeof(rawGsv));
            }
            parseGga(line); parseGsv(line);
            // Raw NMEA logging disabled to avoid blocking the main loop.
            ++lines; collecting=false;
        } else if(c!='\r') {
            if(used<sizeof(line)-1) line[used++]=c;
            else { collecting=false; used=0; ++overflowCount; }
        }
    }
    uint32_t now=millis();
    if(recording && now-lastSample>=1000) {
        lastSample=now;
        if(!lastByte || now-lastByte>3000) { satellites=fixQuality=-1; hdop=lat=lon=altitude=NAN; }
        logFile.printf("%lu,%d,%d,",(unsigned long)(now-started),satellites,fixQuality);
        if(isfinite(hdop)) logFile.printf("%.2f",hdop);
        logFile.print(',');
        if(isfinite(lat)) logFile.printf("%.7f",lat);
        logFile.print(',');
        if(isfinite(lon)) logFile.printf("%.7f",lon);
        logFile.print(',');
        if(isfinite(altitude)) logFile.printf("%.2f",altitude);
        logFile.println(); logFile.flush();
        if(logFile.getWriteError() || logFile.size()>=maxBytes) {
            stopLog(); Serial.println("[GPS] Recording stopped: limit or write error");
        }
    }
    if(now-lastReport>=5000) {
        lastReport=now;
        Serial.printf("[GPS] bytes=%lu lines=%lu UART=%s sats=%d fix=%d\n",
            (unsigned long)bytes,(unsigned long)lines,
            bytes && now-lastByte<3000?"RX attivo":"nessun dato recente",satellites,fixQuality);
    }
}
}
