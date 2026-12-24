"""BikeComputer: scarica strade e sentieri per una prima area di prova."""
import json
from pathlib import Path
from urllib.request import Request, urlopen
from urllib.parse import urlencode

LAT, LON = 41.778, 14.111
bbox = f"{LAT-12.5/111.32:.6f},{LON-12.5/(111.32*__import__('math').cos(__import__('math').radians(LAT))):.6f},{LAT+12.5/111.32:.6f},{LON+12.5/(111.32*__import__('math').cos(__import__('math').radians(LAT))):.6f}"
query = f"""[out:json][timeout:120];
way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|cycleway|path|track)$"]({bbox});
out geom;"""
url = "https://overpass-api.de/api/interpreter"
data = urlencode({"data": query}).encode("utf-8")
req = Request(url, data=data, headers={"User-Agent": "BikeComputerMapTest/1.0"})
print("Scaricamento dati OpenStreetMap (25 x 25 km)...", flush=True)
try:
    with urlopen(req, timeout=180) as response:
        result = json.load(response)
    if "elements" not in result or "remark" in result:
        raise RuntimeError("Risposta Overpass incompleta: " + str(result.get("remark", "")))
    folder = Path(__file__).resolve().parent / "map_data"
    folder.mkdir(exist_ok=True)
    target = folder / "castel_di_sangro_roads.json"
    target.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    print(f"OK: {len(result['elements'])} strade/sentieri; file: {target}")
    print("Dati © OpenStreetMap contributors (ODbL).")
except Exception as exc:
    print("ERRORE:", exc)
    print("Riprova piu tardi se il servizio Overpass e occupato.")
    raise SystemExit(1)
