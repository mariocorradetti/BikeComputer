package it.bikecomputer.app;

import android.Manifest;
import android.app.Activity;
import android.os.Bundle;
import android.os.Build;
import android.os.ParcelUuid;
import android.content.pm.PackageManager;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.widget.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.UUID;
import java.util.Collections;
import java.util.Locale;

public class MainActivity extends Activity {
    // UUID e formato devono coincidere con il firmware.
    private static final UUID SERVICE = UUID.fromString("7e8a0001-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID DATA = UUID.fromString("7e8a0002-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID GPS = UUID.fromString("7e8a0006-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID GPS_DIAG = UUID.fromString("7e8a0007-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID GPS_SIGNAL = UUID.fromString("7e8a0008-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID GPS_RAW = UUID.fromString("7e8a000a-6f43-4b9e-9f62-4b696b65434f");
    private TextView rawGpsView;
    private TextView constellationView;
    private String rawGga="—", rawGsv="—", rawGsa="—";
    private final StringBuilder rawBuffer=new StringBuilder();
    private int rawSeq=-1, rawKind=-1, rawNext=0;
    private static final UUID GPS_DETAIL = UUID.fromString("7e8a0009-6f43-4b9e-9f62-4b696b65434f");
    private String gpsDetailText="Dettaglio satelliti: —";
    private String gpsSignalText="Segnale GPS: —";
    private TextView gpsDiagView;
    private String gpsDiagText="Diagnostica GPS non disponibile";
    private long gpsDiagTime;
    private int lastGpsFix = -1;
    private String gpsEvents = "";
    private TextView gpsEventsView;
    private void gpsEvent(String event) {
        String stamp=java.text.DateFormat.getDateTimeInstance().format(new java.util.Date());
        gpsEvents=stamp+" · "+event+"\n"+gpsEvents;
        if(gpsEvents.length()>6000) gpsEvents=gpsEvents.substring(0,6000);
        getSharedPreferences("gps_debug",0).edit().putString("events",gpsEvents).apply();
        if(page==3 && gpsEventsView!=null) gpsEventsView.setText(gpsEvents);
    }
    private LiveMap liveMap;
    private static final UUID WEATHER = UUID.fromString("7e8a000b-6f43-4b9e-9f62-4b696b65434f");
    private static final UUID ALT_DIAG = UUID.fromString("7e8a000c-6f43-4b9e-9f62-4b696b65434f");
    private TextView altitudeDiagView;
    private String altitudeDiagText="Diagnostica quota: —";
    private String altitudeBaseText="Diagnostica quota: —", qnhDiagText="QNH stimato: —";
    private String vdopText="—";
    private long vdopTime=-1;
    private static final UUID ENV = UUID.fromString("7e8a0003-6f43-4b9e-9f62-4b696b65434f");
    private volatile float envTemp = Float.NaN, envPressure = Float.NaN, envHumidity = Float.NaN, envAscent = Float.NaN;
    private volatile long envTime;
    private static final UUID CCC = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    // Latest GPS fix received over BLE, independent of map visibility.
    private double trackLat=Double.NaN, trackLon=Double.NaN;
    private long trackGpsTime=-1;
    private TextView status;
    private Dashboard dashboard;
    private LinearLayout pages, navigation;
    private ScrollView scroll;
    private int page = 0;
    private Button connect;
    private boolean scanning;
    private SessionStore sessions;
    private Button record, pause, finish, history;
    private boolean storageErrorShown;
    private int scanGeneration;
    private boolean reconnectEnabled;
    private int reconnectGeneration, reconnectAttempts;
    private boolean destroyed;
    private void scheduleReconnect() {
        if (!reconnectEnabled || destroyed) return;
        int generation=++reconnectGeneration;
        int delay=Math.min(30000, 2000 * (1 << Math.min(reconnectAttempts++,4)));
        status.setText("Connessione persa · nuovo tentativo tra "+(delay/1000)+" s");
        connect.setText("Annulla");
        connect.postDelayed(() -> {
            if (!destroyed && reconnectEnabled && generation==reconnectGeneration && gatt==null && !scanning) startScan();
        },delay);
    }
    // Limita il lavoro grafico; le notifiche e i campioni restano indipendenti.
    private long lastDashboardUi, lastEnvUi, lastMapUi, lastDiagUi, lastRawUi;
    private static final long UI_INTERVAL_MS = 500;
    private boolean uiDue(long last) {
        return android.os.SystemClock.elapsedRealtime() - last >= UI_INTERVAL_MS;
    }
    private void refreshGpsDiagnostics() {
        if (page != 3 || gpsDiagView == null || !uiDue(lastDiagUi)) return;
        lastDiagUi = android.os.SystemClock.elapsedRealtime();
        gpsDiagView.setText(gpsDiagText+"\n"+gpsSignalText+"\n"+gpsDetailText+"\nVDOP: "+(vdopTime>=0 && android.os.SystemClock.elapsedRealtime()-vdopTime<8000?vdopText:"—"));
    }
    private long lastRideTime = -1;
    private boolean lastRunning;
    private boolean receivedState;
    private RideSync rideSync;
    private boolean archiveReady;
    private Button syncButton;
    private TextView syncStatus;
    private ProgressBar syncProgress;
    private int archivePercent; private String archiveMessage="";

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        gpsEvents=getSharedPreferences("gps_debug",0).getString("events","");
        sessions = new SessionStore(this);
        rideSync = new RideSync(sessions, new RideSync.Listener() {
            public void status(String message) { archiveMessage=message; status.setText(message); if(syncStatus!=null) syncStatus.setText(message); }
            public void progress(int percent) { archivePercent=percent; if(syncProgress!=null) syncProgress.setProgress(percent); }
            public void finished() { if (page == 1) showPage(1); }
        });
        liveMap = new LiveMap(this);
        dashboard = new Dashboard(this);
        status = dashboard.status;
        connect = dashboard.connect;
        history = dashboard.history;
        getWindow().setStatusBarColor(Dashboard.BG);
        getWindow().setNavigationBarColor(Dashboard.BG);
        connect.setOnClickListener(v -> {
            if (gatt != null || scanning || reconnectEnabled) stopConnection();
            else { reconnectEnabled=true; reconnectAttempts=0; requestConnection(); }
        });
        // I comandi di registrazione restano sul ciclocomputer.
        record = new Button(this); pause = new Button(this); finish = new Button(this);
        record.setOnClickListener(v -> {
            try { sessions.start(); storageErrorShown = false; updateSessionButtons(); }
            catch (Exception e) { storageError(e); }
        });
        pause.setOnClickListener(v -> {
            try { if (sessions.paused()) sessions.resume(); else sessions.pause(); updateSessionButtons(); }
            catch (Exception e) { storageError(e); }
        });
        finish.setOnClickListener(v -> {
            try {
                sessions.finish(); updateSessionButtons();
                java.util.List<org.json.JSONObject> saved = sessions.list();
                if (!saved.isEmpty()) RideCharts.show(this, saved.get(0));
            }
            catch (Exception e) { storageError(e); }
        });
        history.setOnClickListener(v -> showHistory());
        updateSessionButtons();
        // Navigazione inferiore fissa: il contenuto centrale può scorrere.
        LinearLayout shell = new LinearLayout(this);
        shell.setOrientation(1); shell.setBackgroundColor(Dashboard.BG);
        scroll = new ScrollView(this); scroll.setFillViewport(true);
        shell.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        navigation = new LinearLayout(this);
        navigation.setBackgroundColor(Dashboard.CARD);
        shell.addView(navigation);
        // Splash applicativa: nessuna modifica allo storico o alla connessione BLE.
        android.widget.FrameLayout root = new android.widget.FrameLayout(this);
        root.addView(shell, new android.widget.FrameLayout.LayoutParams(-1,-1));
        setContentView(root);
        showPage(0);
        showBrandSplash(root);
    }

    private void showBrandSplash(android.widget.FrameLayout root) {
        android.widget.LinearLayout splash = new android.widget.LinearLayout(this);
        splash.setOrientation(android.widget.LinearLayout.VERTICAL);
        splash.setGravity(android.view.Gravity.CENTER);
        splash.setBackgroundColor(0xff101010);
        splash.setClickable(true);
        android.widget.ImageView logo = new android.widget.ImageView(this);
        logo.setImageResource(R.drawable.bike_logo);
        logo.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
        splash.addView(logo, new android.widget.LinearLayout.LayoutParams(dashboard.dp(180),dashboard.dp(180)));
        TextView brand = dashboard.label("BIKE COMPUTER",28,0xffffffff);
        brand.setGravity(android.view.Gravity.CENTER);
        brand.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        splash.addView(brand);
        TextView motto = dashboard.label("Vai forte!",18,0xffe52330);
        motto.setGravity(android.view.Gravity.CENTER);
        splash.addView(motto);
        root.addView(splash,new android.widget.FrameLayout.LayoutParams(-1,-1));
        splash.postDelayed(() -> root.removeView(splash),1500);
    }

    private void showPage(int index) {
        page = index;
        navigation.removeAllViews();
        String[] names = {"Dashboard", "Uscite", "Statistiche", "Impostazioni", "Mappa"};
        String[] icons = {"◉", "▤", "▥", "⚙", "◎"};
        for (int i=0; i<names.length; i++) {
            final int target=i;
            LinearLayout tab = new LinearLayout(this); tab.setOrientation(1);
            tab.setGravity(android.view.Gravity.CENTER);
            tab.setPadding(0,dashboard.dp(8),0,dashboard.dp(8));
            int color = i==index ? Dashboard.ACCENT : Dashboard.MUTED;
            TextView icon=dashboard.label(icons[i],22,color); icon.setGravity(17); tab.addView(icon);
            TextView label=dashboard.label(names[i],11,color); label.setGravity(17); tab.addView(label);
            tab.setContentDescription(names[i]); tab.setSelected(i==index);
            tab.setOnClickListener(v -> showPage(target));
            navigation.addView(tab,new LinearLayout.LayoutParams(0,-2,1));
        }
        if (scroll.getChildCount()>0) scroll.removeAllViews();
        if (index==0) scroll.addView(dashboard.root);
        else {
            LinearLayout content=new LinearLayout(this); content.setOrientation(1);
            content.setPadding(dashboard.dp(18),dashboard.dp(22),dashboard.dp(18),dashboard.dp(20));
            content.addView(dashboard.label(names[index],32,Dashboard.TEXT));
            if (index==4) {
                content.addView(liveMap.status());
                content.addView(liveMap.view(), new LinearLayout.LayoutParams(-1,dashboard.dp(440)));
                Button center=dashboard.button("Centra sulla posizione",true);
                center.setOnClickListener(v -> liveMap.center()); content.addView(center);
            } else if (index==1) {
                content.addView(dashboard.label("Archivio locale delle attività",15,Dashboard.MUTED));
                syncButton=dashboard.button(rideSync.busy() ? "Sincronizzazione in corso…" : "Sincronizza BikeComputer",true);
                syncButton.setEnabled(!rideSync.busy());
                syncButton.setOnClickListener(v -> {
                    if (rideSync.busy()) return;
                    if (gatt==null) {
                        new android.app.AlertDialog.Builder(this).setTitle("BikeComputer non connesso")
                            .setMessage("Apri Dashboard e connetti il ciclocomputer via Bluetooth, poi torna in Uscite.")
                            .setPositiveButton("Vai alla dashboard",(d,w)->showPage(0))
                            .setNegativeButton("Chiudi",null).show(); return;
                    }
                    if (!archiveReady) {
                        new android.app.AlertDialog.Builder(this).setTitle("Archivio BLE non disponibile")
                            .setMessage("Verifica che il firmware del BikeComputer sia aggiornato alla versione con sincronizzazione. Disconnetti e riconnetti il dispositivo. Se il problema persiste, serve il log seriale del ciclocomputer.")
                            .setPositiveButton("OK",null).show(); return;
                    }
                    BluetoothGattService svc=gatt.getService(SERVICE);
                    BluetoothGattCharacteristic cmd=svc==null?null:svc.getCharacteristic(RideSync.COMMAND);
                    if (cmd==null) return;
                    syncButton.setEnabled(false); rideSync.start(gatt,cmd); showPage(1);
                });
                content.addView(syncButton);
                syncProgress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal);
                syncProgress.setMax(100); syncProgress.setProgress(archivePercent);
                syncProgress.setVisibility(rideSync.busy()?android.view.View.VISIBLE:android.view.View.GONE);
                content.addView(syncProgress,dashboard.params(-1,-2,6));
                syncStatus=dashboard.label(rideSync.busy()?archiveMessage:(archiveMessage.isEmpty()?(archiveReady ? "Archivio BLE pronto" : "Archivio BLE non connesso"):archiveMessage),14,Dashboard.MUTED);
                content.addView(syncStatus);
                Button clear=dashboard.button("Pulisci uscite su BikeComputer",false);
                clear.setEnabled(!rideSync.busy());
                clear.setOnClickListener(v -> {
                    if (gatt==null || !archiveReady) {
                        new android.app.AlertDialog.Builder(this).setTitle("BikeComputer non connesso")
                            .setMessage("Connetti il dispositivo dalla dashboard prima di pulire l'archivio.")
                            .setPositiveButton("OK",null).show(); return;
                    }
                    if (rideSync.busy()) return;
                    new android.app.AlertDialog.Builder(this).setTitle("Pulisci archivio ESP32")
                        .setMessage("Eliminare definitivamente tutte le uscite concluse sul BikeComputer? Le uscite non sincronizzate andranno perse. Lo storico sul telefono e l'uscita in corso non verranno eliminati.")
                        .setNegativeButton("Annulla",null)
                        .setPositiveButton("Elimina sul dispositivo",(d,w)->{
                            BluetoothGattService svc=gatt==null?null:gatt.getService(SERVICE);
                            BluetoothGattCharacteristic cmd=svc==null?null:svc.getCharacteristic(RideSync.COMMAND);
                            if (cmd==null || !archiveReady || rideSync.busy()) return;
                            rideSync.deleteAll(gatt,cmd); showPage(1);
                        }).show();
                });
                content.addView(clear);
                Button backup=dashboard.button("Esporta backup storico",false);
                backup.setOnClickListener(v -> chooseBackup(true));
                content.addView(backup);
                Button restore=dashboard.button("Ripristina backup storico",false);
                restore.setOnClickListener(v -> chooseBackup(false));
                content.addView(restore);
                content.addView(dashboard.label("Connetti il dispositivo dalla dashboard. Le uscite vengono rimosse dal dispositivo solo dopo verifica e salvataggio.",13,Dashboard.MUTED));
                Button open=dashboard.button("Apri storico uscite",true);
                open.setOnClickListener(v -> showHistory()); content.addView(open);
                for (org.json.JSONObject o:sessions.list()) {
                    if (!o.has("end")) continue;
                    String name=o.optString("name","");
                    if (name.isEmpty()) name=java.text.DateFormat.getDateTimeInstance().format(new java.util.Date(o.optLong("start")));
                    LinearLayout card=dashboard.panel();
                    card.addView(dashboard.label(name,19,Dashboard.TEXT));
                    card.addView(dashboard.label(String.format(Locale.ITALY,"%.2f km  •  %.1f km/h max",o.optDouble("distanceKm"),o.optDouble("maxSpeedKmh")),14,Dashboard.MUTED));
                    // La scheda apre direttamente la mappa dell'uscita.
                    card.setOnClickListener(v -> showSavedMap(o));
                    Button map=dashboard.button("Mappa percorso",true);
                    map.setOnClickListener(v -> showSavedMap(o)); card.addView(map);
                    Button charts=dashboard.button("Grafici",false);
                    charts.setOnClickListener(v -> RideCharts.show(this,o)); card.addView(charts);
                    Button rename=dashboard.button("Rinomina",false);
                    rename.setOnClickListener(v -> renameActivity(o)); card.addView(rename);
                    Button remove=dashboard.button("Elimina",false);
                    remove.setOnClickListener(v -> confirmDelete(o.optString("id"))); card.addView(remove);
                    content.addView(card,dashboard.params(-1,-2,10));
                }
            } else if (index==2) {
                int n=0; double km=0, max=0; long duration=0;
                for (org.json.JSONObject o:sessions.list()) if(o.has("end")) {
                    n++; km+=o.optDouble("distanceKm",0); duration+=o.optLong("durationMs");
                    max=Math.max(max,o.optDouble("maxSpeedKmh",0));
                }
                LinearLayout card=dashboard.panel();
                card.addView(dashboard.label("Totale attività",16,Dashboard.MUTED));
                card.addView(dashboard.label(String.valueOf(n),36,Dashboard.ACCENT));
                card.addView(dashboard.label(String.format(Locale.ITALY,"Distanza totale: %.2f km\nTempo attivo: %d h %02d min\nRecord velocità: %.1f km/h",km,duration/3600000,duration/60000%60,max),18,Dashboard.TEXT));
                content.addView(card,dashboard.params(-1,-2,14));
                content.addView(dashboard.label("Statistiche delle uscite concluse salvate sul telefono.",14,Dashboard.MUTED));
                java.util.Calendar week=java.util.Calendar.getInstance();
                week.set(java.util.Calendar.DAY_OF_WEEK,week.getFirstDayOfWeek());
                week.set(java.util.Calendar.HOUR_OF_DAY,0); week.set(java.util.Calendar.MINUTE,0);
                week.set(java.util.Calendar.SECOND,0); week.set(java.util.Calendar.MILLISECOND,0);
                java.util.Calendar month=java.util.Calendar.getInstance();
                month.set(java.util.Calendar.DAY_OF_MONTH,1); month.set(java.util.Calendar.HOUR_OF_DAY,0);
                month.set(java.util.Calendar.MINUTE,0); month.set(java.util.Calendar.SECOND,0); month.set(java.util.Calendar.MILLISECOND,0);
                addPeriod(content,"Questa settimana",week.getTimeInMillis());
                addPeriod(content,"Questo mese",month.getTimeInMillis());
                java.util.Calendar year=java.util.Calendar.getInstance();
                year.set(java.util.Calendar.DAY_OF_YEAR,1); year.set(java.util.Calendar.HOUR_OF_DAY,0);
                year.set(java.util.Calendar.MINUTE,0); year.set(java.util.Calendar.SECOND,0); year.set(java.util.Calendar.MILLISECOND,0);
                addPeriod(content,"Quest'anno",year.getTimeInMillis());
                double longest=0, highest=Double.NaN, climb=0;
                for(org.json.JSONObject o:sessions.list()) if(o.has("end")) {
                    longest=Math.max(longest,o.optDouble("distanceKm",0));
                    RideStats.Details d=RideStats.compute(o);
                    if(Double.isFinite(d.maxAltitude)) highest=Double.isFinite(highest)?Math.max(highest,d.maxAltitude):d.maxAltitude;
                    if(Double.isFinite(d.ascent)) climb+=d.ascent;
                }
                LinearLayout records=dashboard.panel();
                records.addView(dashboard.label("Record e dislivello",20,0xff4ade80));
                records.addView(dashboard.label(String.format(Locale.ITALY,"Uscita più lunga: %.2f km\nSalita totale: %.0f m",longest,climb),16,Dashboard.TEXT));
                records.addView(dashboard.label(Double.isFinite(highest)?String.format(Locale.ITALY,"Quota massima: %.0f m",highest):"Quota massima: —",16,Dashboard.TEXT));
                content.addView(records,dashboard.params(-1,-2,10));
            } else {
                Button sd=dashboard.button("Gestione scheda SD",true);
                sd.setEnabled(!rideSync.busy());
                sd.setOnClickListener(v -> openSdBrowser());
                content.addView(sd);
                content.addView(dashboard.label("Diagnostica GPS",20,Dashboard.TEXT));
                gpsDiagView=dashboard.label(gpsDiagText+"\n"+gpsSignalText+"\n"+gpsDetailText+"\nVDOP: —",16,Dashboard.TEXT);
                content.addView(gpsDiagView);
                constellationView=dashboard.label(constellationSummary(),18,Dashboard.MUTED);
                content.addView(constellationView);
                content.addView(dashboard.label("Eventi GPS · telefono",20,Dashboard.TEXT));
                TextView events=dashboard.label(gpsEvents.isEmpty()?"Nessun evento":gpsEvents,14,Dashboard.MUTED);
                gpsEventsView=events; events.setTextIsSelectable(true); content.addView(events);
                Button clearGps=dashboard.button("Cancella eventi GPS",false);
                clearGps.setOnClickListener(v->{ gpsEvents=""; getSharedPreferences("gps_debug",0).edit().remove("events").apply(); events.setText("Nessun evento"); });
                content.addView(clearGps);
                altitudeDiagView=dashboard.label(altitudeDiagText,16,Dashboard.TEXT);
                content.addView(altitudeDiagView);
                content.addView(dashboard.label("RAW GPS · NMEA originali",20,Dashboard.TEXT));
                rawGpsView=dashboard.label("GGA: "+rawGga+"\nGSV: "+rawGsv+"\nGSA: "+rawGsa+"\n"+constellationLabel(rawGsa),14,Dashboard.TEXT);
                rawGpsView.setTextIsSelectable(true);
                content.addView(rawGpsView);
                content.addView(dashboard.label("Tempo primo fix dall'avvio del dispositivo. HDOP più basso indica geometria migliore.",13,Dashboard.MUTED));
                content.addView(dashboard.label("Connessione Bluetooth",20,Dashboard.TEXT));
                content.addView(dashboard.label("La connessione è gestita dalla dashboard.",15,Dashboard.MUTED));
                Button open=dashboard.button("Vai alla dashboard",true);
                open.setOnClickListener(v -> showPage(0)); content.addView(open);
            }
            scroll.addView(content);
        }
        scroll.scrollTo(0,0);
    }

    private void openSdBrowser() {
        if (rideSync.busy()) return;
        BluetoothGattService svc=gatt==null?null:gatt.getService(SERVICE);
        BluetoothGattCharacteristic cmd=svc==null?null:svc.getCharacteristic(RideSync.COMMAND);
        if (cmd==null || !archiveReady) {
            new android.app.AlertDialog.Builder(this).setTitle("Scheda SD")
                .setMessage("Connetti il BikeComputer dalla Dashboard e riprova.")
                .setPositiveButton("OK",null).show(); return;
        }
        android.app.ProgressDialog wait=new android.app.ProgressDialog(this);
        wait.setMessage("Lettura elenco SD… 0 file");
        wait.setCancelable(true);
        wait.setButton(android.content.DialogInterface.BUTTON_NEGATIVE,"Annulla",(d,w)->{
            rideSync.cancel(); stopConnection();
        });
        wait.setOnCancelListener(d->{ rideSync.cancel(); stopConnection(); });
        wait.show();
        rideSync.browseSd(gatt,cmd,new RideSync.SdListener() {
            public void progress(int files) { wait.setMessage("Lettura elenco SD… "+files+" file"); }
            public void loaded(java.util.List<RideSync.SdEntry> entries) {
                wait.dismiss(); if(entries!=null) showSdEntries(entries);
            }
            public void error(String message) { wait.dismiss(); sdError(message); }
        });
    }
    private void sdError(String message) {
        if(!destroyed) new android.app.AlertDialog.Builder(this).setTitle("Scheda SD")
            .setMessage(message).setPositiveButton("OK",null).show();
    }
    private void showSdEntries(java.util.List<RideSync.SdEntry> entries) {
        if(destroyed) return;
        if(entries.isEmpty()) { sdError("Nessun file trovato sulla scheda SD."); return; }
        String[] labels=new String[entries.size()]; long total=0;
        for(int i=0;i<entries.size();i++) {
            RideSync.SdEntry e=entries.get(i); total+=e.size;
            labels[i]=e.path+"\n"+android.text.format.Formatter.formatFileSize(this,e.size)
                +(e.removable?" · mappa eliminabile":" · sola lettura");
        }
        new android.app.AlertDialog.Builder(this).setTitle("SD · "+entries.size()+" file · "+
            android.text.format.Formatter.formatFileSize(this,total))
            .setItems(labels,(d,i)->{
                RideSync.SdEntry e=entries.get(i);
                if(!e.removable) { sdError("File protetto: "+e.path); return; }
                new android.app.AlertDialog.Builder(this).setTitle("Elimina file mappa?")
                    .setMessage(e.path+"\\nLa cancellazione è definitiva. Le mappe potrebbero non funzionare fino al nuovo caricamento.")
                    .setNegativeButton("Annulla",null).setPositiveButton("Elimina",(a,b)->{
                        BluetoothGattService svc=gatt==null?null:gatt.getService(SERVICE);
                        BluetoothGattCharacteristic cmd=svc==null?null:svc.getCharacteristic(RideSync.COMMAND);
                        if(cmd==null || !archiveReady || rideSync.busy()) { sdError("Dispositivo non disponibile"); return; }
                        rideSync.deleteSd(gatt,cmd,e,new RideSync.SdListener() {
                            public void loaded(java.util.List<RideSync.SdEntry> ignored) { openSdBrowser(); }
                            public void error(String message) { sdError(message); }
                        });
                    }).show();
            }).setNegativeButton("Chiudi",null).show();
    }

    private void addPeriod(LinearLayout content,String title,long since) {
        int count=0; double km=0; long duration=0;
        for(org.json.JSONObject o:sessions.list()) if(o.has("end") && o.optLong("start")>=since) {
            count++; km+=o.optDouble("distanceKm",0); duration+=o.optLong("durationMs");
        }
        LinearLayout card=dashboard.panel();
        card.addView(dashboard.label(title,18,Dashboard.TEXT));
        card.addView(dashboard.label(String.format(Locale.ITALY,"%.2f km",km),28,Dashboard.ACCENT));
        card.addView(dashboard.label(String.format(Locale.ITALY,"%d uscite • %d h %02d min",count,duration/3600000,duration/60000%60),14,Dashboard.MUTED));
        content.addView(card,dashboard.params(-1,-2,10));
    }

    private void requestConnection() {
        if (Build.VERSION.SDK_INT >= 31) {
            if (checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) != PackageManager.PERMISSION_GRANTED ||
                checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
                requestPermissions(new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT}, 1);
                return;
            }
        } else if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.ACCESS_FINE_LOCATION}, 1);
            return;
        }
        startScan();
    }

    @Override public void onRequestPermissionsResult(int code, String[] p, int[] results) {
        super.onRequestPermissionsResult(code, p, results);
        if (code == 1) {
            boolean ok = results.length > 0;
            for (int result : results) ok &= result == PackageManager.PERMISSION_GRANTED;
            if (ok) startScan(); else { reconnectEnabled=false; status.setText("Permessi Bluetooth necessari"); }
        }
    }

    private void startScan() {
        BluetoothManager manager = getSystemService(BluetoothManager.class);
        BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
        if (adapter == null || !adapter.isEnabled()) { status.setText("Attiva il Bluetooth"); return; }
        scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) { status.setText("Scanner non disponibile"); return; }
        ScanFilter filter = new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build();
        scanning = true;
        int generation = ++scanGeneration;
        connect.setText("Annulla");
        status.setText("Ricerca BikeComputer...");
        scanner.startScan(Collections.singletonList(filter), new ScanSettings.Builder().build(), scanCallback);
        connect.postDelayed(() -> {
            if (scanning && generation == scanGeneration) { if(scanner!=null) scanner.stopScan(scanCallback); scanning=false; scheduleReconnect(); }
        }, 15000);
    }

    private final ScanCallback scanCallback = new ScanCallback() {
        @Override public void onScanResult(int type, ScanResult result) {
            runOnUiThread(() -> {
                if (!scanning) return;
                scanning = false;
                scanner.stopScan(this);
                status.setText("Connessione...");
                gatt = result.getDevice().connectGatt(MainActivity.this, false, callback);
            });
        }
        @Override public void onScanFailed(int error) {
            runOnUiThread(() -> { scanning = false; status.setText("Errore scansione " + error); scheduleReconnect(); });
        }
    };

    private void subscribeWeather(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(WEATHER);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeGps(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeGps(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeGps(g);
    }

    private void subscribeEnvironment(BluetoothGatt g) {
        BluetoothGattService service = g.getService(SERVICE);
        BluetoothGattCharacteristic c = service == null ? null : service.getCharacteristic(ENV);
        if (c == null || !g.setCharacteristicNotification(c, true)) return;
        BluetoothGattDescriptor d = c.getDescriptor(CCC);
        if (d != null) { d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE); g.writeDescriptor(d); }
    }

    private void subscribeGps(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(GPS);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    private void subscribeGpsDiagnostic(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(GPS_DIAG);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    private void subscribeGpsSignal(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(GPS_SIGNAL);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    private void subscribeGpsDetail(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(GPS_DETAIL);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    private void subscribeAltitude(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(ALT_DIAG);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    private void subscribeGpsRaw(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(GPS_RAW);
        if(c==null || !g.setCharacteristicNotification(c,true)) { subscribeArchive(g); return; }
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d==null) { subscribeArchive(g); return; }
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if(!g.writeDescriptor(d)) subscribeArchive(g);
    }

    // GSA identifies the constellation used for a solution, not merely visible satellites.
    // GSA reports used satellites, not all satellites in view. Expire stale reports.
    private final java.util.LinkedHashMap<String,String> gsaBySystem = new java.util.LinkedHashMap<>();
    private final java.util.HashMap<String,Long> gsaTime = new java.util.HashMap<>();
    private void rememberGsa(String line) {
        String label=constellationLabel(line);
        if(!label.startsWith("Ultima costellazione GSA: ")) return;
        String name=label.substring("Ultima costellazione GSA: ".length());
        if("Non identificata".equals(name)) return;
        gsaBySystem.put(name,line);
        gsaTime.put(name,android.os.SystemClock.elapsedRealtime());
    }
    private String constellationSummary() {
        StringBuilder out=new StringBuilder("Costellazioni · GSA (satelliti usati)");
        long now=android.os.SystemClock.elapsedRealtime();
        boolean any=false;
        for(String name : new String[]{"GPS","BeiDou","Galileo","GLONASS","QZSS","NavIC"}) {
            Long t=gsaTime.get(name);
            if(t==null || now-t>7000) continue;
            String line=gsaBySystem.get(name);
            String[] f=line.split(",",-1);
            int used=0;
            for(int i=3;i<=14 && i<f.length;i++) if(!f[i].trim().isEmpty()) used++;
            out.append("\n").append(name).append(": ").append(used);
            any=true;
        }
        if(!any) out.append("\nNessun GSA recente");
        return out.toString();
    }

    private static String constellationLabel(String line) {
        if(line==null || !line.startsWith("$") || !line.contains("GSA,")) return "Costellazione: —";
        String[] f=line.split(",",-1);
        if(f.length<3 || !"3".equals(f[2]) && !"2".equals(f[2])) return "Costellazione: nessun fix GSA";
        String talker=line.substring(1,3);
        String name="GP".equals(talker)?"GPS": "GL".equals(talker)?"GLONASS": "GA".equals(talker)?"Galileo": "GB".equals(talker)||"BD".equals(talker)?"BeiDou": "GQ".equals(talker)?"QZSS": "GI".equals(talker)?"NavIC": "Non identificata";
        if("GN".equals(talker) && f.length>18) {
            String id=f[18].split("\\*",-1)[0];
            name="1".equals(id)?"GPS": "2".equals(id)?"GLONASS": "3".equals(id)?"Galileo": "4".equals(id)?"BeiDou": "5".equals(id)?"QZSS": "6".equals(id)?"NavIC":"Non identificata";
        }
        return "Ultima costellazione GSA: "+name;
    }

    // GSA fields 15/16/17 are PDOP/HDOP/VDOP. Reject malformed or non-3D fixes.
    private static String parseVdop(String line) {
        try {
            int star=line.indexOf('*');
            if(star<0 || star+3!=line.length() || !line.startsWith("$")) return "—";
            int sum=0;
            for(int i=1;i<star;i++) sum^=line.charAt(i);
            if(sum!=Integer.parseInt(line.substring(star+1),16)) return "—";
            String[] fields=line.substring(0,star).split(",",-1);
            if(fields.length<18 || !"3".equals(fields[2])) return "—";
            float v=Float.parseFloat(fields[17]);
            return Float.isFinite(v) && v>0 && v<99 ? String.format(Locale.ITALY,"%.2f",v) : "—";
        } catch (RuntimeException e) { return "—"; }
    }

    private void receiveRawGps(BluetoothGatt g, byte[] data) {
        if(g!=gatt || data==null || data.length<4) return;
        int seq=data[0]&255, kind=data[1]&255, part=data[2]&127;
        if(kind>2) return;
        if(part==0) { rawBuffer.setLength(0); rawSeq=seq; rawKind=kind; rawNext=0; }
        if(seq!=rawSeq || kind!=rawKind || part!=rawNext) { rawSeq=-1; return; }
        rawBuffer.append(new String(data,3,data.length-3,java.nio.charset.StandardCharsets.US_ASCII));
        rawNext++;
        if((data[2]&128)!=0) {
            String line=rawBuffer.toString(); rawSeq=-1;
            if(kind==0) rawGga=line; else if(kind==1) rawGsv=line; else rawGsa=line;
            if(kind==2) { rememberGsa(line); vdopText=parseVdop(line); vdopTime=android.os.SystemClock.elapsedRealtime(); }
            if(kind==2 && page==3 && constellationView!=null) {
                String label=constellationLabel(rawGsa);
                constellationView.setText(constellationSummary());
                constellationView.setTextColor(Dashboard.TEXT);
            }
            if(page==3 && rawGpsView!=null && uiDue(lastRawUi)) { lastRawUi=android.os.SystemClock.elapsedRealtime(); rawGpsView.setText("GGA: "+rawGga+"\nGSV: "+rawGsv+"\nGSA: "+rawGsa+"\n"+constellationLabel(rawGsa)); }
        }
    }

    private void subscribeArchive(BluetoothGatt g) {
        BluetoothGattService svc=g.getService(SERVICE);
        BluetoothGattCharacteristic c=svc==null?null:svc.getCharacteristic(RideSync.REPLY);
        if(c==null || svc.getCharacteristic(RideSync.COMMAND)==null || !g.setCharacteristicNotification(c,true)) return;
        BluetoothGattDescriptor d=c.getDescriptor(CCC);
        if(d!=null) { d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE); g.writeDescriptor(d); }
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int result, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED && result == BluetoothGatt.GATT_SUCCESS) { if (g==gatt) {
                // Prefer low latency for all transfers; Android may decline.
                try {
                    g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);
                    if (android.os.Build.VERSION.SDK_INT >= 26) {
                        g.setPreferredPhy(BluetoothDevice.PHY_LE_2M_MASK,
                            BluetoothDevice.PHY_LE_2M_MASK, BluetoothDevice.PHY_OPTION_NO_PREFERRED);
                    }
                } catch (SecurityException | IllegalStateException ignored) { }
                rideSync.setMtu(23);
                if (!g.requestMtu(517)) g.discoverServices();
            } }
            else if (state == BluetoothProfile.STATE_DISCONNECTED || result != BluetoothGatt.GATT_SUCCESS) {
                runOnUiThread(() -> { if (g == gatt) { pauseOnDisconnect(); g.close(); gatt = null; connect.setText("Connetti"); status.setText("Disconnesso"); scheduleReconnect(); } });
            }
        }
        @Override public void onMtuChanged(BluetoothGatt g, int mtu, int result) {
            if (g != gatt) return;
            rideSync.setMtu(result == BluetoothGatt.GATT_SUCCESS ? mtu : 23);
            g.discoverServices();
        }
        @Override public void onServicesDiscovered(BluetoothGatt g, int result) {
            BluetoothGattService service = g.getService(SERVICE);
            BluetoothGattCharacteristic c = service == null ? null : service.getCharacteristic(DATA);
            if (result != BluetoothGatt.GATT_SUCCESS || c == null || !g.setCharacteristicNotification(c, true)) {
                runOnUiThread(() -> status.setText("Servizio BLE non disponibile")); return;
            }
            BluetoothGattDescriptor d = c.getDescriptor(CCC);
            if (d != null) {
                d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                if (!g.writeDescriptor(d)) runOnUiThread(() -> status.setText("Errore notifiche"));
            }
        }
        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int result) {
            runOnUiThread(() -> { if (g == gatt) { if(result==0) reconnectAttempts=0; status.setText(result == 0 ? "Connesso" : "Errore notifiche"); connect.setText("Disconnetti"); if (result == 0 && DATA.equals(d.getCharacteristic().getUuid())) { if (g.getService(SERVICE).getCharacteristic(ENV)!=null) subscribeEnvironment(g); else if (g.getService(SERVICE).getCharacteristic(GPS)!=null) subscribeGps(g); else subscribeArchive(g); } else if (result == 0 && ENV.equals(d.getCharacteristic().getUuid())) { subscribeWeather(g); } else if (result == 0 && WEATHER.equals(d.getCharacteristic().getUuid())) { subscribeGps(g); } else if (result == 0 && GPS.equals(d.getCharacteristic().getUuid())) subscribeGpsDiagnostic(g); else if (result == 0 && GPS_DIAG.equals(d.getCharacteristic().getUuid())) subscribeGpsSignal(g); else if (result == 0 && GPS_SIGNAL.equals(d.getCharacteristic().getUuid())) subscribeGpsDetail(g); else if (result == 0 && GPS_DETAIL.equals(d.getCharacteristic().getUuid())) subscribeGpsRaw(g); else if (result == 0 && GPS_RAW.equals(d.getCharacteristic().getUuid())) subscribeAltitude(g); else if (result == 0 && ALT_DIAG.equals(d.getCharacteristic().getUuid())) subscribeArchive(g); else if (result == 0 && RideSync.REPLY.equals(d.getCharacteristic().getUuid())) { archiveReady=true; if(page==1) showPage(1); } } });
        }
        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int result) {
            if(RideSync.COMMAND.equals(c.getUuid())) runOnUiThread(() -> rideSync.written(g,result));
        }
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            byte[] data = c.getValue();
            if (RideSync.REPLY.equals(c.getUuid())) {
                byte[] copy=data==null?null:data.clone();
                runOnUiThread(() -> rideSync.received(g,copy)); return;
            }
            if (GPS_RAW.equals(c.getUuid())) {
                byte[] copy=data==null?null:data.clone();
                runOnUiThread(() -> receiveRawGps(g,copy)); return;
            }
            if (data == null || data.length != 20) return;
            if (ALT_DIAG.equals(c.getUuid())) {
                ByteBuffer a=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                int flags=a.getInt(); float gps=a.getFloat(), baro=a.getFloat(), offset=a.getFloat(), result=a.getFloat();
                String message=String.format(Locale.ITALY,
                    "Diagnostica quota\nGPS: %.1f m\nBarometro non corretto: %.1f m\nOffset: %.1f m\nQuota finale: %.1f m\nCalibrazione: %s",
                    gps,baro,offset,result,(flags&2)!=0?"disponibile":"non disponibile");
                runOnUiThread(() -> { if(g==gatt) { altitudeBaseText=message; altitudeDiagText=message+"\n"+qnhDiagText; if(page==3 && altitudeDiagView!=null) altitudeDiagView.setText(altitudeDiagText); } });
                return;
            }
            if (GPS_DETAIL.equals(c.getUuid())) {
                ByteBuffer b=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                long overflow=Integer.toUnsignedLong(b.getInt());
                StringBuilder detail=new StringBuilder("Overflow righe: "+overflow+"\nGPS più forte (PRN / dB-Hz):");
                int prn=Byte.toUnsignedInt(b.get()), cn=Byte.toUnsignedInt(b.get());
                if(prn!=0) detail.append("\n").append(prn).append(" / ").append(cn);
                else detail.append(" —");
                int missing=Short.toUnsignedInt(b.getShort());
                long ok=Integer.toUnsignedLong(b.getInt()), bad=Integer.toUnsignedLong(b.getInt()), bytes=Integer.toUnsignedLong(b.getInt());
                detail.append("\nChecksum OK: ").append(ok).append("\nChecksum errati: ").append(bad)
                    .append("\nChecksum mancanti: ").append(missing==65535?"≥65535":String.valueOf(missing))
                    .append("\nByte RX: ").append(bytes);
                String message=detail.toString();
                runOnUiThread(() -> { if(g==gatt) { gpsDetailText=message; refreshGpsDiagnostics(); } });
                return;
            }
            if (GPS_SIGNAL.equals(c.getUuid())) {
                ByteBuffer b=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                int visible=b.getInt(), max=b.getInt(), tracked=b.getInt();
                long gga=Integer.toUnsignedLong(b.getInt()), gsv=Integer.toUnsignedLong(b.getInt());
                String signal=String.format(Locale.ITALY,
                    "GPS visibili: %s\nSegnali > 0: %s\nC/N₀ massimo: %s\nMessaggi GGA: %d\nMessaggi GSV: %d",
                    visible<0?"—":String.valueOf(visible),tracked<0?"—":String.valueOf(tracked),
                    max<0?"—":max+" dB-Hz",gga,gsv);
                runOnUiThread(() -> { if(g==gatt) { gpsSignalText=signal; refreshGpsDiagnostics(); } });
                return;
            }
            if (GPS_DIAG.equals(c.getUuid())) {
                ByteBuffer b=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                long uptime=Integer.toUnsignedLong(b.getInt()), first=Integer.toUnsignedLong(b.getInt());
                float hdop=b.getFloat(); int quality=b.getInt(), flags=b.getInt();
                int mode=(flags>>>8)&255, losses=(flags>>>16)&65535;
                String message=String.format(Locale.ITALY,
                    "Avvio: %.1f s\nPrimo fix: %s\nStato: %s\nQualità fix: %s\nHDOP: %s",
                    uptime/1000.0, first==0xffffffffL?"in attesa":String.format(Locale.ITALY,"%.1f s",first/1000.0),
                    (flags&2)!=0?"Fix valido":(flags&1)!=0?"Ricerca satelliti":"Nessun GGA recente",
                    quality<0?"—":String.valueOf(quality), Float.isFinite(hdop)?String.format(Locale.ITALY,"%.2f",hdop):"—")
                    +"\nModalità GPS: "+(mode==255?"non disponibile":mode==0?"Maximum Performance":mode==1?"Power Save":"Codice "+mode)
                    +"\nPerdite fix dall’avvio: "+losses;
                runOnUiThread(() -> { if(g==gatt) { int fix=(flags&2)!=0?1:0; if(lastGpsFix!=fix) { gpsEvent(fix==1?"Fix acquisito":"Nessun fix / fix perso"); lastGpsFix=fix; } gpsDiagText=message; gpsDiagTime=android.os.SystemClock.elapsedRealtime(); refreshGpsDiagnostics(); } });
                return;
            }
            if (GPS.equals(c.getUuid())) {
                ByteBuffer gps=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                double lat=gps.getDouble(), lon=gps.getDouble(); int flags=gps.getInt();
                runOnUiThread(() -> { if(g==gatt) { boolean valid=(flags&1)!=0 && (flags&2)!=0 && Double.isFinite(lat) && Double.isFinite(lon) && Math.abs(lat)<=90 && Math.abs(lon)<=180; trackLat=valid?lat:Double.NaN; trackLon=valid?lon:Double.NaN; trackGpsTime=valid?android.os.SystemClock.elapsedRealtime():-1; boolean recording=sessions.recording() && !sessions.paused(); if ((page==4 || recording) && uiDue(lastMapUi)) { lastMapUi=android.os.SystemClock.elapsedRealtime(); liveMap.update((flags&1)!=0,lat,lon,(flags&2)!=0 ? (flags>>>8)&255 : -1, recording); } } });
                return;
            }
            if (WEATHER.equals(c.getUuid())) {
                if(data==null || data.length<20) return;
                ByteBuffer w=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                int status=w.getInt(); float sea=w.getFloat(), dew=w.getFloat(), trend=w.getFloat(), qnh=w.getFloat();
                runOnUiThread(() -> { if(g==gatt) { qnhDiagText="QNH stimato: "+(Float.isFinite(qnh)?String.format(Locale.ITALY,"%.1f hPa",qnh):"—")+"\nPressione sensore: "+(Float.isFinite(envPressure)?String.format(Locale.ITALY,"%.1f hPa",envPressure):"—"); altitudeDiagText=altitudeBaseText+"\n"+qnhDiagText; if(page==3 && altitudeDiagView!=null) altitudeDiagView.setText(altitudeDiagText); if(page==0) dashboard.weather(sea,dew,trend,status); } });
                return;
            }
            if (ENV.equals(c.getUuid())) {
                ByteBuffer e = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                boolean valid = (e.getInt() & 1) != 0;
                float t = e.getFloat(), p = e.getFloat(), h = e.getFloat(), a = e.getFloat();
                runOnUiThread(() -> {
                    if (g != gatt) return;
                    envTemp = valid ? t : Float.NaN; envPressure = valid ? p : Float.NaN;
                    envHumidity = valid ? h : Float.NaN; envAscent = valid ? a : Float.NaN;
                    envTime = android.os.SystemClock.elapsedRealtime();
                    if (page==0 && uiDue(lastEnvUi)) { lastEnvUi=android.os.SystemClock.elapsedRealtime(); dashboard.environment(envTemp, envPressure, envHumidity, envAscent); }
                });
                return;
            }
            if (!DATA.equals(c.getUuid())) return;
            ByteBuffer b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
            float speed = b.getFloat(), distance = b.getFloat();
            long stateTime = Integer.toUnsignedLong(b.getInt());
            boolean running = (stateTime & 0x40000000L) != 0;
            boolean reset = (stateTime & 0x80000000L) != 0;
            long rideTime = stateTime & 0x3FFFFFFFL;
            long seconds = rideTime / 1000;
            float altitude = b.getFloat(), grade = b.getFloat();
            runOnUiThread(() -> { if (g == gatt) { if (page==0 && uiDue(lastDashboardUi)) { lastDashboardUi=android.os.SystemClock.elapsedRealtime(); dashboard.ride(speed, distance, seconds, altitude, grade); } try {
                // Un reset chiude l'uscita; un nuovo avvio ne crea una nuova.
                if (reset || (receivedState && rideTime < lastRideTime)) {
                    if (sessions.recording()) {
                        sessions.finish();
                        liveMap.clearTrack();
                        java.util.List<org.json.JSONObject> saved = sessions.list();
                        if (!saved.isEmpty()) RideCharts.show(MainActivity.this, saved.get(0));
                    }
                }
                if (running) {
                    if (!sessions.recording()) sessions.start();
                    else if (sessions.paused()) sessions.resume();
                    boolean fresh = android.os.SystemClock.elapsedRealtime() - envTime < 3000;
                    sessions.sample(speed, distance, altitude, grade, fresh ? envTemp : Float.NaN,
                        fresh ? envPressure : Float.NaN, fresh ? envHumidity : Float.NaN, fresh ? envAscent : Float.NaN,
                        trackGpsTime>=0 && android.os.SystemClock.elapsedRealtime()-trackGpsTime<3000 ? trackLat : Double.NaN,
                        trackGpsTime>=0 && android.os.SystemClock.elapsedRealtime()-trackGpsTime<3000 ? trackLon : Double.NaN);
                } else if (sessions.recording() && !sessions.paused()) sessions.pause();
                lastRideTime = rideTime; lastRunning = running; receivedState = true;
                if (page==1) updateSessionButtons();
            } catch (Exception e) { if (!storageErrorShown) storageError(e); } } });
        }
    };

    private void updateSessionButtons() {
        record.setEnabled(!sessions.recording());
        pause.setEnabled(sessions.recording());
        finish.setEnabled(sessions.recording());
        pause.setText(sessions.paused() ? "Riprendi" : "Pausa");
    }
    private void storageError(Exception e) {
        storageErrorShown = true;
        Toast.makeText(this, "Errore salvataggio: " + e.getMessage(), Toast.LENGTH_LONG).show();
    }
    // Storico sul telefono: selezione uscita, grafici, rinomina ed eliminazione.
    private void showHistory() {
        java.util.List<org.json.JSONObject> list = sessions.list();
        if (list.isEmpty()) {
            new android.app.AlertDialog.Builder(this).setTitle("Storico uscite")
                .setMessage("Nessuna uscita salvata").setPositiveButton("OK", null).show();
            return;
        }
        String[] labels = new String[list.size()];
        java.text.DateFormat fmt = java.text.DateFormat.getDateTimeInstance();
        for (int i = 0; i < list.size(); i++) {
            org.json.JSONObject o = list.get(i);
            labels[i] = (o.optString("name", "").isEmpty() ? fmt.format(new java.util.Date(o.optLong("start"))) : o.optString("name")) +
                String.format(Locale.ITALY, " - %.2f km", o.optDouble("distanceKm"));
        }
        new android.app.AlertDialog.Builder(this).setTitle("Storico uscite").setItems(labels, (d, i) -> {
            org.json.JSONObject o = list.get(i);
            long sec = o.optLong("durationMs") / 1000;
            String detail = String.format(Locale.ITALY,
                "Distanza: %.2f km\nDurata: %02d:%02d:%02d\nMedia campioni: %.1f km/h\nMassima: %.1f km/h\nCampioni: %d%s",
                o.optDouble("distanceKm"), sec/3600, sec/60%60, sec%60,
                o.optDouble("averageSpeedKmh"), o.optDouble("maxSpeedKmh"),
                o.optJSONArray("samples") == null ? 0 : o.optJSONArray("samples").length(),
                o.has("end") ? "" : "\nSessione non terminata");
            android.app.AlertDialog.Builder dialog = new android.app.AlertDialog.Builder(this)
                .setTitle(labels[i]).setMessage(detail).setPositiveButton("OK", null);
            dialog.setNegativeButton("Grafici", (dd, which) -> RideCharts.show(this, o));
            if (o.has("end")) {
                dialog.setNeutralButton("Elimina", (dd, which) -> confirmDelete(o.optString("id")));
                dialog.setPositiveButton("Rinomina", (dd, which) -> renameActivity(o));
            }
            if (o.has("end")) {
                dialog.setNegativeButton("Mappa", (dd, which) -> showSavedMap(o));
                dialog.setPositiveButton("Grafici", (dd, which) -> RideCharts.show(this, o));
                dialog.setNeutralButton("Elimina", (dd, which) -> confirmDelete(o.optString("id")));
            }
            dialog.show();
        }).setNeutralButton("Elimina storico", (d, which) -> confirmDelete(null))
          .setNegativeButton("Chiudi", null).show();
    }

    private void showSavedMap(org.json.JSONObject ride) {
        LiveMap saved = new LiveMap(this);
        saved.showTrack(ride);
        android.widget.LinearLayout layout = new android.widget.LinearLayout(this);
        layout.setOrientation(android.widget.LinearLayout.VERTICAL);
        layout.addView(saved.status());
        layout.addView(saved.view(), new android.widget.LinearLayout.LayoutParams(-1, dashboard.dp(400)));
        new android.app.AlertDialog.Builder(this).setTitle("Percorso GPS")
            .setView(layout).setPositiveButton("Chiudi", null).show();
    }

    private void renameActivity(org.json.JSONObject o) {
        android.widget.EditText name = new android.widget.EditText(this);
        name.setSingleLine(true);
        name.setHint("Nome attività");
        name.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(80)});
        name.setText(o.optString("name", ""));
        name.setSelection(name.length());
        new android.app.AlertDialog.Builder(this).setTitle("Rinomina attività")
            .setView(name).setNegativeButton("Annulla", null)
            .setPositiveButton("Salva", (d, which) -> {
                try { sessions.rename(o.optString("id"), name.getText().toString()); showPage(1); }
                catch (Exception e) { storageError(e); }
            }).show();
    }

    private void confirmDelete(String id) {
        new android.app.AlertDialog.Builder(this)
            .setTitle(id == null ? "Elimina storico" : "Elimina uscita")
            .setMessage(id == null ? "Eliminare tutte le uscite concluse? L'uscita in corso non verrà eliminata."
                : "Eliminare definitivamente questa uscita?")
            .setNegativeButton("Annulla", null)
            .setPositiveButton("Elimina", (d, which) -> {
                try {
                    if (id == null) sessions.deleteFinished(); else sessions.delete(id);
                    showPage(1);
                } catch (Exception e) { storageError(e); }
            }).show();
    }

    private void pauseOnDisconnect() {
        archiveReady=false;
        altitudeDiagText="Diagnostica quota: —"; altitudeBaseText=altitudeDiagText; qnhDiagText="QNH stimato: —"; vdopTime=-1; vdopText="—";
        gpsDiagText="Diagnostica GPS non disponibile"; gpsSignalText="Segnale GPS: —"; gpsDetailText="Dettaglio satelliti: —"; gpsDiagTime=0; lastGpsFix=-1;
        if(gpsDiagView!=null) gpsDiagView.setText(gpsDiagText);
        liveMap.disconnected();
        if(rideSync!=null) rideSync.cancel();
        if(page==1 && syncButton!=null) syncButton.setEnabled(true);
        receivedState = false; lastRideTime = -1;
        envTime = 0; envTemp = envPressure = envHumidity = envAscent = Float.NaN;
        if (dashboard != null) dashboard.clear();
        try { if (sessions.recording() && !sessions.paused()) sessions.pause(); }
        catch (Exception e) { storageError(e); }
        updateSessionButtons();
    }

    private void stopConnection() {
        reconnectEnabled=false; reconnectGeneration++; scanGeneration++;
        pauseOnDisconnect();
        if (scanning && scanner != null) scanner.stopScan(scanCallback);
        scanning = false;
        if (gatt != null) { BluetoothGatt old = gatt; gatt = null; old.disconnect(); old.close(); }
        connect.setText("Connetti");
        status.setText("Disconnesso");
    }

    @Override protected void onDestroy() { destroyed=true; stopConnection(); super.onDestroy(); }
    private static final int EXPORT_BACKUP=701, IMPORT_BACKUP=702;
    private void chooseBackup(boolean export) {
        try {
            android.content.Intent intent=new android.content.Intent(export
                ? android.content.Intent.ACTION_CREATE_DOCUMENT : android.content.Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(android.content.Intent.CATEGORY_OPENABLE);
            intent.setType(export ? "application/json" : "*/*");
            if (export) intent.putExtra(android.content.Intent.EXTRA_TITLE,"BikeComputer-storico.json");
            startActivityForResult(intent,export ? EXPORT_BACKUP : IMPORT_BACKUP);
        } catch (Exception e) { storageError(e); }
    }
    @Override protected void onActivityResult(int request, int result, android.content.Intent data) {
        super.onActivityResult(request,result,data);
        if ((request!=EXPORT_BACKUP && request!=IMPORT_BACKUP) ||
            result!=RESULT_OK || data==null || data.getData()==null) return;
        try {
            if (request==EXPORT_BACKUP) {
                try (java.io.OutputStream out=getContentResolver().openOutputStream(data.getData())) {
                    if (out==null) throw new java.io.IOException("File non disponibile");
                    out.write(sessions.exportBackup().toString().getBytes("UTF-8"));
                }
                android.widget.Toast.makeText(this,"Backup esportato",android.widget.Toast.LENGTH_LONG).show();
            } else {
                java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();
                try (java.io.InputStream in=getContentResolver().openInputStream(data.getData())) {
                    if (in==null) throw new java.io.IOException("File non disponibile");
                    byte[] buf=new byte[8192]; int n;
                    while ((n=in.read(buf))!=-1) {
                        if (bytes.size()+n>64*1024*1024) throw new java.io.IOException("Backup troppo grande");
                        bytes.write(buf,0,n);
                    }
                }
                org.json.JSONObject root=new org.json.JSONObject(bytes.toString("UTF-8"));
                new android.app.AlertDialog.Builder(this).setTitle("Ripristina backup")
                    .setMessage("Aggiungere le uscite mancanti? Quelle già presenti non saranno sovrascritte.")
                    .setNegativeButton("Annulla",null).setPositiveButton("Ripristina",(d,w)->{
                        try {
                            int n=sessions.restoreBackup(root);
                            android.widget.Toast.makeText(this,"Uscite ripristinate: "+n,android.widget.Toast.LENGTH_LONG).show();
                        } catch (Exception e) { storageError(e); }
                    }).show();
            }
        } catch (Exception e) { storageError(e); }
    }

}
