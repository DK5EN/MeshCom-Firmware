// Native Testsuite fuer decodeAPRS() — der Anfang des Test-Orakels aus
// docs/architecture/08-defect-catalogue.md §4.
//
// Die Vektoren sind KEINE Ausgaben des Pruefling-Decoders: es sind echte,
// am 2026-08-21 ueber den MC_TEST_HOOKS-Fang (OnRxDone-Hex-Dump, Mechanismus 2
// aus doc 08 §4) auf 433,175 MHz mitgeschnittene Frames FREMDER Nodes —
// encodiert von deren Firmware, nicht von unserer. Die Sollwerte wurden von
// Hand aus den Roh-Bytes gelesen (Rufzeichen und Payload stehen als
// ASCII im Frame, msg_id steht little-endian in Byte 1..4). Damit ist die
// Suite ein Interop-Orakel: aendert ein kuenftiger Decoder-Umbau das
// Verhalten gegenueber real existierenden Sendern, schlaegt sie fehl.
//
//   pio test -e native_aprs

#include "../../src/mc_text.h"
#include <unity.h>

#include <Arduino.h>
#include <aprs_functions.h>
#include <string>
#include "../support/repo_file.h"
#include <nrf52/WisBlock-API.h>   // Shim aus test/support: s_meshcom_settings

// ---- Stubs fuer die Link-Abhaengigkeiten von aprs_functions.cpp ------------
s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;   // RAK4631 (wie auf der Bench) -- int statt uint8_t: ODR-Begruendung siehe test_txring.cpp (Verdict Finding 4)
int getMOD(void) { return 3; }
// LOG-FORMAT-01: counts the calls for which the real printAsciiBuffer() (loop_functions.cpp, not built
// here) writes its "no decode" line: a type byte the decoder does not know.
static int s_dumps_unknown_type = 0;
void printAsciiBuffer(unsigned char *buf, int len)
{
    if(len >= 4 && buf[0] != 0x21 && buf[0] != 0x3A && buf[0] != 0x40 && buf[0] != 0x41)
        s_dumps_unknown_type++;
}

void setUp(void) {}
void tearDown(void) {}

// Hilfsfunktion: Hex-String -> Bytes
static uint16_t hex2bin(const char *hex, uint8_t *out, uint16_t maxlen)
{
    uint16_t n = 0;
    while (hex[0] && hex[1] && n < maxlen)
    {
        auto nib = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        };
        int h = nib(hex[0]), l = nib(hex[1]);
        if (h < 0 || l < 0) break;
        out[n++] = (uint8_t)((h << 4) | l);
        hex += 2;
    }
    return n;
}

// ---------------------------------------------------------------- Vektoren
//
// Beide Frames wurden am 2026-08-21 gegen 10:57/10:58 UTC auf 433,175 MHz
// vom Bench-RAK4631 (DK5EN-90) mitgeschnitten. Die Sollwerte unten sind von
// Hand aus den Hex-Bytes gelesen (Rufzeichen/Payload stehen als ASCII im
// Frame, msg_id little-endian in Byte 1..4) und gegen die zeitgleich vom
// Geraet geloggten Klartext-Zeilen gegengeprueft.

// VEKTOR 1: Positionsbake ('!', MSG_TYPE_POSITION) von DL2JA-1, relayed
// ueber DL2JA-2 — fremde Firmware, RSSI -109 dBm (echter Fern-Node).
// Layout: 21 | AB 13 F1 E9 (msg_id LE) | 91 (Flags) |
//         "DL2JA-1,DL2JA-2>*" | 21 | "4825.35N\01147.19E-Marzling#Werner/R=9;"
//         | 00 | 2B 88 | 13 2F (FCS) | 23 AB 70 7E
static const char *VEC1_HEX =
    "21AB13F1E991444C324A412D312C444C324A412D323E2A21343832352E33354E5C"
    "30313134372E3139452D4D61727A6C696E67235765726E65722F523D393B002B88"
    "132F23AB707E";

