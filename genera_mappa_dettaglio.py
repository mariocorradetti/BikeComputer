"""Anteprima cartografica 5 km: rendering locale dei dati OSM."""
import json, math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent / "map_data"
LAT, LON = 41.778, 14.111
SIZE_M, PIX = 5000, 2048
K = 111320.0
KX = K * math.cos(math.radians(LAT))

def xy(n):
    return ((n["lon"]-LON)*KX/SIZE_M*PIX+PIX/2,
            (LAT-n["lat"])*K/SIZE_M*PIX+PIX/2)

def font(size):
    for name in ("arial.ttf", "DejaVuSans.ttf"):
        try: return ImageFont.truetype(name, size)
        except OSError: pass
    return ImageFont.load_default()

def main():
    data = json.loads((ROOT/"castel_di_sangro_detail.json").read_text(encoding="utf-8"))
    im = Image.new("RGB", (PIX, PIX), "#f2efe9")
    d = ImageDraw.Draw(im)
    elements = data["elements"]
    ways = []
    for e in elements:
        pts = [xy(n) for n in e.get("geometry", []) if n and "lat" in n and "lon" in n]
        if len(pts) >= 2: ways.append((e.get("tags", {}), pts))
    for tags, pts in ways:
        if len(pts)<3: continue
        if tags.get("natural") == "wood" or tags.get("landuse") in ("forest", "grass", "meadow", "recreation_ground") or tags.get("leisure") in ("park", "pitch"):
            d.polygon(pts, fill="#cde3b4")
        elif tags.get("natural") == "water" or tags.get("landuse") == "reservoir":
            d.polygon(pts, fill="#a8d5eb")
    for tags, pts in ways:
        if "building" in tags and len(pts)>=3:
            d.polygon(pts, fill="#d7c7b9", outline="#b9a99d")
        if "waterway" in tags: d.line(pts, fill="#78b8db", width=3)
        if "railway" in tags: d.line(pts, fill="#777777", width=3)
    styles = {"path":(2,"#b39774"),"track":(3,"#b39774"),"footway":(2,"#b39774"),
              "cycleway":(3,"#70a98c"),"residential":(5,"#ffffff"),"unclassified":(6,"#ffffff"),
              "tertiary":(8,"#f8e6a3"),"secondary":(10,"#f8ce79"),"primary":(12,"#f6b27a"),
              "trunk":(14,"#ee9b8a"),"motorway":(16,"#dc8898")}
    roads = [(t,p) for t,p in ways if t.get("highway") in styles]
    roads.sort(key=lambda v: styles[v[0]["highway"]][0])
    for t,p in roads:
        w,c = styles[t["highway"]]
        d.line(p, fill="#b9aa99", width=w+2, joint="curve")
        d.line(p, fill=c, width=w, joint="curve")
    # Etichette orizzontali con controllo delle sovrapposizioni.
    used = []
    f = font(12)
    for t,p in sorted(roads, key=lambda v: -styles[v[0]["highway"]][0]):
        name = t.get("name")
        if not name or len(p)<2: continue
        x,y = p[len(p)//2]
        if not (0<x<PIX and 0<y<PIX): continue
        b = d.textbbox((x,y), name, font=f, anchor="mm", stroke_width=2)
        if any(b[0]<q[2] and b[2]>q[0] and b[1]<q[3] and b[3]>q[1] for q in used): continue
        d.text((x,y), name, font=f, anchor="mm", fill="#50483e", stroke_width=2, stroke_fill="#ffffff")
        used.append(b)
    out = ROOT/"anteprima_dettaglio.png"
    im.save(out)
    print(f"OK: {out} ({out.stat().st_size/1048576:.1f} MB)")
    print("Anteprima soltanto: SD non modificata. © OpenStreetMap contributors.")

if __name__ == "__main__": main()
