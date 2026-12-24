"""Scarica dati OSM dettagliati per il test cartografico 5 x 5 km."""
import json
import math
from pathlib import Path
from urllib.request import Request, urlopen
from urllib.parse import urlencode

LAT, LON = 41.778, 14.111
SIZE_M = 5000
ROOT = Path(__file__).resolve().parent / "map_data"
TARGET = ROOT / "castel_di_sangro_detail.json"
URL = "https://overpass-api.de/api/interpreter"


def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    dy = SIZE_M / 111320 / 2
    dx = SIZE_M / (111320 * math.cos(math.radians(LAT))) / 2
    bbox = f"{LAT-dy:.7f},{LON-dx:.7f},{LAT+dy:.7f},{LON+dx:.7f}"
    query = f"""[out:json][timeout:180];
(
  way["highway"]({bbox});
  way["building"]({bbox});
  way["waterway"]({bbox});
  way["natural"~"^(water|wood|scrub)$"]({bbox});
  way["landuse"]({bbox});
  way["leisure"]({bbox});
  node["amenity"]({bbox});
  node["tourism"]({bbox});
  way["railway"]({bbox});
);
out geom;
"""
    req = Request(URL, data=urlencode({"data": query}).encode("utf-8"),
                  headers={"User-Agent": "BikeComputerMap/1.0"})
    print("Download cartografia dettagliata 5 x 5 km...", flush=True)
    try:
        with urlopen(req, timeout=240) as response:
            data = json.load(response)
        if "elements" not in data or "remark" in data:
            raise RuntimeError("Risposta incompleta: " + str(data.get("remark", "")))
        temp = TARGET.with_suffix(".tmp")
        temp.write_text(json.dumps(data, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
        temp.replace(TARGET)
    except Exception as exc:
        raise SystemExit(f"Download fallito: {exc}. Riprova piu tardi.")
    print(f"OK: {len(data['elements'])} elementi; {TARGET.stat().st_size/1048576:.1f} MB")
    print(f"File: {TARGET}")
    print("Dati © OpenStreetMap contributors (ODbL).")


if __name__ == "__main__":
    main()