static void test_vektor1_position_dl2ja(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    uint16_t len = hex2bin(VEC1_HEX, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT16(72, len);

    struct aprsMessage m;
    initAPRS(m, 0x00);
    uint16_t t = decodeAPRS(buf, len, m);

    TEST_ASSERT_EQUAL_UINT16(0x21, t);                 // MSG_TYPE_POSITION
    TEST_ASSERT_EQUAL_UINT32(0xE9F113ABu, m.msg_id);   // Byte 1..4 little-endian
    TEST_ASSERT_EQUAL_STRING("DL2JA-1", m.msg_source_call);
    TEST_ASSERT_EQUAL_STRING("DL2JA-2", m.msg_source_last);
    TEST_ASSERT_EQUAL_STRING("*", m.msg_destination_call);
    TEST_ASSERT_TRUE_MESSAGE(mcIndexOfStr(m.msg_payload, "Marzling#Werner") >= 0,
                             "Payload muss den Ortstext enthalten");
}

// VEKTOR 2: Zeitbake (':', MSG_TYPE_TEXT) von OE1XAR-33, relayed ueber
// DK5EN-98 (Produktions-Node) — RSSI -49 dBm.
// Layout: 3A | A4 23 88 6A (msg_id LE) | A2 (Flags) |
//         "OE1XAR-33,DK5EN-98>*" | 3A | "{CET}2026-08-21 10:58:58"
//         | 00 00 88 | 0D B5 (FCS) | 00 AB 23 7E
static const char *VEC2_HEX =
    "3AA423886AA24F45315841522D33332C444B35454E2D39383E2A3A7B4345547D32"
    "3032362D30382D32312031303A35383A35380000880DB500AB237E";

static void test_vektor2_text_oe1xar(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    uint16_t len = hex2bin(VEC2_HEX, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT16(60, len);

    struct aprsMessage m;
    initAPRS(m, 0x00);
    uint16_t t = decodeAPRS(buf, len, m);

    TEST_ASSERT_EQUAL_UINT16(0x3A, t);                 // MSG_TYPE_TEXT
    TEST_ASSERT_EQUAL_UINT32(0x6A8823A4u, m.msg_id);
    TEST_ASSERT_EQUAL_STRING("OE1XAR-33", m.msg_source_call);
    TEST_ASSERT_EQUAL_STRING("DK5EN-98", m.msg_source_last);
    TEST_ASSERT_EQUAL_STRING("*", m.msg_destination_call);
    TEST_ASSERT_TRUE_MESSAGE(mcIndexOfStr(m.msg_payload, "{CET}2026-08-21 10:58:58") >= 0,
                             "Payload muss den Zeitstempel enthalten");
}

// CHR-03: Latin-1 durch BEIDE Chokepoints, nicht nur durch den Filter.
// encodePayloadAPRS() ist die TX-Engstelle, decodeAPRS() die RX-Engstelle;
// dieser Test faehrt eine Nachricht mit Latin-1-Umlauten einmal ganz herum.
// Das Orakel ist nicht der Filter selbst, sondern die FCS-Pruefung im
// Decoder (aprs_functions.cpp:427): haetten die Chokepoints Bytes entfernt
// oder veraendert, passte die vom Encoder ueber die Wire-Bytes gerechnete
// Pruefsumme nicht mehr und decodeAPRS() wuerde den Frame verwerfen.
// Rufzeichen bewusst DK5EN-90 (eigenes Bench-Call), nicht fremd.
static void test_latin1_umlaute_ueberleben_encode_und_decode(void)
{
    // "Gruesse" mit ue (0xFC) und scharfem S (0xDF) als Legacy-Einzelbytes,
    // wie PinPoint sie sendet -- plus ein UTF-8-ae (C3 A4) und das
    // CP1252-Euro-Zeichen (0x80) im selben Text, damit die Mischung und der
    // 0x80-0x9F-Block mitgeprueft sind.
    String payload = "Gr";
    payload += (char)0xFC;
    payload += (char)0xDF;
    payload += "e ";
    payload += (char)0xC3;
    payload += (char)0xA4;
    payload += " 5";
    payload += (char)0x80;

    struct aprsMessage tx;
    initAPRS(tx, ':');
    tx.msg_id = 0x12345678u;
    mcSet(tx.msg_source_path, sizeof(tx.msg_source_path), "DK5EN-90");
    mcSet(tx.msg_destination_path, sizeof(tx.msg_destination_path), "*");
    mcSet(tx.msg_payload, sizeof(tx.msg_payload), payload.c_str());

    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    uint16_t len = encodeAPRS(buf, tx);
    TEST_ASSERT_TRUE_MESSAGE(len > 0, "encodeAPRS() muss einen Frame liefern");

    // Die Latin-1-Bytes muessen unveraendert auf der Leitung stehen -- ein
    // Byte bleibt ein Byte, es wird nichts nach UTF-8 transkodiert.
    bool found_fc = false;
    bool found_df = false;
    bool found_80 = false;
    for(uint16_t i = 0; i < len; i++)
    {
        if(buf[i] == 0xFC) found_fc = true;
        if(buf[i] == 0xDF) found_df = true;
        if(buf[i] == 0x80) found_80 = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(found_fc, "Latin-1 'ue' (0xFC) fehlt auf der Leitung");
    TEST_ASSERT_TRUE_MESSAGE(found_df, "Latin-1 'sz' (0xDF) fehlt auf der Leitung");
    TEST_ASSERT_TRUE_MESSAGE(found_80, "CP1252-Euro (0x80) fehlt auf der Leitung");

    struct aprsMessage rx;
    initAPRS(rx, 0x00);
    uint16_t t = decodeAPRS(buf, len, rx);

    TEST_ASSERT_EQUAL_UINT16(0x3A, t);                 // MSG_TYPE_TEXT
    TEST_ASSERT_EQUAL_UINT32(0x12345678u, rx.msg_id);
    TEST_ASSERT_EQUAL_STRING("DK5EN-90", rx.msg_source_call);
    TEST_ASSERT_EQUAL_STRING(payload.c_str(), rx.msg_payload);
}

// QA-RX-07: the special targets checkRegexCall() accepts ("*", "H", "HG",
// "TEST", "TESTER") are destinations only. As the source call of a received
// frame they are rejected (a DM from "*" would make the receiver broadcast an
// :ack); a normal source call and "HG" as destination still decode.
static uint16_t encode_and_decode_dm(const char *src, const char *dst)
{
    struct aprsMessage tx;
    initAPRS(tx, ':');
    tx.msg_id = 0x00ABCDEFu;
    mcSet(tx.msg_source_path, sizeof(tx.msg_source_path), src);
    mcSet(tx.msg_destination_path, sizeof(tx.msg_destination_path), dst);
    mcSet(tx.msg_payload, sizeof(tx.msg_payload), "hallo{123");

    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    uint16_t len = encodeAPRS(buf, tx);
    TEST_ASSERT_TRUE_MESSAGE(len > 0, "encodeAPRS() muss einen Frame liefern");

    struct aprsMessage rx;
    initAPRS(rx, 0x00);
    return decodeAPRS(buf, len, rx);
}

static void test_sondermarke_als_absender_wird_abgelehnt(void)
{
    TEST_ASSERT_EQUAL_UINT16(0x3A, encode_and_decode_dm("DK5EN-90", "DK5EN-91"));
    TEST_ASSERT_EQUAL_UINT16(0x3A, encode_and_decode_dm("DK5EN-90", "HG"));

    TEST_ASSERT_EQUAL_UINT16(0, encode_and_decode_dm("*", "DK5EN-91"));
    TEST_ASSERT_EQUAL_UINT16(0, encode_and_decode_dm("H", "DK5EN-91"));
    TEST_ASSERT_EQUAL_UINT16(0, encode_and_decode_dm("HG", "DK5EN-91"));
    TEST_ASSERT_EQUAL_UINT16(0, encode_and_decode_dm("TEST", "DK5EN-91"));
    TEST_ASSERT_EQUAL_UINT16(0, encode_and_decode_dm("TESTER", "DK5EN-91"));
}

static void test_leerer_frame_wird_abgelehnt(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    struct aprsMessage m;
    initAPRS(m, 0x00);
    TEST_ASSERT_EQUAL_UINT16(0, decodeAPRS(buf, 0, m));
}

// ---------------------------------------------------------------------
// /R=, /U=, /I= decoding + /Y= reset regression (docs/aprs-parser-drift-
// 20260911.md SS2, docs/architecture/11-wire-format.md SS1.8). These call
// decodeAPRSPOS() directly on a position-payload String, the same way
// test/test_decodeaprspos/test_decodeaprspos.cpp does -- decodeAPRS() only
// splits the frame envelope, it never parses the extension tags itself.
// ---------------------------------------------------------------------

// /R=9;20; -- two Group-Call entries.
static void test_grc_zwei_gruppen(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/R=9;20;", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(2, pos.grccnt);
    TEST_ASSERT_EQUAL_INT(9, pos.grc[0]);
    TEST_ASSERT_EQUAL_INT(20, pos.grc[1]);
}

// /R=9; -- a single Group-Call entry.
static void test_grc_eine_gruppe(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/R=9;", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(1, pos.grccnt);
    TEST_ASSERT_EQUAL_INT(9, pos.grc[0]);
}

// /U= (bus voltage) und /I= (current), beide float.
static void test_bus_voltage_und_strom(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/U=12.34/I=0.5", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 12.34, pos.vbus);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 0.5, pos.vcurrent);
}

// Regression fuer Finding 3: die /Y=-Schleife setzte decode_text/ipt bislang
// NICHT zurueck und erbte damit den Rest des /V=-Puffers. Bei "/V=3/Y=1"
// haengt der ungefixte Code "1" hinter das stehengebliebene "3" und liest
// telemetry=31 statt 1.
static void test_telemetry_kein_puffer_leck_von_version(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/V=3/Y=1", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(3, pos.version);
    TEST_ASSERT_EQUAL_INT(1, pos.telemetry);
}

// /V= ohne begleitendes /Y= -- telemetry bleibt auf dem initAPRSPOS()-Default.
static void test_telemetry_ohne_y_bleibt_null(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/V=3", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(3, pos.version);
    TEST_ASSERT_EQUAL_INT(0, pos.telemetry);
}

// D3-01: /V= und /Y= sind die EINZIGEN beiden Tags, die "%i" statt "%d"
// benutzen -- "%i" leitet die Basis ab, also ist "010" oktal 8 und nicht
// dezimal 10. Nach der Umstellung auf aprsExtractTag() waehlt ein
// AprsTagType-Enum die Konversion; vertauscht man dort APRS_TAG_INT_AUTOBASE
// gegen APRS_TAG_INT, dekodieren genau diese beiden Felder still anders und
// KEIN anderer Test merkt es (alle vorhandenen /V=- und /Y=-Vektoren sind
// einstellig, wo "%i" und "%d" uebereinstimmen). Diese beiden Faelle pinnen
// die Basis-Ableitung fest.
static void test_v_und_y_lesen_oktal_wie_scanf_i(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/V=010/Y=010", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(8, pos.version);   // "%d" wuerde hier 10 liefern
    TEST_ASSERT_EQUAL_INT(8, pos.telemetry); // "%d" wuerde hier 10 liefern
}

// Gegenprobe: ein Tag mit "%d" darf die Basis NICHT ableiten. /A= (Altitude)
// ist einer der drei reinen "%d"-Tags; "010" muss dort dezimal 10 bleiben.
// Ohne diesen Fall wuerde ein pauschales Umstellen aller Int-Tags auf
// APRS_TAG_INT_AUTOBASE unbemerkt durchgehen.
static void test_d_tags_leiten_keine_basis_ab(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS("4825.35N/01147.19E-/A=010", pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(10, pos.alt); // "%i" wuerde hier oktal 8 liefern
}

// Voller Tag-Satz in Encoder-Reihenfolge (B A N P H T O F Q G C R V U I D Y,
// src/loop_functions.cpp:4300-4447) -- jedes Feld muss unabhaengig von den
// anderen korrekt decodiert werden.
static void test_alle_tags_in_encoder_reihenfolge(void)
{
    struct aprsPosition pos;
    uint16_t r = decodeAPRSPOS(
        "4825.35N/01147.19E-"
        "/B=099/A=001657/N5/P=1013.2/H=55.0/T=21.5/O=18.0/F=1000/Q=1015.0"
        "/G=120.5/C=450/R=9;20;/V=5/U=12.34/I=0.5/D=00000101/Y=1",
        pos);

    TEST_ASSERT_EQUAL_UINT16(0x01, r);
    TEST_ASSERT_EQUAL_INT(99, pos.bat);
    TEST_ASSERT_EQUAL_INT(1657, pos.alt);
    TEST_ASSERT_EQUAL_INT(5, pos.ncnt);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 1013.2, pos.press);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 55.0, pos.hum);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 21.5, pos.temp);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 18.0, pos.temp2);
    TEST_ASSERT_EQUAL_INT(1000, pos.qfe);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 1015.0, pos.qnh);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 120.5, pos.gasres);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 450.0, pos.co2);
    TEST_ASSERT_EQUAL_INT(2, pos.grccnt);
    TEST_ASSERT_EQUAL_INT(9, pos.grc[0]);
    TEST_ASSERT_EQUAL_INT(20, pos.grc[1]);
    TEST_ASSERT_EQUAL_INT(5, pos.version);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 12.34, pos.vbus);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 0.5, pos.vcurrent);
    TEST_ASSERT_EQUAL_STRING("00000101", pos.din);
    TEST_ASSERT_EQUAL_INT(1, pos.telemetry);
}

