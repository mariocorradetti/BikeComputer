"""Prepara una piramide di tile PNG dalla anteprima cartografica.
Solo PC: non modifica la microSD. I livelli ridotti derivano dal rendering
5 km; non aggiungono dettaglio geografico. © OpenStreetMap contributors.
"""
from pathlib import Path
import json
from PIL import Image

ROOT = Path(__file__).resolve().parent / "map_data"
SOURCE = ROOT / "anteprima_dettaglio.png"
OUT = ROOT / "piramide_dettaglio"
TILE = 256
LAT, LON = 41.778, 14.111
SIZE_M = 5000

def main():
    if not SOURCE.exists():
        raise SystemExit("Prima esegui: python genera_mappa_dettaglio.py")
    with Image.open(SOURCE) as src:
        im = src.convert("RGB")
    if im.size != (2048, 2048):
        raise SystemExit("Dimensione inattesa: serve anteprima 2048 x 2048.")
    levels = []
    for z, size in enumerate((256, 512, 1024, 2048)):
        layer = im if size == 2048 else im.resize((size, size), Image.Resampling.LANCZOS)
        folder = OUT / str(z)
        folder.mkdir(parents=True, exist_ok=True)
        n = size // TILE
        for y in range(n):
            for x in range(n):
                layer.crop((x*TILE, y*TILE, (x+1)*TILE, (y+1)*TILE)).save(folder / f"{x}_{y}.png", optimize=True)
        levels.append({"level": z, "pixels": size, "tiles_per_side": n, "meters_per_pixel": SIZE_M / size})
    metadata = {"version": 1, "center_lat": LAT, "center_lon": LON,
                "size_m": SIZE_M, "tile_size": TILE, "levels": levels,
                "projection": "local_equirectangular", "attribution": "© OpenStreetMap contributors"}
    (OUT / "metadata.json").write_text(json.dumps(metadata, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"OK: {OUT}")
    for level in levels:
        print(f"Zoom {level['level']}: {level['tiles_per_side']} x {level['tiles_per_side']} tile, {level['meters_per_pixel']:.2f} m/px")
    print("85 tile + metadata.json. MicroSD non modificata.")

if __name__ == "__main__":
    main()
