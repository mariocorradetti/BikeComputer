package it.bikecomputer.app;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.content.res.ColorStateList;
import android.view.Gravity;
import android.view.View;
import android.widget.*;
import java.util.Locale;

/** Componenti grafici della dashboard. Nessuna dipendenza da librerie esterne. */
final class Dashboard {
    private final Activity a;
    static final int BG=0xff0b1220, CARD=0xff172337, TEXT=0xfff1f5f9, MUTED=0xff9aabc1, ACCENT=0xfffb923c;
    final LinearLayout root;
    final TextView status, speed, distance, time, altitude, grade, temp, pressure, humidity, ascent;
    final Button connect, history;
    final TextView weatherInfo;
    final SpeedDial dial;
    Dashboard(Activity a) {
        this.a=a;
        root=new LinearLayout(a); root.setOrientation(1); root.setBackgroundColor(BG);
        root.setPadding(dp(18),dp(22),dp(18),dp(24));
        TextView eyebrow=label("BIKE COMPUTER  /  LIVE",12,MUTED); root.addView(eyebrow);
        TextView title=label("Dashboard",32,TEXT); title.setTypeface(Typeface.DEFAULT,1); root.addView(title);
        status=label("Disconnesso",14,MUTED); root.addView(status);
        connect=button("Connetti",true); root.addView(connect);
        LinearLayout hero=panel(); root.addView(hero,params(-1,-2,16));
        FrameLayout gauge=new FrameLayout(a);
        hero.addView(gauge,new LinearLayout.LayoutParams(-1,dp(232)));
        dial=new SpeedDial(a); gauge.addView(dial,new FrameLayout.LayoutParams(-1,-1));
        LinearLayout readout=new LinearLayout(a); readout.setOrientation(1); readout.setGravity(Gravity.CENTER);
        gauge.addView(readout,new FrameLayout.LayoutParams(-1,-1));
        readout.addView(label("VELOCITÀ",13,MUTED));
        speed=label("—",48,ACCENT); speed.setTypeface(Typeface.DEFAULT,1); speed.setGravity(Gravity.CENTER); readout.addView(speed);
        readout.addView(label("km/h",16,MUTED));
        speed.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_NONE);
        LinearLayout row=row(); root.addView(row,params(-1,-2,12));
        distance=metric(row,"DISTANZA","km"); time=metric(row,"TEMPO","");
        row=row(); root.addView(row,params(-1,-2,10));
        altitude=metric(row,"QUOTA","m"); grade=metric(row,"PENDENZA","%");
        TextView section=label("Ambiente",22,TEXT); section.setTypeface(Typeface.DEFAULT,1); root.addView(section,params(-1,-2,20));
        row=row(); root.addView(row,params(-1,-2,10));
        temp=metric(row,"TEMPERATURA","°C"); pressure=metric(row,"PRESSIONE","hPa");
        row=row(); root.addView(row,params(-1,-2,10));
        humidity=metric(row,"UMIDITÀ","%"); ascent=metric(row,"SALITA +","m");
        weatherInfo=label("Meteo locale: —",15,MUTED); root.addView(weatherInfo,params(-1,-2,12));
        TextView note=label("Registrazione automatica dal ciclocomputer",13,MUTED); root.addView(note,params(-1,-2,18));
        history=button("Storico uscite",false); root.addView(history);
    }
    int dp(int n){return Math.round(n*a.getResources().getDisplayMetrics().density);}
    LinearLayout.LayoutParams params(int w,int h,int top){LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(w,h);p.topMargin=dp(top);return p;}
    GradientDrawable bg(int color,int radius){GradientDrawable g=new GradientDrawable();g.setColor(color);g.setCornerRadius(dp(radius));return g;}
    TextView label(String s,int size,int color){TextView t=new TextView(a);t.setText(s);t.setTextSize(size);t.setTextColor(color);return t;}
    LinearLayout panel(){LinearLayout p=new LinearLayout(a);p.setOrientation(1);p.setPadding(dp(18),dp(14),dp(18),dp(14));p.setBackground(bg(CARD,20));return p;}
    LinearLayout row(){LinearLayout r=new LinearLayout(a);r.setOrientation(0);return r;}
    TextView metric(LinearLayout row,String name,String unit){
        LinearLayout p=panel();LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,-2,1);lp.setMargins(dp(3),0,dp(3),0);row.addView(p,lp);
        int color=metricColor(name); p.addView(label(name,11,color));TextView v=label("—",26,color);v.setTypeface(Typeface.DEFAULT,1);p.addView(v);
        if(!unit.isEmpty())p.addView(label(unit,12,MUTED));return v;
    }
    private int metricColor(String name) {
        switch(name) {
            case "DISTANZA": return 0xff60a5fa;
            case "TEMPO": return 0xffc4b5fd;
            case "QUOTA": return 0xffa78bfa;
            case "PENDENZA": return 0xfffbbf24;
            case "TEMPERATURA": return 0xfffb923c;
            case "PRESSIONE": return 0xff38bdf8;
            case "UMIDITÀ": return 0xff22d3ee;
            case "SALITA +": return 0xff4ade80;
            default: return TEXT;
        }
    }
    Button button(String text,boolean primary){Button b=new Button(a);b.setText(text);b.setAllCaps(false);b.setTextColor(primary?BG:TEXT);b.setBackgroundTintList(ColorStateList.valueOf(primary?ACCENT:CARD));return b;}
    String fmt(String f,float v){return Float.isFinite(v)?String.format(Locale.ITALY,f,v):"—";}
    void ride(float s,float d,long sec,float alt,float g){
        dial.setSpeed(s);speed.setText(fmt("%.1f",s));distance.setText(fmt("%.2f",d));
        time.setText(String.format(Locale.ITALY,"%02d:%02d:%02d",sec/3600,sec/60%60,sec%60));
        altitude.setText(fmt("%.1f",alt));grade.setText(fmt("%.1f",g));
    }
    void environment(float t,float p,float h,float a){temp.setText(fmt("%.1f",t));pressure.setText(fmt("%.1f",p));humidity.setText(fmt("%.1f",h));ascent.setText(fmt("%.0f",a));}
    void weather(float sea,float dew,float trend,int status){
        String state=status==2?"Pressione in calo":status==3?"Pressione in aumento":status==1?"Pressione stabile":"Trend non disponibile";
        weatherInfo.setText("Meteo locale (stima)\nPressione al mare: "+fmt("%.1f",sea)+" hPa\nPunto di rugiada: "+fmt("%.1f",dew)+" °C\nVariazione 3h: "+fmt("%.1f",trend)+" hPa\n"+state);
    }
    void clear(){dial.setSpeed(0);weatherInfo.setText("Meteo locale: —");speed.setText("—");distance.setText("—");time.setText("—");altitude.setText("—");grade.setText("—");environment(Float.NaN,Float.NaN,Float.NaN,Float.NaN);}
}
