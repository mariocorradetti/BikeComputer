#include "bike_computer.h"
#include <SD_MMC.h>
#include <PNGdec.h>

void drawCenteredText(const char*, int, int, int, uint16_t);
bool gpsHasFix();
double gpsLatitude();
double gpsLongitude();

namespace {
PNG png;
uint16_t line[256];
struct View { int left, top; };
constexpr int Y0 = 35, Y1 = 263;
int mapZoom = 3;
constexpr double LAT0 = 41.778, LON0 = 14.111;
constexpr double MDEG = 111320.0;
constexpr double PI_D = 3.141592653589793;
constexpr double M_PER_LON = MDEG * cos(LAT0 * PI_D / 180.0);

void* openTile(const char* name, int32_t* size) {
    File* f = new File(SD_MMC.open(name, FILE_READ));
    if (!*f) { delete f; return nullptr; }
    *size = f->size();
    return f;
}
void closeTile(void* h) { File* f = static_cast<File*>(h); if (f) { f->close(); delete f; } }
int32_t readTile(PNGFILE* p, uint8_t* buf, int32_t n) {
    return static_cast<File*>(p->fHandle)->read(buf, n);
}
int32_t seekTile(PNGFILE* p, int32_t pos) {
    return static_cast<File*>(p->fHandle)->seek(pos) ? pos : 0;
}
int drawLine(PNGDRAW* d) {
    View* v = static_cast<View*>(d->pUser);
    int y = v->top + d->y;
    if (y < Y0 || y >= Y1 || d->iWidth > 256) return 1;
    int x = v->left;
    int start = x < 0 ? -x : 0;
    int end = min((int)d->iWidth, SCREEN_W - x);
    if (start >= end) return 1;
    png.getLineAsRGB565(d, line, PNG_RGB565_LITTLE_ENDIAN, 0xffffffff);
    tft.drawRGBBitmap(x + start, y, line + start, end - start, 1);
    return 1;
}
bool tile(int tx, int ty, int left, int top) {
    char path[64];
    snprintf(path, sizeof(path), "/maps/detail/z%d_%d_%d.png", mapZoom, tx, ty);
    if (png.open(path, openTile, closeTile, readTile, seekTile, drawLine) != PNG_SUCCESS) return false;
    bool ok = false;
    if (png.getWidth() == 256 && png.getHeight() == 256) {
        View v{left, top};
        ok = png.decode(&v, 0) == PNG_SUCCESS;
    }
    png.close();
    return ok;
}
}

void changeMapZoom(int delta) { mapZoom = constrain(mapZoom + delta, 0, 3); }
int getMapZoom() { return mapZoom; }

void renderOfflineMap() {
    bool fix = gpsHasFix();
    double lat = fix ? gpsLatitude() : LAT0;
    double lon = fix ? gpsLongitude() : LON0;
    // Local equirectangular projection; north is at the top.
    int pixels = 256 << mapZoom;
    int count = 1 << mapZoom;
    double px = pixels / 2.0 + (lon - LON0) * M_PER_LON * pixels / 5000.0;
    double py = pixels / 2.0 - (lat - LAT0) * MDEG * pixels / 5000.0;
    tft.fillRect(0, Y0, SCREEN_W, Y1-Y0, BG_COLOR);
    bool inside = px >= 0 && px < pixels && py >= 0 && py < pixels;
    if (!inside) {
        drawCenteredText("FUORI MAPPA", 120, 130, 2, YELLOW_COLOR);
        return;
    }
    int ox = SCREEN_W/2 - (int)lround(px);
    int oy = (Y0+Y1)/2 - (int)lround(py);
    bool any = false;
    for (int ty=0; ty<count; ++ty) for (int tx=0; tx<count; ++tx) {
        int x=ox+tx*256, y=oy+ty*256;
        if (x >= SCREEN_W || x+256 <= 0 || y >= Y1 || y+256 <= Y0) continue;
        any |= tile(tx, ty, x, y);
    }
    if (!any) { drawCenteredText("MAPPA NON DISPONIBILE",120,130,1,YELLOW_COLOR); return; }
    if (fix) {
        int x=SCREEN_W/2, y=(Y0+Y1)/2;
        tft.fillCircle(x,y,7,0x0000);
        tft.fillCircle(x,y,5,0xf800);
        tft.drawCircle(x,y,7,0xffff);
    } else {
        tft.fillRect(0,Y0,SCREEN_W,16,0x0000);
        tft.setTextSize(1); tft.setTextColor(YELLOW_COLOR);
        tft.setCursor(5,Y0+4); tft.print("GPS NO FIX - MAP CENTER");
    }
}
