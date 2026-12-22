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
    private static final UUID CCC = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private TextView status, values;
    private Button connect;
    private boolean scanning;
    private int scanGeneration;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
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
        setContentView(layout);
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

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int result, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED && result == BluetoothGatt.GATT_SUCCESS) g.discoverServices();
            else if (state == BluetoothProfile.STATE_DISCONNECTED || result != BluetoothGatt.GATT_SUCCESS) {
                runOnUiThread(() -> { if (g == gatt) { g.close(); gatt = null; connect.setText("Connetti"); status.setText("Disconnesso"); } });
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
            runOnUiThread(() -> { if (g == gatt) { status.setText(result == 0 ? "Connesso" : "Errore notifiche"); connect.setText("Disconnetti"); } });
        }
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            byte[] data = c.getValue();
            if (data == null || data.length != 20 || !DATA.equals(c.getUuid())) return;
            ByteBuffer b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
            float speed = b.getFloat(), distance = b.getFloat();
            long seconds = Integer.toUnsignedLong(b.getInt()) / 1000;
            float altitude = b.getFloat(), grade = b.getFloat();
            String display = String.format(Locale.ITALY, "Velocità: %.1f km/h\nDistanza: %.2f km\nTempo: %02d:%02d:%02d\nQuota: %.1f m\nPendenza: %.1f %%", speed, distance, seconds/3600, seconds/60%60, seconds%60, altitude, grade);
            runOnUiThread(() -> { if (g == gatt) values.setText(display); });
        }
    };

    private void stopConnection() {
        if (scanning && scanner != null) scanner.stopScan(scanCallback);
        scanning = false;
        if (gatt != null) { BluetoothGatt old = gatt; gatt = null; old.disconnect(); old.close(); }
        connect.setText("Connetti");
        status.setText("Disconnesso");
    }

    @Override protected void onDestroy() { stopConnection(); super.onDestroy(); }
}
