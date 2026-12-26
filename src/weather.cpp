#include <Arduino.h>
#include <math.h>
#include "weather.h"
#include "environment_sensor.h"
#include "bike_computer.h"
extern bool gpsHasFix();
extern float gpsAltitudeValue(), gpsHdop();
float weatherSeaPressure=NAN, weatherTrend3h=NAN, weatherDewPoint=NAN;
int weatherStatus=0;
float weatherTrendCurrent=NAN;
int weatherTrendMinutes=0;
namespace {
struct Sample { uint32_t minute; float p; };
Sample history[181];
unsigned count=0, head=0;
uint32_t lastMinute=UINT32_MAX, lastGood=0;
float filtered=NAN;
void clearTrend() {
    count=head=0; lastMinute=UINT32_MAX; filtered=NAN;
    weatherSeaPressure=weatherTrend3h=weatherTrendCurrent=NAN; weatherStatus=0; weatherTrendMinutes=0;
}
}
void updateWeather() {
    const uint32_t now=millis();
    weatherDewPoint=NAN;
    if (environmentValid && isfinite(humidity) && humidity>0 && humidity<=100 &&
        isfinite(temperature) && temperature>-80 && temperature<80) {
        float g=logf(humidity/100.0f)+17.62f*temperature/(243.12f+temperature);
        weatherDewPoint=243.12f*g/(17.62f-g);
    }
    float h=gpsAltitudeValue(), hdop=gpsHdop();
    // GGA altitude is orthometric (MSL). HDOP is a horizontal quality proxy.
    if (!environmentValid || !gpsHasFix() || !isfinite(h) || !isfinite(hdop) ||
        hdop>=2 || hdop<=0 || !isfinite(pressure) || pressure<300 || pressure>1100 ||
        h < -500 || h > 9000) {
        if (lastGood && now-lastGood>10000) { clearTrend(); lastGood=0; }
        weatherSeaPressure=weatherTrend3h=weatherTrendCurrent=NAN; weatherStatus=0; weatherTrendMinutes=0;
        return;
    }
    if (lastGood && now-lastGood>10000) clearTrend();
    lastGood=now;
    // Approximate standard-atmosphere reduction to sea level.
    float p=pressure*powf(1.0f-0.0065f*h/288.15f,-5.25588f);
    if (!isfinite(p) || p<800 || p>1150) { clearTrend(); return; }
    if (!isfinite(filtered)) filtered=p;
    else filtered+=0.08f*(p-filtered);
    weatherSeaPressure=filtered;
    uint32_t minute=now/60000UL;
    if (minute!=lastMinute) {
        lastMinute=minute;
        history[head]={minute,filtered};
        head=(head+1)%181;
        if(count<181) ++count;
    }
    weatherTrend3h=weatherTrendCurrent=NAN; weatherStatus=0; weatherTrendMinutes=0;
    // Prefer the longest complete window. Thresholds include a noise floor.
    const unsigned windows[]={180,60,30,15,5};
    for(unsigned w:windows) {
        for(unsigned i=0;i<count;i++) {
            const Sample &sample=history[(head+181-count+i)%181];
            uint32_t age=minute-sample.minute;
            if(age==w) {
                float delta=filtered-sample.p;
                if(w==180) weatherTrend3h=delta;
                weatherTrendCurrent=delta;
                weatherTrendMinutes=w;
                float threshold=fmaxf(0.5f,2.0f*w/180.0f);
                weatherStatus=delta<=-threshold?2:delta>=threshold?3:1;
                return;
            }
        }
    }
}
