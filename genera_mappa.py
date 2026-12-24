"""BikeComputer: anteprima stradale locale, senza download."""
import json, math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent
src = root / "map_data" / "castel_di_sangro_roads.json"
lat, lon = 41.778, 14.111
size = 2048
k = 111320.0
kx = k * math.cos(math.radians(lat))
def xy(n):
    return ((n["lon"]-lon)*kx/25000*size+size/2,
            (lat-n["lat"])*k/25000*size+size/2)

styles = {
    "path": (2, "#98764f"), "track": (2, "#a88960"),
    "cycleway": (4, "#408d72"), "residential": (3, "#a59b90"),
    "unclassified": (4, "#968b7e"), "tertiary": (6, "#e5b34f"),
    "secondary": (8, "#e59a36"), "primary": (10, "#db743c"),
    "trunk": (12, "#d25d49"), "motorway": (14, "#b94c62"),
}
order = ["path","track","residential","unclassified","cycleway","tertiary","secondary","primary","trunk","motorway"]
data = json.loads(src.read_text(encoding="utf-8"))
ways = [e for e in data["elements"] if e.get("type") == "way"
        and e.get("tags", {}).get("highway") in styles and "geometry" in e]
if not ways:
    raise SystemExit("Nessuna strada trovata nel JSON")
im = Image.new("RGB", (size, size), "#f2eee3")
draw = ImageDraw.Draw(im)
labels = []
for way in sorted(ways, key=lambda w: order.index(w["tags"]["highway"])):
    kind = way["tags"]["highway"]
    width, color = styles[kind]
    pts = [xy(n) for n in way["geometry"] if n and "lat" in n and "lon" in n]
    if len(pts) < 2:
        continue
    if kind in ("path", "track"):
        phase = 0.0
        for (x1,y1),(x2,y2) in zip(pts,pts[1:]):
            length = math.hypot(x2-x1,y2-y1)
            if length == 0: continue
            t = 0.0
            while t < length:
                step = min(6.0 - phase % 6.0, length-t)
                if int(phase // 6) % 2 == 0:
                    draw.line([(x1+(x2-x1)*t/length,y1+(y2-y1)*t/length),
                               (x1+(x2-x1)*(t+step)/length,y1+(y2-y1)*(t+step)/length)], fill=color,width=width)
                t += step
                phase = (phase + step) % 12.0
    else:
        draw.line(pts, fill=color, width=width)
    if kind in ("primary","secondary","trunk","motorway"):
        name = way["tags"].get("ref") or way["tags"].get("name")
        if name:
            labels.append((name,pts[len(pts)//2]))
try:
    font = ImageFont.truetype("arial.ttf", 20)
except OSError:
    font = ImageFont.load_default()
used = []
for name,(x,y) in labels:
    if not (20 < x < size-100 and 20 < y < size-30): continue
    if any(n == name and math.hypot(x-a,y-b)<350 for n,a,b in used): continue
    if any(math.hypot(x-a,y-b)<100 for _,a,b in used): continue
    draw.text((x,y),name,font=font,fill="#453e36",stroke_width=2,stroke_fill="#f2eee3")
    used.append((name,x,y))
out = root / "map_data" / "castel_di_sangro_preview.png"
im.save(out, optimize=True)
print(f"OK: {len(ways)} strade/sentieri; {len(used)} etichette stradali")
print(f"Anteprima: {out}")
print("Dati © OpenStreetMap contributors (ODbL).")