// R2-04. Der Nutzlast-Schleife in decodeAPRS() fehlte eine eigene Schranke:
// sie lief bis `rsize`, und der Test darueber laesst rsize bis
// MAX_APRS_FRAME_SIZE (340) durch -- waehrend der Zielpuffer cConcat1 nur
// UDP_TX_BUF_SIZE (255) Byte hat. Heute reicht kein Aufrufer mehr als 255
// herein (R1-06), die Schleife verliess sich also auf ihre Aufrufer statt auf
// sich selbst. Dieser Fall ruft decodeAPRS() direkt mit einem 340-Byte-Frame
// auf, also genau so, wie es der Test auf MAX_APRS_FRAME_SIZE erlaubt.
//
// OHNE die Schranke schreibt die Schleife rund 75 Byte hinter cConcat1 --
// mitten in cConcat2/cConcat3 auf demselben Stack. Unter -fsanitize=address
// ist das ein stack-buffer-overflow; ohne Sanitizer faellt hier die
// Laengenzusicherung.
static void test_ueberlange_nutzlast_sprengt_den_zwischenpuffer_nicht(void)
{
    uint8_t buf[512];
    memset(buf, 'A', sizeof(buf));

    buf[0] = 0x3A;                      // Textnachricht
    buf[1] = 0x44; buf[2] = 0x33; buf[3] = 0x22; buf[4] = 0x11;   // msg_id
    buf[5] = 0x03;                      // max_hop
    memcpy(buf + 6, "DK5EN-90>*:", 11); // Quellpfad, Ziel, payload_type
    // ab hier bis 339 nur 'A' -- kein 0x00, also laeuft die Schleife bis rsize
    const uint16_t rsize = 340;         // exakt MAX_APRS_FRAME_SIZE

    struct aprsMessage m;
    initAPRS(m, ':');
    decodeAPRS(buf, rsize, m);

    // Die Nutzlast darf nie laenger sein als ihr Feld -- und das Feld ist die
    // tatsaechliche Schranke des Zwischenpuffers.
    TEST_ASSERT_TRUE_MESSAGE(strlen(m.msg_payload) < sizeof(m.msg_payload),
                             "msg_payload ist nicht terminiert oder zu lang");
    TEST_ASSERT_TRUE_MESSAGE(strlen(m.msg_payload) <= (size_t)UDP_TX_BUF_SIZE - 1,
                             "die Nutzlast-Schleife hat ueber cConcat1 hinaus geschrieben");
}

