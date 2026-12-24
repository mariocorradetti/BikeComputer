"""Divide l'anteprima BikeComputer in tile PNG per la microSD."""
from pathlib import Path
import json
from PIL import Image

root = Path(__file__).resolve().parent
src = root / "map_data" / "castel_di_sangro_preview.png"
out = root / "map_data" / "sd_map" / "detail"
if not src.exists():
    raise SystemExit(f"Anteprima non trovata: {src}")
with Image.open(src) as im:
    w, h = im.size
    if (w, h) != (2048, 2048):
        raise SystemExit(f"Dimensioni inattese: {w} x {h}; attese 2048 x 2048")
    out.mkdir(parents=True, exist_ok=True)
    for y in range(8):
        for x in range(8):
            tile = im.crop((x*256, y*256, (x+1)*256, (y+1)*256))
            tile.save(out / f"{x}_{y}.png", optimize=True)
meta = {
    "width": w, "height": h, "tile_size": 256,
    "tiles_x": 8, "tiles_y": 8,
    "center_lat": 41.778, "center_lon": 14.111,
    "width_m": 25000, "height_m": 25000,
    "projection": "local_equirectangular",
    "meters_per_degree_lat": 111320.0,
    "attribution": "© OpenStreetMap contributors (ODbL)"
}
(out / "metadata.json").write_text(json.dumps(meta, indent=2, ensure_ascii=False), encoding="utf-8")
total = sum(f.stat().st_size for f in out.iterdir() if f.is_file())
print(f"OK: 64 tile PNG create in {out}")
print(f"Dimensione totale: {total / 1024 / 1024:.2f} MB")
print("Copia la cartella sd_map sulla SD rinominandola maps.")
