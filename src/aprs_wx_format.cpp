#include "aprs_wx_format.h"

#include <math.h>
#include <stdio.h>

static bool wxFinite(float x)
{
    return x == x && x <= 3.4e38f && x >= -3.4e38f;
}

// degrees -> DDMM.mm (minutes clamped so rounding never prints "60.00")
static double aprsDm(double coord)
{
    double v = fabs(coord);
    int deg = (int)v;
    double minutes = (v - (double)deg) * 60.0;
    if(minutes > 59.99)
        minutes = 59.99;
    return ((double)deg * 100.0) + minutes;
}

int aprsWxKmhToMph(float kmh)
{
    if(!(kmh >= 0.0f))
        return -1;
    double m = (double)kmh / 1.609344;
    if(m > 999.0)
        return 999;
    return (int)lround(m);
}

// mm -> "r012" / "p012" (hundredths of an inch, 999 at most); no value -> ""
static void aprsRain(char out[5], char letter, float mm)
{
    out[0] = 0x00;
    if(!(mm >= 0.0f))
        return;
    long h = lround((double)mm / 0.254);
    if(h > 999)
        h = 999;
    snprintf(out, 5, "%c%03u", letter, (unsigned)h % 1000u);
}

bool aprsWxFormatBody(char *out, size_t out_len,
                      double lat, char lat_c, double lon, char lon_c,
                      float temp_c, float hum, float qnh_hpa)
{
    return aprsWxFormatBodyWind(out, out_len, lat, lat_c, lon, lon_c, temp_c, hum, qnh_hpa, -1, -1);
}

bool aprsWxFormatBodyWind(char *out, size_t out_len,
                      double lat, char lat_c, double lon, char lon_c,
                      float temp_c, float hum, float qnh_hpa,
                          int mph_avg, int mph_gust, int wdir_deg, float rain1h_mm, float rain24h_mm)
{
    if(out == NULL || out_len == 0)
        return false;

    out[0] = 0x00;

    if(fabs(lat) < 1e-6 && fabs(lon) < 1e-6)
        return false;

    if(lat_c != 'N' && lat_c != 'S')
        lat_c = (lat < 0.0) ? 'S' : 'N';
    if(lon_c != 'E' && lon_c != 'W')
        lon_c = (lon < 0.0) ? 'W' : 'E';

    const bool have_temp = wxFinite(temp_c);   // 0.0 C is a reading; NAN = no sensor
    const bool have_hum = wxFinite(hum) && hum > 0.0f;
    const bool have_baro = wxFinite(qnh_hpa) && qnh_hpa > 0.0f;

    if(!have_temp && !have_hum && !have_baro)
        return false;

    char tw[8] = "t...";
    if(have_temp)
    {
        int tf = (int)lround((double)temp_c * 9.0 / 5.0 + 32.0);
        if(tf < -99)
            tf = -99;
        if(tf > 999)
            tf = 999;
        if(tf < 0)
            snprintf(tw, sizeof(tw), "t-%02d", -tf);
        else
            snprintf(tw, sizeof(tw), "t%03d", tf);
    }

    char hw[6] = {0};
    if(have_hum)
    {
        int hi = (int)lround((double)hum);
        if(hi >= 100)
            hi = 0;     // APRS: h00 means 100 %
        else if(hi < 1)
            hi = 1;
        snprintf(hw, sizeof(hw), "h%02d", hi);
    }

    char bw[8] = {0};
    if(have_baro)
    {
        int bi = (int)lround((double)qnh_hpa * 10.0);
        if(bi < 0)
            bi = 0;
        if(bi > 99999)
            bi = 99999;
        snprintf(bw, sizeof(bw), "b%05d", bi);
    }

    char sw[4] = "...", gw[4] = "...";
    if(mph_avg >= 0)
        snprintf(sw, sizeof(sw), "%03d", mph_avg > 999 ? 999 : mph_avg);
    if(mph_gust >= 0)
        snprintf(gw, sizeof(gw), "%03d", mph_gust > 999 ? 999 : mph_gust);

    char dw[4] = "...";
    if(wdir_deg >= 0 && wdir_deg <= 360)
        snprintf(dw, sizeof(dw), "%03u", (wdir_deg == 0 ? 360u : (unsigned)wdir_deg) % 1000u);

    char r1[5], r24[5];
    aprsRain(r1, 'r', rain1h_mm);
    aprsRain(r24, 'p', rain24h_mm);

    int n = snprintf(out, out_len, "%07.2f%c/%08.2f%c_%s/%sg%s%s%s%s%s%s",
                     aprsDm(lat), lat_c, aprsDm(lon), lon_c, dw, sw, gw, tw, r1, r24, hw, bw);
    if(n < 0 || (size_t)n >= out_len)
    {
        out[0] = 0x00;
        return false;
    }
    return true;
}

// pressure of the selection; *is_qnh tells which one went in (b:qnh has no fall back to the station value: unknown QNH = b omitted)
static float aprsWxPick(const AprsWxInputs &in, bool *is_qnh)
{
    *is_qnh = false;
    if(in.mask & APRSWX_F_QNH)
    {
        if(in.qnh > 0.0f)
        {
            *is_qnh = true;
            return in.qnh;
        }
        if(in.mask & APRSWX_F_BSTA)
            return in.press_station;
        return 0.0f;
    }
    if(in.mask & APRSWX_F_BSTA)
        return in.press_station;
    return 0.0f;
}

