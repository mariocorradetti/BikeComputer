"""Scarica strade e sentieri OSM per la mappa BikeComputer 100 x 100 km."""
import json
import math
import time
from pathlib import Path
from urllib.request import Request, urlopen
from urllib.parse import urlencode

LAT, LON = 41.778, 14.111
SIZE_M = 100000
GRID = 4
ROOT = Path(__file__).resolve().parent / "map_data"
CACHE = ROOT / "osm_100km_parts"
URL = "https://overpass-api.de/api/interpreter"
KINDS = "motorway|trunk|primary|secondary|tertiary|unclassified|residential|cycleway|path|track"


def main():
    CACHE.mkdir(parents=True, exist_ok=True)
    dy = SIZE_M / 111320.0
    dx = SIZE_M / (111320.0 * math.cos(math.radians(LAT)))
    south, west = LAT - dy / 2, LON - dx / 2
    ways = {}
    for y in range(GRID):
        for x in range(GRID):
            part = CACHE / f"part_{x}_{y}.json"
            if part.exists():
                result = json.loads(part.read_text(encoding="utf-8"))
                print(f"Cache {x+1},{y+1}", flush=True)
            else:
                bbox = (south + y*dy/GRID, west + x*dx/GRID,
                        south + (y+1)*dy/GRID, west + (x+1)*dx/GRID)
                bounds = ",".join(f"{v:.7f}" for v in bbox)
                query = f'[out:json][timeout:180];way["highway"~"^({KINDS})$"]({bounds});out geom;'
                req = Request(URL, data=urlencode({"data": query}).encode("utf-8"),
                              headers={"User-Agent": "BikeComputerMap/1.0"})
                print(f"Download settore {y*GRID+x+1}/{GRID*GRID}...", flush=True)
                try:
                    with urlopen(req, timeout=240) as response:
                        result = json.load(response)
                    if "elements" not in result or "remark" in result:
                        raise RuntimeError("Risposta incompleta: " + str(result.get("remark", "")))
                    part.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
                except Exception as exc:
                    raise SystemExit(f"Errore settore {x},{y}: {exc}. Riprova: i settori completati restano in cache.")
                time.sleep(2)
            for e in result["elements"]:
                if e.get("type") == "way" and "geometry" in e:
                    ways[e["id"]] = e
    target = ROOT / "castel_di_sangro_roads_100km.json"
    target.write_text(json.dumps({"elements": list(ways.values())}, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    print(f"OK: {len(ways)} strade/sentieri; file: {target}", flush=True)
    print("Dati © OpenStreetMap contributors (ODbL).")


if __name__ == "__main__":
    main()
