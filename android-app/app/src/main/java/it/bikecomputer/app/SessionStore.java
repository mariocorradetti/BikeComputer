package it.bikecomputer.app;

import android.content.Context;
import android.util.AtomicFile;
import org.json.*;
import java.io.*;
import java.nio.charset.StandardCharsets;

// Archivio privato dell'app: un file JSON per uscita, nessun servizio esterno.
public final class SessionStore {
    private final File dir;
    private JSONObject current;
    private boolean paused;
    private long activeSince, elapsed;
    private float lastDistance = Float.NaN, distance, maxSpeed;
    private int count;
    private double speedSum;

    public SessionStore(Context context) {
        dir = new File(context.getFilesDir(), "sessions");
        if (!dir.exists()) dir.mkdirs();
        // Recupera l'ultima uscita incompleta in pausa.
        for (JSONObject o : list()) {
            if (o.has("end")) continue;
            current = o; paused = true;
            elapsed = o.optLong("durationMs");
            distance = (float)o.optDouble("distanceKm", 0);
            maxSpeed = (float)o.optDouble("maxSpeedKmh", 0);
            JSONArray samples = o.optJSONArray("samples");
            count = samples == null ? 0 : samples.length();
            speedSum = o.optDouble("averageSpeedKmh", 0) * count;
            lastDistance = Float.NaN;
            break;
        }
    }
    public boolean recording() { return current != null; }
    public boolean paused() { return paused; }
    public void start() throws Exception {
        if (recording()) return;
        current = new JSONObject();
        current.put("id", java.util.UUID.randomUUID().toString());
        current.put("start", System.currentTimeMillis());
        current.put("samples", new JSONArray());
        elapsed = 0; distance = 0; maxSpeed = 0; count = 0; speedSum = 0;
        lastDistance = Float.NaN; paused = false;
        activeSince = android.os.SystemClock.elapsedRealtime();
        save();
    }
    public void pause() throws Exception {
        if (!recording() || paused) return;
        elapsed += android.os.SystemClock.elapsedRealtime() - activeSince;
        paused = true; lastDistance = Float.NaN; save();
    }
    public void resume() throws Exception {
        if (!recording() || !paused) return;
        activeSince = android.os.SystemClock.elapsedRealtime();
        paused = false; lastDistance = Float.NaN; save();
    }
    private long duration() {
        return elapsed + (paused ? 0 : android.os.SystemClock.elapsedRealtime() - activeSince);
    }
    // Un campione per aggiornamento ricevuto: distanza in km, quota in m,
    // temperatura in C, pressione in hPa, umidita e pendenza in percentuale.
    // I valori ambientali non disponibili sono omessi dal JSON.
    public void sample(float speed, float odometer, float altitude, float grade, float temp, float pressure, float humidity, float ascent) throws Exception {
        if (!recording() || paused || !Float.isFinite(speed) || !Float.isFinite(odometer)
            || !Float.isFinite(altitude) || !Float.isFinite(grade)) return;
        if (!Float.isNaN(lastDistance) && odometer >= lastDistance)
            distance += odometer - lastDistance;
        lastDistance = odometer;
        maxSpeed = Math.max(maxSpeed, speed); speedSum += speed; count++;
        JSONObject s = new JSONObject();
        s.put("time", System.currentTimeMillis()); s.put("elapsedMs", duration());
        s.put("speedKmh", speed); s.put("distanceKm", distance);
        s.put("altitudeM", altitude); s.put("gradePct", grade);
        if (Float.isFinite(temp)) s.put("temperatureC", temp);
        if (Float.isFinite(pressure)) s.put("pressureHpa", pressure);
        if (Float.isFinite(humidity)) s.put("humidityPct", humidity);
        if (Float.isFinite(ascent)) s.put("ascentM", ascent);
        current.getJSONArray("samples").put(s);
        save();
    }
    private void save() throws Exception {
        current.put("durationMs", duration());
        current.put("distanceKm", distance); current.put("maxSpeedKmh", maxSpeed);
        current.put("averageSpeedKmh", count == 0 ? 0 : speedSum / count);
        current.put("paused", paused);
        AtomicFile file = new AtomicFile(new File(dir, current.getString("id") + ".json"));
        FileOutputStream out = null;
        try {
            out = file.startWrite();
            out.write(current.toString().getBytes(StandardCharsets.UTF_8));
            file.finishWrite(out);
        } catch (Exception e) {
            if (out != null) file.failWrite(out);
            throw e;
        }
    }
    public void finish() throws Exception {
        if (!recording()) return;
        if (!paused) pause();
        current.put("end", System.currentTimeMillis());
        save(); current = null; paused = false;
    }
    // Elimina una sessione conclusa; non cancella mai quella in corso.
    // Modifica solo il nome del file logico (campo JSON), preservando i campioni.
    // AtomicFile evita di lasciare una sessione parzialmente scritta.
    public void rename(String id, String name) throws Exception {
        if (id == null || !id.matches("[0-9a-fA-F-]{36}")) throw new IOException("ID non valido");
        if (current != null && id.equals(current.optString("id"))) throw new IOException("Sessione ancora in corso");
        name = name == null ? "" : name.trim();
        if (name.length() > 80) throw new IOException("Nome troppo lungo");
        AtomicFile file = new AtomicFile(new File(dir, id + ".json"));
        JSONObject o;
        try (FileInputStream in = file.openRead()) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            byte[] buf = new byte[4096]; int n;
            while ((n = in.read(buf)) != -1) bytes.write(buf, 0, n);
            o = new JSONObject(bytes.toString("UTF-8"));
        }
        if (!o.has("end")) throw new IOException("Sessione non terminata");
        if (name.isEmpty()) o.remove("name"); else o.put("name", name);
        FileOutputStream out = null;
        try {
            out = file.startWrite();
            out.write(o.toString().getBytes(StandardCharsets.UTF_8));
            file.finishWrite(out);
        } catch (Exception e) {
            if (out != null) file.failWrite(out);
            throw e;
        }
    }
    public void delete(String id) throws IOException {
        if (id == null || !id.matches("[0-9a-fA-F-]{36}")) throw new IOException("ID non valido");
        if (current != null && id.equals(current.optString("id")))
            throw new IOException("Sessione ancora in corso");
        AtomicFile file = new AtomicFile(new File(dir, id + ".json"));
        file.delete();
        if (new File(dir, id + ".json").exists()) throw new IOException("Cancellazione non riuscita");
    }
    public void deleteFinished() throws IOException {
        for (JSONObject o : list()) if (o.has("end")) delete(o.optString("id"));
    }
    public java.util.List<JSONObject> list() {
        java.util.List<JSONObject> result = new java.util.ArrayList<>();
        File[] files = dir.listFiles((d, n) -> n.endsWith(".json"));
        if (files != null) for (File f : files) {
            try (FileInputStream in = new AtomicFile(f).openRead()) {
                ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                byte[] buf = new byte[4096]; int n;
                while ((n = in.read(buf)) != -1) bytes.write(buf, 0, n);
                result.add(new JSONObject(bytes.toString("UTF-8")));
            } catch (Exception ignored) { }
        }
        result.sort((a,b) -> Long.compare(b.optLong("start"), a.optLong("start")));
        return result;
    }
}