// B-APRS-PATH-01: CheckGroup(const char *) sums its digits instead of calling atoi(). Reference = the former
// body (strnlen, digit check, atoi); compared on every digit string of 0..7 characters and on strings with a
// non-digit at each position.
static int checkGroupRef(const char *callsign)
{
    size_t len = callsign ? strnlen(callsign, 7) : 0;
    if (len < 1 || len > 6)
        return 0;
    for (size_t ic = 0; ic < len; ic++)
        if (callsign[ic] < 0x30 || callsign[ic] > 0x39)
            return 0;
    int ig = atoi(callsign);
    if (ig == 100001)
        return ig;
    if (ig < 1 || ig > 99999)
        return 0;
    return ig;
}

static void test_checkgroup_wie_atoi(void)
{
    char s[9];
    unsigned long n = 0;
    for (int len = 0; len <= 7; len++)
    {
        long total = 1;
        for (int i = 0; i < len; i++) total *= 10;
        for (long v = 0; v < total; v++)
        {
            long x = v;
            for (int i = len - 1; i >= 0; i--) { s[i] = (char)('0' + x % 10); x /= 10; }
            s[len] = 0;
            TEST_ASSERT_EQUAL_INT_MESSAGE(checkGroupRef(s), CheckGroup((const char *)s), s);
            n++;
            if (len >= 1 && v % 997 == 0)   // a non-digit at every position
                for (int p = 0; p < len; p++)
                {
                    const char keep = s[p];
                    s[p] = (p % 3 == 0) ? ' ' : (p % 3 == 1) ? '-' : 'A';
                    TEST_ASSERT_EQUAL_INT_MESSAGE(checkGroupRef(s), CheckGroup((const char *)s), s);
                    s[p] = keep;
                }
        }
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, CheckGroup((const char *)nullptr), "nullptr");
    TEST_ASSERT_GREATER_THAN_UINT32(11000000, (uint32_t)n);
}

