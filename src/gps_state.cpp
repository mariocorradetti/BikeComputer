#include "gps_diagnostic.h"

namespace BikeGps {
HardwareSerial uart(1);
uint32_t bytes=0, lines=0, lastReport=0, lastByte=0;
uint32_t checksumOK=0, checksumBad=0, checksumMissing=0;
char line[160], command[40];
size_t used=0, cmdUsed=0;
bool collecting=false, recording=false, fsOK=false;
File logFile;
uint32_t started=0, lastSample=0, lastGga=0;
int satellites=-1, fixQuality=-1;
uint32_t ggaCount=0, gsvCount=0, overflowCount=0;
uint32_t gsvLast=0, gsvCycle=0;
int visible=-1, snr[33], pendingSnr[33];
bool gsvActive=false;
char rawGga[160]={}, rawGsv[160]={}, rawGsa[160]={};
char gsaCache[12][160]={};
uint32_t gsaSeen[12]={};
uint16_t gsaKey[12]={};
uint32_t firstFixMs=0;
bool firstFixSeen=false;
int powerMode=-1;
uint32_t lastFixTime=0, fixLostAt=0;
bool previousFix=false;
uint32_t fixLossCount=0;
float hdop=NAN, altitude=NAN;
double lat=NAN, lon=NAN;
extern const char* const path="/gps_diagnostic.csv";
float speedOverGroundKmh=NAN;
uint32_t lastRmc=0;
}
