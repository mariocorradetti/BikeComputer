package it.bikecomputer.app;

import android.bluetooth.*;
import android.os.Handler;
import android.os.Looper;
import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.UUID;
import java.util.zip.CRC32;

// One request at a time; all methods called on the main thread.
public final class RideSync {
    public static final UUID COMMAND=UUID.fromString("7e8a0004-6f43-4b9e-9f62-4b696b65434f");
    public static final UUID REPLY=UUID.fromString("7e8a0005-6f43-4b9e-9f62-4b696b65434f");
    public interface Listener { void status(String message); void finished(); void progress(int percent); }
    private final SessionStore store;
    private final Listener listener;
    private final Handler handler=new Handler(Looper.getMainLooper());
    private BluetoothGatt g;
    private BluetoothGattCharacteristic command;
    private int op, id, recovered, count, offset;
    private long size, crc;
    private boolean busy, writeDone, responseDone;
    private int payload = 14;
    // Set only from the actual negotiated ATT MTU; default supports old devices.
    public void setMtu(int mtu) { payload = Math.max(14, Math.min(238, mtu - 9)); }
    public interface SdListener {
        void loaded(java.util.List<SdEntry> entries);
        void error(String message);
        default void progress(int files) {}
    }
    public static final class SdEntry {
        public int index; public long size, hash; public boolean removable; public String path;
    }
    private SdListener sdListener;
    private java.util.ArrayList<SdEntry> sdEntries;
    private ByteArrayOutputStream sdPath;
    private int sdIndex, sdOffset;
    private long sdHash;
    private boolean sdMode;
    public void browseSd(BluetoothGatt g, BluetoothGattCharacteristic cmd, SdListener listener) {
        if (busy) return;
        this.g=g; command=cmd; sdListener=listener; sdMode=true; busy=true;
        sdEntries=new java.util.ArrayList<>(); sdIndex=0; sdOffset=0; sdPath=new ByteArrayOutputStream();
        sdRequest(5,0);
    }
    public void deleteSd(BluetoothGatt g, BluetoothGattCharacteristic cmd, SdEntry entry, SdListener listener) {
        if (busy || !entry.removable) return;
        this.g=g; command=cmd; sdListener=listener; sdMode=true; busy=true;
        sdIndex=entry.index; sdHash=entry.hash; sdRequest(6,sdHash);
    }
    private int sdChunk() { return Math.max(7, Math.min(231, payload - 7)); }
    private void sdRequest(int op,long value) {
        this.op=op; writeDone=false; responseDone=false; response=null;
        ByteBuffer b=ByteBuffer.allocate(9).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte)op).putInt(sdIndex);
        if(op==5) { b.putShort((short)sdOffset); b.put((byte)sdChunk()); } else b.putInt((int)value);
        byte[] data=new byte[b.position()]; b.flip(); b.get(data);
        command.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT); command.setValue(data);
        handler.removeCallbacks(timeout); handler.postDelayed(timeout,15000);
        if(!g.writeCharacteristic(command)) fail("Richiesta SD non inviata");
    }
    private boolean deleting; private int deleted;
    private byte[] response;
    private ByteArrayOutputStream bytes;
    private final Runnable timeout=()->fail("Timeout trasferimento; riprova. File non confermati conservati.");
    public RideSync(SessionStore store, Listener listener) { this.store=store; this.listener=listener; }
    public boolean busy() { return busy; }
    public void start(BluetoothGatt g, BluetoothGattCharacteristic command) {
        if (busy) return;
        this.g=g; this.command=command; count=0; busy=true; deleting=false; listener.progress(0);
        list();
    }
    public void deleteAll(BluetoothGatt g, BluetoothGattCharacteristic command) {
        if (busy) return;
        this.g=g; this.command=command; busy=true; deleting=true; deleted=0;
        listener.progress(0); listener.status("Eliminazione uscite sul dispositivo…"); send(4,0,false);
    }
    public void cancel() {
        handler.removeCallbacks(timeout); busy=false; g=null; command=null; bytes=null; sdMode=false;
    }
    private void fail(String msg) {
        if (!busy) return;
        SdListener sd=sdMode?sdListener:null; cancel(); if(sd!=null) sd.error(msg); else { listener.status(msg); listener.finished(); }
    }
    private void done() {
        int n=count; cancel(); listener.status("Sincronizzazione completata: "+n+" uscite"); listener.finished();
    }
    private void list() { send(1,count,false); }
    private void send(int op, long value, boolean file) {
        if (!busy) return;
        this.op=op; writeDone=false; responseDone=false; response=null;
        ByteBuffer b=ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte)op).putInt((int)value);
        if (file) {
            b.putShort((short)id).put((byte)recovered);
            if (op==3) b.putInt((int)crc);
            if (op==2 && payload>14) b.put((byte)payload);
        }
        byte[] data=new byte[b.position()]; b.flip(); b.get(data);
        command.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        command.setValue(data);
        handler.removeCallbacks(timeout); handler.postDelayed(timeout,15000);
        if (!g.writeCharacteristic(command)) fail("Impossibile inviare richiesta BLE");
    }
    public void written(BluetoothGatt source, int status) {
        if (!busy || source!=g) return;
        if (status!=BluetoothGatt.GATT_SUCCESS) { fail("Errore scrittura BLE "+status); return; }
        writeDone=true; advance();
    }
    public void received(BluetoothGatt source, byte[] data) {
        if (!busy || source!=g || data==null || data.length<2 || (data[0]&255)!=(op|128)) return;
        response=data.clone(); responseDone=true; advance();
    }
    private void advance() {
        if (!busy || !writeDone || !responseDone) return;
        handler.removeCallbacks(timeout);
        byte[] data=response;
        try {
            ByteBuffer b=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
            b.get(); int status=b.get()&255;
            if (sdMode) {
                if(op==6) {
                    if(status!=0) throw new Exception("Eliminazione non consentita o file cambiato");
                    SdListener cb=sdListener; cancel(); cb.loaded(null); return;
                }
                if(status==1) {
                    if(sdOffset!=0) throw new Exception("Elenco SD incompleto");
                    SdListener cb=sdListener; java.util.List<SdEntry> result=sdEntries;
                    cancel(); cb.loaded(result); return;
                }
                if(status!=0 || data.length<13) throw new Exception("Scheda SD non disponibile");
                long size=Integer.toUnsignedLong(b.getInt()), hash=Integer.toUnsignedLong(b.getInt());
                boolean removable=b.get()!=0; int offset=b.getShort()&65535;
                if(offset!=sdOffset) throw new Exception("Offset SD non valido");
                if(sdOffset==0) sdHash=hash;
                if(hash!=sdHash) throw new Exception("Elenco SD cambiato");
                int len=data.length-13;
                sdPath.write(data,13,len); sdOffset+=len;
                if(sdOffset>1024) throw new Exception("Percorso troppo lungo");
                if(len==sdChunk()) { sdRequest(5,0); return; }
                SdEntry e=new SdEntry(); e.index=sdIndex; e.size=size; e.hash=hash;
                e.removable=removable; e.path=new String(sdPath.toByteArray(),StandardCharsets.UTF_8);
                sdEntries.add(e); sdIndex++; sdListener.progress(sdIndex); sdOffset=0; sdPath=new ByteArrayOutputStream();
                if(sdIndex>10000) throw new Exception("Troppi file SD");
                sdRequest(5,0); return;
            }
            if (op==4) {
                if (status==1) { int n=deleted; cancel(); listener.status("Eliminate "+n+" uscite dal dispositivo"); listener.finished(); return; }
                if (status!=0) throw new Exception("Eliminazione non riuscita");
                deleted++; listener.status("Eliminate "+deleted+" uscite…"); send(4,0,false);
            } else if (op==1) {
                if (status==1) { done(); return; }
                if (status!=0 || data.length!=13) throw new Exception("Elenco non valido");
                id=b.getShort()&65535; recovered=b.get()&255;
                size=Integer.toUnsignedLong(b.getInt()); crc=Integer.toUnsignedLong(b.getInt());
                if (id>=10000 || recovered>1 || size==0 || size>16*1024*1024) throw new Exception("Dimensione o ID non valido");
                bytes=new ByteArrayOutputStream((int)size); offset=0;
                listener.status("Trasferimento uscita "+id+"…");
                send(2,0,true);
            } else if (op==2) {
                if (status!=0 || data.length<=6 || Integer.toUnsignedLong(b.getInt())!=offset || offset+data.length-6>size)
                    throw new Exception("Blocco BLE non valido");
                bytes.write(data,6,data.length-6); offset+=data.length-6;
                listener.progress((int)(100L*offset/size));
                if (offset<size) { send(2,offset,true); return; }
                byte[] all=bytes.toByteArray(); CRC32 check=new CRC32(); check.update(all);
                if (check.getValue()!=crc) throw new Exception("CRC errato: file conservato sul dispositivo");
                String key=String.format(java.util.Locale.US,"ride_%04d%s:%d:%08x",id,recovered!=0?"_recovered":"",size,crc);
                store.importRide(key,new String(all,StandardCharsets.UTF_8));
                bytes=null; count++; list();
            } else if (op==3) {
                if (status!=0) throw new Exception("Salvata sul telefono, cancellazione non confermata");
                count++; list(); // after deletion the next file is again index zero
            }
        } catch (Exception e) { fail("Sincronizzazione interrotta: "+e.getMessage()); }
    }
}
