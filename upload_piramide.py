"""Trasferisce la piramide via USB. Non cancella la vecchia mappa né le uscite."""
from pathlib import Path
import time, zlib
import serial
ROOT = Path(__file__).resolve().parent / "map_data" / "piramide_dettaglio"
PORT = "COM5"

def main():
    files = [(ROOT / str(z) / f"{x}_{y}.png", f"z{z}_{x}_{y}.png")
             for z in range(4) for y in range(1 << z) for x in range(1 << z)]
    files.append((ROOT / "metadata.json", "pyramid.json"))
    for path, _ in files:
        if not path.is_file() or not 0 < path.stat().st_size <= 1048576:
            raise SystemExit(f"File mancante o troppo grande: {path}")
    with serial.Serial(PORT, 115200, timeout=1, write_timeout=5) as s:
        time.sleep(2)
        s.reset_input_buffer()
        def command(line):
            s.write((line + "\n").encode("ascii"))
            s.flush()
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                reply = s.readline().decode("utf-8", errors="replace").strip()
                if reply.startswith("[MAP]"):
                    if reply == "[MAP] OK": return
                    raise RuntimeError(reply)
            raise TimeoutError("Nessuna risposta MAP: verifica COM5 e firmware aggiornato")
        try:
            command("MAP_ABORT")
            for i, (path, name) in enumerate(files, 1):
                data = path.read_bytes()
                command(f"MAP_BEGIN {name} {len(data)}")
                for offset in range(0, len(data), 64):
                    command("MAP_DATA " + data[offset:offset+64].hex())
                command(f"MAP_END {zlib.crc32(data):08x}")
                print(f"[{i}/{len(files)}] {name} OK", flush=True)
        except Exception:
            try: command("MAP_ABORT")
            except Exception: pass
            raise
    print("Piramide trasferita. Vecchia mappa e uscite conservate.")

if __name__ == "__main__": main()