// APRS-POS-RANGE-01 (found by the bounded model checker, specs/cbmc/aprs/pos_pass, 2026-11-26): sscanf("%lf") also
// reads an exponent, "inf" and "nan", so a lat/lon field such as "1e99" gave a value whose (int)(x / 100.0) is
// undefined behaviour. Such a position is rejected now, like an 11-digit overrun; an 11-digit field without exponent
// (at most 99999999999) still decodes as before.
static void test_lat_lon_ausserhalb_des_int_bereichs_wird_abgelehnt(void)
{
    static const char *const bad[] = {"4800.00N/1e99E>", "1e99N/01147.19E-", "4800.00N/-1e99E>", "nanN/01147.19E-",
                                      "4800.00N/infE>", "4800.00N/-infW>", "9e11N/01147.19E-", "4800.00N/2.2e11E>"};
    for (const char *p : bad)
    {
        struct aprsPosition pos;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0x00, decodeAPRSPOS(p, pos), p);
    }
    struct aprsPosition pos;
    TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("99999999999N/99999999999E>", pos));
    TEST_ASSERT_TRUE(pos.lat == 99999999999.0 && pos.lon == 99999999999.0);
    TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("4825.35N/01147.19E-", pos));
    TEST_ASSERT_TRUE(pos.lat_d > 48.4224 && pos.lat_d < 48.4226); // 48 + 25.35 / 60
    TEST_ASSERT_TRUE(pos.lon_d > 11.7864 && pos.lon_d < 11.7866); // 11 + 47.19 / 60
}

