package it.bikecomputer.app;

import android.content.Context;
import android.graphics.*;
import android.view.View;
import android.widget.*;
import android.app.AlertDialog;
import org.json.*;
import java.util.Locale;

// Grafici locali Android: una serie per variabile, asse X = tempo attivo.
// Le chiavi corrispondono ai campioni JSON salvati da SessionStore.
public final class RideCharts {
    private static final String[] KEYS = {"speedKmh","distanceKm","altitudeM","gradePct","temperatureC","pressureHpa","humidityPct","ascentM"};
    private static final int[] COLORS = {0xff43e0c2,0xff60a5fa,0xffa78bfa,0xfffbbf24,0xfffb923c,0xff38bdf8,0xff22d3ee,0xff4ade80};
    private static final String[] NAMES = {"Velocità (km/h)","Distanza (km)","Quota (m)","Pendenza (%)","Temperatura (°C)","Pressione (hPa)","Umidità (%)","Dislivello positivo (m)"};
    private static int dp(Context c, int n) { return Math.round(n*c.getResources().getDisplayMetrics().density); }
    public static void show(Context c, JSONObject ride) {
        JSONArray samples = ride.optJSONArray("samples");
        ScrollView scroll = new ScrollView(c);
        LinearLayout body = new LinearLayout(c);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setBackgroundColor(Dashboard.BG);
        body.setPadding(dp(c,12),dp(c,8),dp(c,12),dp(c,8));
        scroll.addView(body);
        long seconds = ride.optLong("durationMs")/1000;
        TextView summary = new TextView(c);
        summary.setTextSize(17);
        summary.setTextColor(Dashboard.ACCENT);
        summary.setText(String.format(Locale.ITALY,"%.2f km  •  %02d:%02d:%02d\nMedia %.1f km/h  •  Max %.1f km/h",
            ride.optDouble("distanceKm"),seconds/3600,seconds/60%60,seconds%60,
            ride.optDouble("averageSpeedKmh"),ride.optDouble("maxSpeedKmh")));
        body.addView(summary);
        TextView detail = new TextView(c); detail.setTextColor(Dashboard.TEXT); detail.setTextSize(15);
        detail.setPadding(0,dp(c,12),0,dp(c,8)); detail.setText(RideStats.compute(ride).describe()); body.addView(detail);
        if (samples == null || samples.length()==0) {
            TextView empty = new TextView(c); empty.setTextColor(Dashboard.MUTED); empty.setText("Nessun campione registrato."); body.addView(empty);
        } else for (int i=0;i<KEYS.length;i++) {
            TextView title = new TextView(c); title.setTextSize(18); title.setTextColor(COLORS[i]); title.setText(NAMES[i]);
            title.setPadding(0,dp(c,18),0,0); body.addView(title);
            body.addView(new Plot(c,samples,KEYS[i],COLORS[i]),new LinearLayout.LayoutParams(-1,dp(c,180)));
        }
        new AlertDialog.Builder(c).setTitle("Riepilogo attività").setView(scroll).setPositiveButton("Chiudi",null).show();
    }
    private static final class Plot extends View {
        final JSONArray samples; final String key; final int color;
        final Paint p = new Paint(1);
        Plot(Context c, JSONArray s, String k, int color) { super(c); samples=s; key=k; this.color=color; }
        @Override protected void onDraw(Canvas c) {
            super.onDraw(c);
            float d=getResources().getDisplayMetrics().density;
            float left=54*d, right=getWidth()-10*d, top=12*d, bottom=getHeight()-28*d;
            if (right<=left || bottom<=top) return;
            double min=Double.POSITIVE_INFINITY,max=Double.NEGATIVE_INFINITY; long end=0;
            for(int i=0;i<samples.length();i++) {
                JSONObject o=samples.optJSONObject(i); if(o==null) continue;
                double v=o.optDouble(key,Double.NaN);
                if(Double.isFinite(v)) { min=Math.min(min,v); max=Math.max(max,v); }
                end=Math.max(end,o.optLong("elapsedMs"));
            }
            p.setTextSize(11*d); p.setColor(0xffa5b4c8);
            if(!Double.isFinite(min)) { c.drawText("Nessun dato",left,top+20*d,p); return; }
            if(max==min) { min-=0.5; max+=0.5; }
            for(int i=0;i<=4;i++) {
                float y=bottom-(bottom-top)*i/4f;
                p.setColor(0xff34465d); p.setStrokeWidth(0.7f*d); c.drawLine(left,y,right,y,p);
                p.setColor(0xffa5b4c8); p.setTextAlign(Paint.Align.RIGHT);
                c.drawText(String.format(Locale.ITALY,"%.1f",min+(max-min)*i/4),left-4*d,y+4*d,p);
            }
            p.setTextAlign(Paint.Align.LEFT); c.drawText("0",left,bottom+17*d,p);
            p.setTextAlign(Paint.Align.RIGHT); c.drawText(String.format(Locale.ITALY,"%.1f min",end/60000.0),right,bottom+17*d,p);
            Path line=new Path(); boolean connected=false;
            for(int i=0;i<samples.length();i++) {
                JSONObject o=samples.optJSONObject(i); if(o==null) { connected=false; continue; }
                double v=o.optDouble(key,Double.NaN);
                if(!Double.isFinite(v)) { connected=false; continue; }
                float x=left+(right-left)*(float)(o.optLong("elapsedMs")/(double)Math.max(1,end));
                float y=bottom-(bottom-top)*(float)((v-min)/(max-min));
                if(!connected) { line.moveTo(x,y); connected=true; } else line.lineTo(x,y);
                p.setColor(color); c.drawCircle(x,y,1.3f*d,p);
            }
            p.setColor(color); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(1.7f*d); c.drawPath(line,p); p.setStyle(Paint.Style.FILL);
        }
    }
}