static float aprsWxTempPick(const AprsWxInputs &in, bool *is_main)
{
    *is_main = true;
    if(in.mask & APRSWX_F_TMAIN)
        return in.temp_main;
    if(in.mask & APRSWX_F_TSEC)
    {
        *is_main = false;
        return in.temp_second;
    }
    return (float)NAN;
}

AprsWxBuild aprsWxBuildBody(char *out, size_t out_len, const AprsWxInputs &in)
{
    if(out != NULL && out_len > 0)
        out[0] = 0x00;
    if(fabs(in.lat) < 1e-6 && fabs(in.lon) < 1e-6)
        return AWX_NOPOS;

    bool isq, ism;
    const float p = aprsWxPick(in, &isq);
    const float t = aprsWxTempPick(in, &ism);
    const float h = (in.mask & APRSWX_F_HUM) ? in.hum : 0.0f;
    const int a = (in.mask & APRSWX_F_WIND) ? in.mph_avg : -1;
    const int g = ((in.mask & APRSWX_F_WIND) && (in.mask & APRSWX_F_GUST)) ? in.mph_gust : -1;

    const int dir = (a >= 0 || g >= 0) ? in.wdir_deg : -1;
    const bool rain = (in.mask & APRSWX_F_RAIN) != 0;

    if(!aprsWxFormatBodyWind(out, out_len, in.lat, in.lat_c, in.lon, in.lon_c, t, h, p, a, g, dir,
                             rain ? in.rain1h_mm : -1.0f, rain ? in.rain24h_mm : -1.0f))
        return AWX_NOVALUE;
    return AWX_OK;
}

void aprsWxPlainText(char *out, size_t out_len, const AprsWxInputs &in)
{
    if(out == NULL || out_len == 0)
        return;
    out[0] = 0x00;

    char probe[100];
    AprsWxBuild b = aprsWxBuildBody(probe, sizeof(probe), in);
    if(b == AWX_NOPOS)
    {
        snprintf(out, out_len, "No report possible: no position");
        return;
    }
    if(b == AWX_NOVALUE)
    {
        snprintf(out, out_len, "No report possible: no weather value");
        return;
    }

    size_t l = 0;
    #define AWX_ADD(...) do { if(l < out_len) { int _n = snprintf(out + l, out_len - l, __VA_ARGS__); if(_n > 0) l += (size_t)_n; if(l >= out_len) l = out_len - 1; } } while(0)
    #define AWX_SEP() do { if(l > 0) AWX_ADD(" \xC2\xB7 "); } while(0)

    if(in.mask & APRSWX_F_TEMP_ANY)
    {
        bool ism;
        float t = aprsWxTempPick(in, &ism);
        AWX_SEP();
        if(wxFinite(t))
        {
            if(fabsf(t) < 0.05f)
                t = 0.0f;
            AWX_ADD("%.1f \xC2\xB0" "C (%s sensor)", (double)t, ism ? "main" : "second");
        }
        else
            AWX_ADD("temperature: no sensor");
    }
    if(in.mask & APRSWX_F_RAIN)
    {
        const bool r1 = in.rain1h_mm >= 0.0f, r24 = in.rain24h_mm >= 0.0f;
        AWX_SEP();
        if(!r1 && !r24)
            AWX_ADD("rain: no value");
        else
        {
            AWX_ADD("rain ");
            if(r1)
                AWX_ADD("%.1f mm (1 h)", (double)in.rain1h_mm);
            if(r24)
                AWX_ADD("%s%.1f mm (24 h)", r1 ? ", " : "", (double)in.rain24h_mm);
        }
    }
    if(in.mask & APRSWX_F_HUM)
    {
        AWX_SEP();
        if(wxFinite(in.hum) && in.hum > 0.0f)
            AWX_ADD("%d %%", (int)lround((double)in.hum));
        else
            AWX_ADD("humidity: no sensor");
    }
    if(in.mask & APRSWX_F_PRESS_ANY)
    {
        bool isq;
        const float p = aprsWxPick(in, &isq);
        AWX_SEP();
        if(wxFinite(p) && p > 0.0f)
            AWX_ADD("%.1f hPa %s", (double)p, isq ? "QNH" : "station");
        else if((in.mask & APRSWX_F_QNH) && !(in.mask & APRSWX_F_BSTA))
            AWX_ADD("pressure: no QNH (altitude not set)");
        else
            AWX_ADD("pressure: no sensor");
    }
    if(in.mask & APRSWX_F_WIND)
    {
        AWX_SEP();
        const bool gust = (in.mask & APRSWX_F_GUST) && in.mph_gust >= 0;
        if(in.mph_avg < 0 && !gust)
            AWX_ADD("wind: no sensor");
        else
        {
            if(in.mph_avg < 0)
                AWX_ADD("gust %d mph", in.mph_gust);
            else if(gust)
                AWX_ADD("wind %d mph, gust %d mph", in.mph_avg, in.mph_gust);
            else
                AWX_ADD("wind %d mph", in.mph_avg);
            if(in.wdir_deg >= 0)
                AWX_ADD(", from %d \xC2\xB0", in.wdir_deg == 0 ? 360 : in.wdir_deg);
        }
    }
    #undef AWX_SEP
    #undef AWX_ADD
}
