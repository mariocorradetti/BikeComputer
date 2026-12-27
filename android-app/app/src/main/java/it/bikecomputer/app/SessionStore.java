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
    public void sample(float speed, float odometer, float altitude, float grade, float temp, float pressure, float humidity, float ascent, double latitude, double longitude) throws Exception {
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
        if (Double.isFinite(latitude) && Double.isFinite(longitude) && Math.abs(latitude)<=90 && Math.abs(longitude)<=180) {
            s.put("latitude",latitude); s.put("longitude",longitude);
        }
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
    // Importazione idempotente: l'identita deriva dal contenuto verificato.
    // Nessuna modifica alla sessione eventualmente in corso.
    public void importRide(String key, String csv) throws Exception {
        String id = java.util.UUID.nameUUIDFromBytes(key.getBytes(StandardCharsets.UTF_8)).toString();
        File target = new File(dir, id + ".json");
        if (target.exists()) return;
        String[] lines = csv.split("\\r?\\n");
        if (lines.length < 2) throw new IOException("CSV senza campioni");
        String[] header = lines[0].split(",", -1);
        String[] required = {"elapsed_ms","speed_kmh","distance_km","altitude_m","grade_pct","temperature_c","pressure_hpa","humidity_pct"};
        if (header.length < 8) throw new IOException("Intestazione CSV non valida");
        for (int j=0;j<required.length;j++) if (!header[j].equals(required[j]))
            throw new IOException("Intestazione CSV non valida");
        int latIndex=-1, lonIndex=-1, validIndex=-1;
        for (int j=8;j<header.length;j++) {
            if (header[j].equals("latitude_deg")) latIndex=j;
            if (header[j].equals("longitude_deg")) lonIndex=j;
            if (header[j].equals("gps_valid")) validIndex=j;
        }
        JSONArray samples = new JSONArray();
        long duration = 0, previous = -1;
        double max = 0, sum = 0, km = 0, firstKm = 0;
        for (int i=1;i<lines.length;i++) {
            if (lines[i].trim().isEmpty()) continue;
            String[] v = lines[i].split(",", -1);
            if (v.length != header.length) throw new IOException("Riga CSV incompleta");
            long t = Long.parseLong(v[0]);
            double speed = number(v[1]), odo = number(v[2]);
            if (t < previous || t < 0) throw new IOException("Tempo CSV non valido");
            if (samples.length()==0) firstKm=odo;
            km=Math.max(km,odo-firstKm); duration=t; previous=t;
            JSONObject s = new JSONObject();
            s.put("elapsedMs",t); s.put("speedKmh",speed); s.put("distanceKm",km);
            s.put("altitudeM",number(v[3])); s.put("gradePct",number(v[4]));
            if (!v[5].isEmpty()) s.put("temperatureC",number(v[5]));
            if (!v[6].isEmpty()) s.put("pressureHpa",number(v[6]));
            if (!v[7].isEmpty()) s.put("humidityPct",number(v[7]));
            if (latIndex>=0 && lonIndex>=0 && validIndex>=0 && v[validIndex].equals("1")) {
                double lat=number(v[latIndex]), lon=number(v[lonIndex]);
                if (Math.abs(lat)<=90 && Math.abs(lon)<=180) {
                    s.put("latitude",lat); s.put("longitude",lon);
                }
            }
            samples.put(s); max=Math.max(max,speed); sum+=speed;
        }
        if (samples.length()==0) throw new IOException("Nessun campione");
        // Il dispositivo non dispone ancora di un timestamp assoluto affidabile.
        long end=System.currentTimeMillis();
        JSONObject o=new JSONObject();
        o.put("id",id); o.put("name","BikeComputer " + key.split(":")[0]);
        o.put("start",end-duration); o.put("end",end); o.put("durationMs",duration);
        o.put("distanceKm",km); o.put("maxSpeedKmh",max);
        o.put("averageSpeedKmh",sum/samples.length()); o.put("samples",samples);
        o.put("source","BikeComputer"); o.put("dateEstimated",true);
        AtomicFile file=new AtomicFile(target); FileOutputStream out=null;
        try {
            out=file.startWrite(); out.write(o.toString().getBytes(StandardCharsets.UTF_8));
            file.finishWrite(out);
        } catch (Exception e) { if(out!=null) file.failWrite(out); throw e; }
    }
    private static double number(String value) throws IOException {
        try {
            double n=Double.parseDouble(value);
            if (!Double.isFinite(n)) throw new NumberFormatException();
            return n;
        } catch (NumberFormatException e) { throw new IOException("Valore CSV non valido",e); }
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
    // Backup of completed rides only. Restore merges by ID, never overwrites.
    public JSONObject exportBackup() throws Exception {
        JSONObject root = new JSONObject();
        root.put("format", "BikeComputer-backup-v1");
        JSONArray rides = new JSONArray();
        for (JSONObject o : list()) if (o.has("end")) rides.put(o);
        root.put("rides", rides);
        return root;
    }
    public int restoreBackup(JSONObject root) throws Exception {
        if (!"BikeComputer-backup-v1".equals(root.optString("format")))
            throw new IOException("Backup non riconosciuto");
        JSONArray rides = root.getJSONArray("rides");
        // Validate the entire archive before writing anything.
        for (int i=0;i<rides.length();i++) {
            JSONObject o=rides.getJSONObject(i);
            String id=o.getString("id");
            if (!id.matches("[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}") ||
                !o.has("end") || o.optJSONArray("samples")==null)
                throw new IOException("Uscita non valida nel backup");
        }
        int restored=0;
        for (int i=0;i<rides.length();i++) {
            JSONObject o=rides.getJSONObject(i);
            File target=new File(dir,o.getString("id")+".json");
            if (target.exists()) continue;
            AtomicFile file=new AtomicFile(target); FileOutputStream out=null;
            try {
                out=file.startWrite(); out.write(o.toString().getBytes(StandardCharsets.UTF_8));
                file.finishWrite(out); restored++;
            } catch (Exception e) { if(out!=null) file.failWrite(out); throw e; }
        }
        return restored;
    }

}
