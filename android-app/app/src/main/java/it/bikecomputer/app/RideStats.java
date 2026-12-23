package it.bikecomputer.app;
import org.json.*;
import java.util.Locale;

/** Statistics derived locally from recorded samples; no device changes required. */
public final class RideStats {
    public static final class Details {
        public double maxAltitude=Double.NaN, maxGrade=Double.NaN, minGrade=Double.NaN;
        public double ascent=Double.NaN, descent=Double.NaN, movingSeconds, stoppedSeconds;
        public double movingKm, uphillKm, downhillKm, flatKm;
        public String describe() {
            return String.format(Locale.ITALY,
                "IN MOVIMENTO\nTempo stimato: %s  •  Media: %s\nFermo stimato: %s\n\nALTIMETRIA\nQuota massima: %s\nSalita: %s  •  Discesa: %s\nPendenza max: %s  •  min: %s\n\nPERCORSO\nSalita: %.2f km  •  Discesa: %.2f km\nPianura: %.2f km",
                time(movingSeconds),movingSeconds>0?String.format(Locale.ITALY,"%.1f km/h",movingKm*3600/movingSeconds):"—",
                time(stoppedSeconds),value(maxAltitude,"m"),value(ascent,"m"),value(descent,"m"),
                value(maxGrade,"%"),value(minGrade,"%"),uphillKm,downhillKm,flatKm);
        }
    }
    private static String value(double v,String unit) {
        return Double.isFinite(v)?String.format(Locale.ITALY,"%.1f %s",v,unit):"—";
    }
    private static String time(double s) {
        long n=Math.round(s); return String.format(Locale.ITALY,"%02d:%02d:%02d",n/3600,n/60%60,n%60);
    }
    public static Details compute(JSONObject ride) {
        Details d=new Details(); JSONArray a=ride.optJSONArray("samples");
        if(a==null || a.length()==0) return d;
        double up=0,down=0; boolean altitudeSeen=false, sensorSeen=false;
        double lastAlt=Double.NaN,lastAscent=Double.NaN;
        JSONObject prev=null;
        for(int i=0;i<a.length();i++) {
            JSONObject s=a.optJSONObject(i); if(s==null) { prev=null; lastAlt=Double.NaN; lastAscent=Double.NaN; continue; }
            double alt=s.optDouble("altitudeM",Double.NaN), grade=s.optDouble("gradePct",Double.NaN);
            double asc=s.optDouble("ascentM",Double.NaN);
            if(Double.isFinite(alt)) {
                d.maxAltitude=Double.isFinite(d.maxAltitude)?Math.max(d.maxAltitude,alt):alt;
                if(Double.isFinite(lastAlt)) { double delta=alt-lastAlt; if(delta>0) up+=delta; else down-=delta; }
                altitudeSeen=true;
            }
            if(Double.isFinite(grade)) {
                d.maxGrade=Double.isFinite(d.maxGrade)?Math.max(d.maxGrade,grade):grade;
                d.minGrade=Double.isFinite(d.minGrade)?Math.min(d.minGrade,grade):grade;
            }
            if(Double.isFinite(asc)) { if(!sensorSeen) { d.ascent=0; sensorSeen=true; }
                if(Double.isFinite(lastAscent) && asc>=lastAscent) d.ascent+=asc-lastAscent;
            }
            if(prev!=null) {
                double dt=(s.optLong("elapsedMs")-prev.optLong("elapsedMs"))/1000.0;
                double dist=s.optDouble("distanceKm",Double.NaN)-prev.optDouble("distanceKm",Double.NaN);
                double speed=prev.optDouble("speedKmh",Double.NaN);
                double g=prev.optDouble("gradePct",Double.NaN);
                if(dt>0 && Double.isFinite(speed)) {
                    if(speed>=1.0) { d.movingSeconds+=dt; if(dist>=0 && Double.isFinite(dist)) d.movingKm+=dist; }
                    else d.stoppedSeconds+=dt;
                }
                if(dist>=0 && Double.isFinite(dist) && Double.isFinite(g)) {
                    if(g>1) d.uphillKm+=dist; else if(g< -1) d.downhillKm+=dist; else d.flatKm+=dist;
                }
            }
            lastAlt=alt; lastAscent=asc; prev=s;
        }
        if(!sensorSeen && altitudeSeen) d.ascent=up;
        if(altitudeSeen) d.descent=down;
        return d;
    }
}
