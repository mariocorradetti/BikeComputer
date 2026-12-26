#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <math.h>

namespace BikeGps {
// GPS NMEA receive plus explicit, read-only UBX configuration poll.
static HardwareSerial uart(1);
static constexpr int RX_PIN = 44, TX_PIN = 43;
static constexpr uint32_t BAUD = 9600;
static uint32_t bytes=0, lines=0, lastReport=0, lastByte=0;
static uint32_t checksumOK=0, checksumBad=0, checksumMissing=0;
inline int hexDigit(char c) {
    if(c>='0' && c<='9') return c-'0';
    if(c>='A' && c<='F') return c-'A'+10;
    if(c>='a' && c<='f') return c-'a'+10;
    return -1;
}
inline void checkSentence(const char* s) {
    const char* star=strchr(s,'*');
    if(!star || !star[1] || !star[2]) { ++checksumMissing; return; }
    int a=hexDigit(star[1]), b=hexDigit(star[2]);
    if(a<0 || b<0 || star[3]) { ++checksumBad; return; }
    uint8_t sum=0; for(const char* p=s+1;p<star;++p) sum^=(uint8_t)*p;
    if(sum==((a<<4)|b)) ++checksumOK; else ++checksumBad;
}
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
static char rawGga[160]={}, rawGsv[160]={}, rawGsa[160]={};
// Keep recent GSA sentences per talker/system; BLE must not sample only the last one.
static char gsaCache[12][160]={};
static uint32_t gsaSeen[12]={};
static uint16_t gsaKey[12]={};
inline void rememberGsa(const char* line) {
    uint16_t key=((uint16_t)(uint8_t)line[1]<<8)|(uint8_t)line[2];
    if(line[1]=='G' && line[2]=='N') {
        int field=0; const char* p=line;
        while(*p && field<18) { if(*p++==',') ++field; }
        if(field==18 && *p>='1' && *p<='9') key=(uint16_t)(0x100+(*p-'0'));
    }
    int slot=-1;
    for(int i=0;i<12;i++) if(gsaSeen[i] && gsaKey[i]==key) { slot=i; break; }
    if(slot<0) for(int i=0;i<12;i++) if(!gsaSeen[i] || millis()-gsaSeen[i]>10000) { slot=i; break; }
    if(slot<0) return;
    gsaKey[slot]=key; gsaSeen[slot]=millis(); if(!gsaSeen[slot]) gsaSeen[slot]=1;
    strlcpy(gsaCache[slot],line,sizeof(gsaCache[slot]));
}
inline void nextGsa(char* out,size_t size) {
    static int cursor=0;
    for(int n=0;n<12;n++) {
        int i=cursor; cursor=(cursor+1)%12;
        if(gsaSeen[i] && millis()-gsaSeen[i]<5000) { strlcpy(out,gsaCache[i],size); return; }
    }
    if(size) out[0]=0;
}
static uint32_t firstFixMs=0;
static bool firstFixSeen=false;
static int powerMode=-1;
static uint32_t lastFixTime=0, fixLostAt=0;
static bool previousFix=false;
static uint32_t fixLossCount=0;
static float hdop=NAN, altitude=NAN;
static double lat=NAN, lon=NAN;
static const char* const path="/gps_diagnostic.csv";
static constexpr uint32_t maxBytes=128*1024;

inline void begin() {
    uart.begin(BAUD, SERIAL_8N1, RX_PIN, TX_PIN);
    fsOK=LittleFS.totalBytes()>0;
    Serial.println("[GPS] UART1 RX44 TX43 9600; USB CDC debug");
    Serial.println("[GPS] Commands: GPS_START GPS_STOP GPS_LOG GPS_CLEAR");
}
inline void stopLog() {
    if(logFile) { logFile.flush(); logFile.close(); }
    recording=false;
}
// UBX-CFG-RXM poll: read current power mode, without changing settings.
inline void pollPowerMode() {
    uint8_t packet[]={0xB5,0x62,0x06,0x11,0,0,0,0};
    uint8_t a=0,b=0;
    for(int i=2;i<6;i++) { a+=packet[i]; b+=a; }
    packet[6]=a; packet[7]=b;
    uart.write(packet,sizeof(packet));
    Serial.println("[GPS] UBX-CFG-RXM poll sent; waiting for reply");
}
inline void handleCommand(const char* cmd) {
    if(!strcmp(cmd,"GPS_CFG")) { pollPowerMode(); return; }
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
// RMC speed over ground (knots -> km/h). Accept only checksum-valid, active fixes.
static float speedOverGroundKmh=NAN;
static uint32_t lastRmc=0;
inline void parseRmc(const char* src) {
    if(strncmp(src,"$GPRMC,",7) && strncmp(src,"$GNRMC,",7)) return;
    lastRmc=millis(); speedOverGroundKmh=NAN;
    const char* star=strchr(src,'*');
    if(!star || !star[1] || !star[2] || star[3]) return;
    int a=hexDigit(star[1]), b=hexDigit(star[2]);
    if(a<0 || b<0) return;
    uint8_t sum=0; for(const char* q=src+1;q<star;++q) sum^=(uint8_t)*q;
    if(sum!=((a<<4)|b)) return;
    char copy[160]; strlcpy(copy,src,sizeof(copy));
    char* f[8]={}; int n=0; char* p=copy;
    while(n<8 && p) { f[n++]=p; char* c=strchr(p,','); if(c) { *c=0; p=c+1; } else p=nullptr; }
    if(n<8 || strcmp(f[2],"A") || !*f[7]) return;
    char* end=nullptr; double knots=strtod(f[7],&end);
    if(end==f[7] || (*end && *end!='*') || !isfinite(knots) || knots<0 || knots>150) return;
    speedOverGroundKmh=knots*1.852;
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
inline float speedKmh() {
    return hasFix() && lastRmc && millis()-lastRmc<3000 && isfinite(speedOverGroundKmh)
        ? speedOverGroundKmh : NAN;
}
// Consume UBX frames separately so binary bytes never enter the NMEA parser.
inline bool consumeUbx(uint8_t c) {
    static uint8_t state=0, cls=0, id=0, a=0,b=0, gotA=0;
    static uint16_t len=0, idx=0;
    static uint32_t last=0;
    static uint8_t payload[2];
    if(state && millis()-last>1000) state=0;
    last=millis();
    if(!state) { if(c==0xB5) { state=1; return true; } return false; }
    if(state==1) { if(c==0x62) { state=2; a=b=0; } else { state=0; if(c!=0xB5) return false; state=1; } return true; }
    if(state>=2 && state<=5) {
        a+=c; b+=a;
        if(state==2) cls=c;
        if(state==3) id=c;
        if(state==4) len=c;
        if(state==5) { len|=(uint16_t)c<<8; idx=0; if(len>1024) { state=0; return true; } }
        ++state;
        if(state==6 && len==0) state=7;
        return true;
    }
    if(state==6) { a+=c; b+=a; if(idx<2) payload[idx]=c; if(++idx==len) state=7; return true; }
    if(state==7) { gotA=c; state=8; return true; }
    if(state==8) {
        if(gotA==a && c==b && cls==0x06 && id==0x11 && len==2) {
            unsigned mode=payload[1];
            powerMode=(int)mode;
            Serial.printf("[GPS] UBX-CFG-RXM lpMode=%u (%s)\n",mode,mode==0?"Maximum Performance":mode==1?"Power Save":"unknown");
        }
        state=0; return true;
    }
    state=0; return true;
}
inline void update() {
    // Read-only configuration poll; no reset or persistent configuration changes.
    static uint32_t lastPoll=0;
    if (!lastPoll || (powerMode<0 && millis()-lastPoll>=10000)) {
        lastPoll=millis(); if (!lastPoll) lastPoll=1;
        pollPowerMode();
    }
    commands();
    for(int n=0;n<256 && uart.available();++n) {
        char c=(char)uart.read(); ++bytes; lastByte=millis();
        if(consumeUbx((uint8_t)c)) continue;
        if(c=='$') { used=0; collecting=true; line[used++]=c; continue; }
        if(!collecting) continue;
        if(c=='\n') {
            line[used]=0;
            checkSentence(line);
            if(!strncmp(line,"$GPGGA,",7) || !strncmp(line,"$GNGGA,",7)) ++ggaCount;
            if(strlen(line)>=7 && line[0]==0x24 && line[6]==',') {
                if(!strncmp(line+3,"GGA,",4)) strlcpy(rawGga,line,sizeof(rawGga));
                if(!strncmp(line+3,"GSV,",4)) strlcpy(rawGsv,line,sizeof(rawGsv));
                if(!strncmp(line+3,"GSA,",4)) { strlcpy(rawGsa,line,sizeof(rawGsa)); rememberGsa(line); }
            }
            parseGga(line); parseRmc(line); parseGsv(line);
            // Raw NMEA logging disabled to avoid blocking the main loop.
            ++lines; collecting=false;
        } else if(c!='\r') {
            if(used<sizeof(line)-1) line[used++]=c;
            else { collecting=false; used=0; ++overflowCount; }
        }
    }
    uint32_t now=millis();
    bool currentFix=hasFix();
    if(currentFix) { lastFixTime=now; fixLostAt=0; }
    else if(previousFix) { fixLostAt=now; ++fixLossCount; }
    previousFix=currentFix;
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
        Serial.printf("[GPS] powerMode=%d firstFixMs=%lu fixLostMs=%lu\n",powerMode,(unsigned long)(firstFixSeen?firstFixMs:0),(unsigned long)(fixLostAt?now-fixLostAt:0));
        Serial.printf("[GPS] NMEA checksum OK=%lu BAD=%lu missing=%lu overflow=%lu uptime=%lu ms\n",
            (unsigned long)checksumOK,(unsigned long)checksumBad,(unsigned long)checksumMissing,
            (unsigned long)overflowCount,(unsigned long)now);
    }
}
}


