"""Upload generated map tiles over USB to the ESP32 SD card."""
from pathlib import Path
import argparse
import time
import zlib
import serial

PORT = "COM5"
BAUD = 115200
ROOT = Path(__file__).resolve().parent / "map_data" / "sd_map" / "detail"


def main():
    parser = argparse.ArgumentParser(description="Trasferimento mappe BikeComputer")
    parser.add_argument("--clear-only", action="store_true", help="Elimina solo i 64 tasselli della vecchia mappa e metadata.json")
    args = parser.parse_args()
    tiles = [ROOT / f"{x}_{y}.png" for y in range(8) for x in range(8)]
    files = tiles + [ROOT / "metadata.json"]
    missing = [str(p) for p in files if not p.is_file()]
    if missing and not args.clear_only:
        raise SystemExit("File mancanti: " + ", ".join(missing))
    with serial.Serial(PORT, BAUD, timeout=1, write_timeout=5) as s:
        time.sleep(2)
        s.reset_input_buffer()

        def command(line):
            s.write((line + "\n").encode("ascii"))
            s.flush()
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                reply = s.readline().decode("utf-8", errors="replace").strip()
                if reply.startswith("[MAP]"):
                    if reply == "[MAP] OK":
                        return
                    raise RuntimeError(reply)
            raise TimeoutError("Nessuna risposta MAP: verifica firmware e COM5")

        try:
            command("MAP_ABORT")
            if args.clear_only:
                command("MAP_CLEAR CONFIRM")
                print("Vecchia mappa rimossa; dati delle uscite non modificati.")
                return
            for i, path in enumerate(files, 1):
                data = path.read_bytes()
                command(f"MAP_BEGIN {path.name} {len(data)}")
                for offset in range(0, len(data), 64):
                    command("MAP_DATA " + data[offset:offset+64].hex())
                command(f"MAP_END {zlib.crc32(data):08x}")
                print(f"[{i}/{len(files)}] {path.name} OK", flush=True)
        except Exception:
            try:
                command("MAP_ABORT")
            except Exception:
                pass
            raise
    print("Mappa trasferita sulla SD in /maps/detail")


if __name__ == "__main__":
    main()