// LIVE-HAZ-01 W4 (D6): malformed tag values leave the destination at its default, valid ones decode as before.
static void test_live_haz_tagwerte_defekt_lassen_ziel_unveraendert(void)
{
    static const char *const bad[] = {"/T=/", "/T=x/", "/T=1e999/", "/T=-1e999/", "/T=nan/", "/T=inf/"};
    for (const char *t : bad)
    {
        char pl[80];
        snprintf(pl, sizeof(pl), "4825.35N/01147.19E-%s", t);
        struct aprsPosition pos;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0x01, decodeAPRSPOS(pl, pos), pl);
        TEST_ASSERT_TRUE_MESSAGE(pos.temp == 0.0f, pl);
    }
    static const char *const badi[] = {"/A=/", "/A=x/", "/A=-/"};
    for (const char *t : badi)
    {
        char pl[80];
        snprintf(pl, sizeof(pl), "4825.35N/01147.19E-%s", t);
        struct aprsPosition pos;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0x01, decodeAPRSPOS(pl, pos), pl);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, pos.alt, pl);
    }
    {
        struct aprsPosition pos;   // overlong value: the tag reader cuts it at 7 characters
        TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("4825.35N/01147.19E-/A=12345678901/", pos));
        TEST_ASSERT_EQUAL_INT(1234567, pos.alt);
    }
}

static void test_live_haz_gueltige_tagwerte_wie_vorher(void)
{
    struct aprsPosition pos;
    TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("4825.35N/01147.19E-/A=000123/T=21.5/", pos));
    TEST_ASSERT_EQUAL_INT(123, pos.alt);
    TEST_ASSERT_TRUE(pos.temp == 21.5f);
    TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("4825.35N/01147.19E-/A=-12/N7/", pos));
    TEST_ASSERT_EQUAL_INT(-12, pos.alt);
    TEST_ASSERT_EQUAL_INT(7, pos.ncnt);
}

static void test_live_haz_lat_lon_nicht_numerisch_wird_abgelehnt(void)
{
    // Non-finite, out of range and no-number fields are rejected.
    // LIVE-HAZ-01 W8: a field without a number rejects too (0x00), a numeric zero stays valid.
    static const char *const bad[] = {"infN/01147.19E-", "4825.35N/-infE-", "nanN/01147.19E-", "xN/01147.19E-",
                                      "4825.35N/yE-",    "N/01147.19E-",     "4825.35N/E-"};
    for (const char *p : bad)
    {
        struct aprsPosition pos;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0x00, decodeAPRSPOS(p, pos), p);
    }
    struct aprsPosition pos;
    TEST_ASSERT_EQUAL_UINT16(0x01, decodeAPRSPOS("0000.00N/00000.00E-", pos));
    TEST_ASSERT_TRUE(pos.lat == 0.0 && pos.lon == 0.0);
}

