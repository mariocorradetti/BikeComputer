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
    private static final UUID ENV = UUID.fromString("7e8a0003-6f43-4b9e-9f62-4b696b65434f");
    private volatile float envTemp = Float.NaN, envPressure = Float.NaN, envHumidity = Float.NaN, envAscent = Float.NaN;
    private volatile long envTime;
    private static final UUID CCC = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private TextView status, values, environment;
    private Button connect;
    private boolean scanning;
    private SessionStore sessions;
    private Button record, pause, finish, history;
    private boolean storageErrorShown;
    private int scanGeneration;
    private long lastRideTime = -1;
    private boolean lastRunning;
    private boolean receivedState;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        sessions = new SessionStore(this);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setPadding(32, 48, 32, 32);
        TextView title = new TextView(this);
        title.setText("BikeComputer");
        title.setTextSize(32);
        layout.addView(title);
        status = new TextView(this);
        status.setText("Disconnesso");
        layout.addView(status);
        connect = new Button(this);
        connect.setText("Connetti");
        connect.setOnClickListener(v -> {
            if (gatt != null || scanning) stopConnection();
            else requestConnection();
        });
        layout.addView(connect);
        values = new TextView(this);
        values.setTextSize(24);
        values.setText("Velocità: --\nDistanza: --\nTempo: --\nQuota: --\nPendenza: --");
        layout.addView(values);
        environment = new TextView(this); environment.setText("Ambiente: --"); environment.setTextSize(20); layout.addView(environment);
        record = new Button(this); record.setText("Avvia uscita");
        pause = new Button(this); pause.setText("Pausa");
        finish = new Button(this); finish.setText("Termina uscita");
        history = new Button(this); history.setText("Storico uscite");
        // Avvio, pausa e ripresa sono comandati dal ciclocomputer.
        TextView sync = new TextView(this);
        sync.setText("Registrazione automatica via BikeComputer");
        layout.addView(sync); layout.addView(history);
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
        ScrollView scroll = new ScrollView(this);
        scroll.addView(layout);
        setContentView(scroll);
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
            if (ok) startScan(); else status.setText("Permessi Bluetooth necessari");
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
            if (scanning && generation == scanGeneration) { stopConnection(); status.setText("Dispositivo non trovato"); }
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
            runOnUiThread(() -> { scanning = false; connect.setText("Connetti"); status.setText("Errore scansione " + error); });
        }
    };

    private void subscribeEnvironment(BluetoothGatt g) {
        BluetoothGattService service = g.getService(SERVICE);
        BluetoothGattCharacteristic c = service == null ? null : service.getCharacteristic(ENV);
        if (c == null || !g.setCharacteristicNotification(c, true)) return;
        BluetoothGattDescriptor d = c.getDescriptor(CCC);
        if (d != null) { d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE); g.writeDescriptor(d); }
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int result, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED && result == BluetoothGatt.GATT_SUCCESS) g.discoverServices();
            else if (state == BluetoothProfile.STATE_DISCONNECTED || result != BluetoothGatt.GATT_SUCCESS) {
                runOnUiThread(() -> { if (g == gatt) { pauseOnDisconnect(); g.close(); gatt = null; connect.setText("Connetti"); status.setText("Disconnesso"); } });
            }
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
            runOnUiThread(() -> { if (g == gatt) { status.setText(result == 0 ? "Connesso" : "Errore notifiche"); connect.setText("Disconnetti"); if (result == 0 && DATA.equals(d.getCharacteristic().getUuid())) subscribeEnvironment(g); } });
        }
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            byte[] data = c.getValue();
            if (data == null || data.length != 20) return;
            if (ENV.equals(c.getUuid())) {
                ByteBuffer e = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
                boolean valid = (e.getInt() & 1) != 0;
                float t = e.getFloat(), p = e.getFloat(), h = e.getFloat(), a = e.getFloat();
                runOnUiThread(() -> {
                    if (g != gatt) return;
                    envTemp = valid ? t : Float.NaN; envPressure = valid ? p : Float.NaN;
                    envHumidity = valid ? h : Float.NaN; envAscent = valid ? a : Float.NaN;
                    envTime = android.os.SystemClock.elapsedRealtime();
                    environment.setText(valid ? String.format(Locale.ITALY,
                        "Ambiente: %.1f C\nPressione: %.1f hPa\nUmidità: %.1f %%\nSalita: %.0f m", t, p, h, a) : "Ambiente: offline");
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
            String display = String.format(Locale.ITALY, "Velocità: %.1f km/h\nDistanza: %.2f km\nTempo: %02d:%02d:%02d\nQuota: %.1f m\nPendenza: %.1f %%", speed, distance, seconds/3600, seconds/60%60, seconds%60, altitude, grade);
            runOnUiThread(() -> { if (g == gatt) { values.setText(display); try {
                // Un reset chiude l'uscita; un nuovo avvio ne crea una nuova.
                if (reset || (receivedState && rideTime < lastRideTime)) {
                    if (sessions.recording()) {
                        sessions.finish();
                        java.util.List<org.json.JSONObject> saved = sessions.list();
                        if (!saved.isEmpty()) RideCharts.show(MainActivity.this, saved.get(0));
                    }
                }
                if (running) {
                    if (!sessions.recording()) sessions.start();
                    else if (sessions.paused()) sessions.resume();
                    boolean fresh = android.os.SystemClock.elapsedRealtime() - envTime < 3000;
                    sessions.sample(speed, distance, altitude, grade, fresh ? envTemp : Float.NaN,
                        fresh ? envPressure : Float.NaN, fresh ? envHumidity : Float.NaN, fresh ? envAscent : Float.NaN);
                } else if (sessions.recording() && !sessions.paused()) sessions.pause();
                lastRideTime = rideTime; lastRunning = running; receivedState = true;
                updateSessionButtons();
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
            dialog.show();
        }).setNeutralButton("Elimina storico", (d, which) -> confirmDelete(null))
          .setNegativeButton("Chiudi", null).show();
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
                try { sessions.rename(o.optString("id"), name.getText().toString()); showHistory(); }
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
                    showHistory();
                } catch (Exception e) { storageError(e); }
            }).show();
    }

    private void pauseOnDisconnect() {
        receivedState = false; lastRideTime = -1;
        envTime = 0; envTemp = envPressure = envHumidity = envAscent = Float.NaN;
        if (environment != null) environment.setText("Ambiente: offline");
        try { if (sessions.recording() && !sessions.paused()) sessions.pause(); }
        catch (Exception e) { storageError(e); }
        updateSessionButtons();
    }

    private void stopConnection() {
        pauseOnDisconnect();
        if (scanning && scanner != null) scanner.stopScan(scanCallback);
        scanning = false;
        if (gatt != null) { BluetoothGatt old = gatt; gatt = null; old.disconnect(); old.close(); }
        connect.setText("Connetti");
        status.setText("Disconnesso");
    }

    @Override protected void onDestroy() { stopConnection(); super.onDestroy(); }
}
