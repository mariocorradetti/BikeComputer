package it.bikecomputer.app;

import android.app.Activity;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.*;
import android.view.ViewGroup;
import android.view.View;
import java.util.Locale;

final class LiveMap {
    private final Activity a;
    private final WebView map;
    private final TextView label;
    private boolean valid;
    private double lat, lon;
    private int sats=-1;
    private boolean ready;
    private String pendingTrack;
    LiveMap(Activity a) {
        this.a=a;
        label=new TextView(a);
        label.setTextColor(Dashboard.TEXT);
        label.setText("GPS non connesso");
        map=new WebView(a);
        map.getSettings().setJavaScriptEnabled(true);
        map.getSettings().setAllowFileAccess(false);
        map.getSettings().setAllowContentAccess(false);
        map.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView v, android.webkit.WebResourceRequest r) { return true; }
            @Override public void onPageFinished(WebView v,String url) { ready=true; if(pendingTrack!=null) showTrackJson(pendingTrack); else render(false); }
        });
        String html="<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
          +"<link rel='stylesheet' href='https://unpkg.com/leaflet@1.9.4/dist/leaflet.css'>"
          +"<style>html,body,#map{height:100%;margin:0;background:#172337}#msg{position:absolute;top:10px;left:10px;z-index:9999;background:white;padding:6px}</style>"
          +"<script src='https://unpkg.com/leaflet@1.9.4/dist/leaflet.js'></script></head>"
          +"<body><div id='map'></div><div id='msg'>Caricamento mappa…</div><script>"
          +"var m=null, marker=null, line=null, follow=true, last=null;"
          +"if(window.L){m=L.map('map').setView([41.9,12.5],13);"
          +"L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png',{maxZoom:19,attribution:'© OpenStreetMap contributors'}).addTo(m);"
          +"line=L.polyline([],{color:'#16bfa9',weight:5}).addTo(m);"
          +"m.on('dragstart',function(){follow=false});"
          +"document.getElementById('msg').style.display='none';}"
          +"else{document.getElementById('msg').textContent='Mappa non disponibile: verifica Internet e riapri la pagina.';}"
          +"function pos(lat,lon,record){if(!m)return;var p=[lat,lon];"
          +"if(!marker){marker=L.circleMarker(p,{radius:9,color:'#fff',weight:3,fillColor:'#1689ff',fillOpacity:1}).addTo(m);m.setView(p,16);}"
          +"else{marker.setLatLng(p);if(!m.hasLayer(marker))marker.addTo(m);}"
          +"if(follow)m.panTo(p);if(record&&(!last||last[0]!=lat||last[1]!=lon)){line.addLatLng(p);last=p;}if(!record)last=null;}"
          +"function lost(){if(marker&&m)m.removeLayer(marker);last=null;}"
          +"function center(){follow=true;if(m&&marker)m.setView(marker.getLatLng(),16);}"
          +"function clearTrack(){if(line)line.setLatLngs([]);last=null;}"
          +"function savedTrack(parts){if(!m||!line)return;line.setLatLngs(parts);last=null;var b=line.getBounds();if(b.isValid())m.fitBounds(b,{padding:[20,20],maxZoom:17});}"
          +"</script></body></html>";
        map.loadDataWithBaseURL("https://bikecomputer.local/",html,"text/html","UTF-8",null);
    }
    TextView status(){return label;}
    WebView view(){
        if(map.getParent()!=null) ((ViewGroup)map.getParent()).removeView(map);
        return map;
    }
    void update(boolean ok,double lat,double lon,int sats,boolean recording){
        this.valid=ok && Double.isFinite(lat) && Double.isFinite(lon) && Math.abs(lat)<=90 && Math.abs(lon)<=180;
        this.lat=lat;this.lon=lon;this.sats=sats;
        label.setText((valid?String.format(Locale.ITALY,"FIX GPS OK • %.6f, %.6f",lat,lon):"Ricerca satelliti")
            +"\nSatelliti: "+(sats<0?"—":String.valueOf(sats)));
        render(recording);
    }
    private void render(boolean recording){
        if(!ready)return;
        String js=valid?String.format(Locale.US,"pos(%.8f,%.8f,%s)",lat,lon,recording?"true":"false"):"lost()";
        map.evaluateJavascript(js,null);
    }
    void showTrack(org.json.JSONObject ride) {
        org.json.JSONArray parts=new org.json.JSONArray(), segment=null;
        org.json.JSONArray samples=ride.optJSONArray("samples");
        if(samples!=null) for(int i=0;i<samples.length();i++) {
            org.json.JSONObject sample=samples.optJSONObject(i);
            double lat=sample==null?Double.NaN:sample.optDouble("latitude",Double.NaN);
            double lon=sample==null?Double.NaN:sample.optDouble("longitude",Double.NaN);
            if(!Double.isFinite(lat)||!Double.isFinite(lon)||Math.abs(lat)>90||Math.abs(lon)>180) { segment=null; continue; }
            if(segment==null) { segment=new org.json.JSONArray(); parts.put(segment); }
            org.json.JSONArray point=new org.json.JSONArray();
            try { point.put(lat); point.put(lon); } catch(org.json.JSONException e) { segment=null; continue; }
            segment.put(point);
        }
        pendingTrack=parts.toString();
        label.setText(parts.length()==0?"Nessuna traccia GPS salvata":"Percorso registrato");
        if(ready) showTrackJson(pendingTrack);
    }
    private void showTrackJson(String json) {
        map.evaluateJavascript("savedTrack("+json+")",null);
    }
    void center(){if(ready) map.evaluateJavascript("center()",null);}
    void clearTrack(){if(ready) map.evaluateJavascript("clearTrack()",null);}
    void disconnected(){valid=false;label.setText("GPS non connesso");render(false);}
}