// ------------------------------------------- LOG-FORMAT-01: one rx.drop per rejected frame

// type, msg id, flags, "SRC>DST", type, payload, NUL, hw, mod, FCS, fw, last hw, sub version, '~'
static uint16_t build_frame(uint8_t *b, const char *src, const char *dst, uint8_t fw, int fcs_off)
{
    uint16_t n = 0;
    b[n++] = 0x3A; b[n++] = 1; b[n++] = 2; b[n++] = 3; b[n++] = 4; b[n++] = 0x93;
    for (const char *p = src; *p; p++) b[n++] = (uint8_t)*p;
    b[n++] = '>';
    for (const char *p = dst; *p; p++) b[n++] = (uint8_t)*p;
    b[n++] = 0x3A;
    for (const char *p = "hello"; *p; p++) b[n++] = (uint8_t)*p;
    b[n++] = 0x00; b[n++] = 9; b[n++] = 3;
    unsigned int sum = 0;
    for (uint16_t i = 0; i < n; i++) sum += b[i];
    sum += (unsigned)fcs_off;
    b[n++] = (uint8_t)(sum >> 8); b[n++] = (uint8_t)sum;
    b[n++] = fw; b[n++] = 9; b[n++] = 'p'; b[n++] = 0x7e;
    return n;
}

static int count_of(const std::string &hay, const char *needle)
{
    int n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1))
        n++;
    return n;
}

// Body of the real printAsciiBuffer(): does it write an rx.drop of its own?
static bool ascii_dump_writes_rx_drop(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t a = src.find("void printAsciiBuffer(uint8_t *buffer, int len)\n{");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "printAsciiBuffer() not found");
    const size_t e = src.find("\n}\n", a);
    TEST_ASSERT_TRUE(e != std::string::npos);
    return src.substr(a, e - a).find("\"rx.drop ") != std::string::npos;
}

struct Rejected
{
    const char *name;
    uint8_t buf[UDP_TX_BUF_SIZE];
    uint16_t len;
};

static int rejected_frames(Rejected *r)
{
    int n = 0;
    auto add = [&](const char *name) -> Rejected & {
        r[n].name = name;
        memset(r[n].buf, 0, sizeof(r[n].buf));
        return r[n++];
    };
    { Rejected &f = add("short, known type"); f.len = 10; memset(f.buf, 'A', 10); f.buf[0] = 0x3A; }
    { Rejected &f = add("short, unknown type"); f.len = 10; memset(f.buf, 'A', 10); f.buf[0] = 0x55; }
    { Rejected &f = add("unknown header"); f.len = 30; memset(f.buf, 'A', 30); f.buf[0] = 0x55; }
    { Rejected &f = add("no source end"); f.len = 30; memset(f.buf, 'A', 30); f.buf[0] = 0x3A; }
    { Rejected &f = add("bad last hop"); f.len = build_frame(f.buf, "DK5EN-1,abc", "*", 40, 0); }
    { Rejected &f = add("bad source call"); f.len = build_frame(f.buf, "abc", "*", 40, 0); }
    { Rejected &f = add("bad source and last hop"); f.len = build_frame(f.buf, "abc,def", "*", 40, 0); }
    { Rejected &f = add("routing mark as source"); f.len = build_frame(f.buf, "TEST", "*", 40, 0); }
    { Rejected &f = add("no destination end"); f.len = build_frame(f.buf, "DK5EN-1", "*", 40, 0);
      for (uint16_t i = 14; i < f.len; i++) f.buf[i] = 'A'; }
    { Rejected &f = add("bad destination call"); f.len = build_frame(f.buf, "DK5EN-1", "abc", 40, 0); }
    { Rejected &f = add("no payload end"); f.len = build_frame(f.buf, "DK5EN-1", "DK5EN-2", 40, 0); f.len = 25; }
    { Rejected &f = add("trailer cut"); f.len = build_frame(f.buf, "DK5EN-1", "DK5EN-2", 40, 0); f.len = (uint16_t)(f.len - 6); }
    { Rejected &f = add("wrong FCS"); f.len = build_frame(f.buf, "DK5EN-1", "DK5EN-2", 40, 1); }
    { Rejected &f = add("old firmware"); f.len = build_frame(f.buf, "DK5EN-1", "DK5EN-2", 34, 0); }
    return n;
}

