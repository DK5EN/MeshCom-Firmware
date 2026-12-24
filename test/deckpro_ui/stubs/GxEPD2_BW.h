// E-paper panel for the host rig: counts the refreshes instead of driving SPI.
#pragma once
#include <stdint.h>

#define GxEPD_BLACK 0x0000

inline int g_epd_full, g_epd_partial;

struct GxEPD2_310_GDEQ031T10 { static const int HEIGHT = 320; };

template <typename Panel, const int page_height> class GxEPD2_BW {
public:
    void setFullWindow() { full = true; }
    void setPartialWindow(int, int, int, int) { full = false; }
    void firstPage() {}
    bool nextPage() { full ? g_epd_full++ : g_epd_partial++; return false; }
    void drawInvertedBitmap(int, int, const uint8_t *, int, int, int) {}
    void hibernate() {}
private:
    bool full = false;
};
