# Embed the same logo used by Android in the firmware.
Import("env")
from pathlib import Path
src = Path(env.subst("$PROJECT_DIR")) / "android-app/app/src/main/res/drawable-nodpi/bike_logo_image.png"
dst = Path(env.subst("$PROJECT_BUILD_DIR")) / "bike_logo_png.h"
dst.parent.mkdir(parents=True, exist_ok=True)
data = src.read_bytes()
dst.write_text("#pragma once\n#include <Arduino.h>\nstatic const uint8_t bikeLogoPng[] PROGMEM = {" + ",".join(str(b) for b in data) + "};\n")
env.Append(CPPPATH=[str(dst.parent)])