static void test_log_format_one_rx_drop_per_rejected_frame(void)
{
    static Rejected frames[20];
    const int n = rejected_frames(frames);
    const bool dump_drops = ascii_dump_writes_rx_drop();
    bLORADEBUG = true;
    bDisplayCont = true;
    std::string bad;
    for (int i = 0; i < n; i++)
    {
        struct aprsMessage m;
        Serial.clear();
        s_dumps_unknown_type = 0;
        const uint16_t t = decodeAPRS(frames[i].buf, frames[i].len, m);
        const int drops = count_of(Serial.captured(), " rx.drop ") + (dump_drops ? s_dumps_unknown_type : 0);
        if (t != 0x00 || drops != 1 || !m.msg_drop_logged)
            bad += std::string(frames[i].name) + ": rc " + std::to_string(t) + ", rx.drop " + std::to_string(drops) + "; ";
    }
    // A second decode of the same frame (EXTUDP tap) writes nothing.
    for (int i = 0; i < n; i++)
    {
        struct aprsMessage m;
        Serial.clear();
        s_dumps_unknown_type = 0;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0x00, decodeAPRS(frames[i].buf, frames[i].len, m, false), frames[i].name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", Serial.captured().c_str(), frames[i].name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, s_dumps_unknown_type, frames[i].name);
    }
    bLORADEBUG = false;
    bDisplayCont = false;
    TEST_ASSERT_EQUAL_STRING("", bad.c_str());

    // With --debug lora off only fw_version writes: the flag says whether OnRxDone's bad_type is the one rx.drop.
    for (int i = 0; i < n; i++)
    {
        struct aprsMessage m;
        Serial.clear();
        decodeAPRS(frames[i].buf, frames[i].len, m);
        TEST_ASSERT_EQUAL_INT_MESSAGE(count_of(Serial.captured(), " rx.drop "), m.msg_drop_logged ? 1 : 0, frames[i].name);
    }

    // lora_functions.cpp is not built here: source pin of the bad_type rule.
    const std::string lora = repo_slurp("src/lora_functions.cpp");
    const size_t flag = lora.find("if(aprsmsg.msg_drop_logged)");
    TEST_ASSERT_TRUE(flag != std::string::npos);
    const size_t dbg = lora.find("\"rx.debug what=bad_type ", flag);
    const size_t drop = lora.find("\"rx.drop why=bad_type ", flag);
    TEST_ASSERT_TRUE(dbg != std::string::npos && drop != std::string::npos && dbg < drop);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_leerer_frame_wird_abgelehnt);
    RUN_TEST(test_sondermarke_als_absender_wird_abgelehnt);
    RUN_TEST(test_vektor1_position_dl2ja);
    RUN_TEST(test_vektor2_text_oe1xar);
    RUN_TEST(test_latin1_umlaute_ueberleben_encode_und_decode);
    RUN_TEST(test_grc_zwei_gruppen);
    RUN_TEST(test_grc_eine_gruppe);
    RUN_TEST(test_bus_voltage_und_strom);
    RUN_TEST(test_telemetry_kein_puffer_leck_von_version);
    RUN_TEST(test_telemetry_ohne_y_bleibt_null);
    RUN_TEST(test_v_und_y_lesen_oktal_wie_scanf_i);
    RUN_TEST(test_d_tags_leiten_keine_basis_ab);
    RUN_TEST(test_alle_tags_in_encoder_reihenfolge);
    RUN_TEST(test_ueberlange_nutzlast_sprengt_den_zwischenpuffer_nicht);
    RUN_TEST(test_checkgroup_wie_atoi);
    RUN_TEST(test_lat_lon_ausserhalb_des_int_bereichs_wird_abgelehnt);
    RUN_TEST(test_live_haz_tagwerte_defekt_lassen_ziel_unveraendert);
    RUN_TEST(test_live_haz_gueltige_tagwerte_wie_vorher);
    RUN_TEST(test_live_haz_lat_lon_nicht_numerisch_wird_abgelehnt);
    RUN_TEST(test_log_format_one_rx_drop_per_rejected_frame);
    return UNITY_END();
}
