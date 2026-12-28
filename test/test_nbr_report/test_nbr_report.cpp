// Kappung der HN-Nachbarschaftsmeldung (nbrBuildReport(), Abschnitt E in
// src/nbr_matrix.h) mit genug Zeilen fuer mehr als NBR_REPORT_MAX_ENTRIES
// direkte Nachbarn. Eigene Umgebung (native_nbr_report, NBR_MAX_ROWS=12), weil
// native_nbr_matrix mit 5 Zeilen die Kappung nicht erreicht und dessen
// Verdraengungstests genau 5 Zeilen voraussetzen. Ein fehlendes '+' an einer
// gekappten Liste liesse den Empfaenger die fehlenden Stationen als "nicht
// gehoert" lesen -- deshalb hier Ende-zu-Ende.
#include <unity.h>
#include <string.h>
#include <nbr_log_capture.h>   // before the matrix source
#include "../../src/nbr_matrix.cpp"
#include "../../src/nbr_report_policy.h"
#include "../support/repo_file.h"
#include "../support/src_pin.h"

static NbrMatrix m;

static char g_log[4096];
static void log_capture(const char *line)
{
    size_t used = strlen(g_log);
    if (used + strlen(line) + 2 < sizeof(g_log))
    {
        strcat(g_log, line);
        strcat(g_log, "\n");
    }
}

static void add_direct(const char *call, int snr)
{
    nbrNoteFrame(m, call, ':', NULL, false, -80, (int8_t)snr, 10);
}

void setUp(void) { nbrInit(m, "DK5EN-98", 0); }
void tearDown(void) {}

void test_more_than_max_entries_truncates_with_plus(void)
{
    const char *calls[10] = {"DA1AA-1", "DA1AB-1", "DA1AC-1", "DA1AD-1", "DA1AE-1",
                             "DA1AF-1", "DA1AG-1", "DA1AH-1", "DA1AI-1", "DA1AJ-1"};
    for (int i = 0; i < 10; i++)
        add_direct(calls[i], 9 - i);            // SNR 9 .. 0, alle ueber der Schwelle
    char out[160];
    int n = nbrBuildReport(m, 11, 17, out, sizeof(out));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("R17;N8+;DA1AA-1,9;DA1AB-1,8;DA1AC-1,7;DA1AD-1,6;DA1AE-1,5;"
                             "DA1AF-1,4;DA1AG-1,3;DA1AH-1,2;", out);
    TEST_ASSERT_TRUE(n < 128);                  // dokumentierte Obergrenze
}

void test_exactly_max_entries_has_no_plus(void)
{
    const char *calls[8] = {"DA1AA-1", "DA1AB-1", "DA1AC-1", "DA1AD-1",
                            "DA1AE-1", "DA1AF-1", "DA1AG-1", "DA1AH-1"};
    for (int i = 0; i < 8; i++)
        add_direct(calls[i], -i);
    add_direct("DA1AZ-1", -17);                 // unter der Schwelle: zaehlt nicht als "gekappt"
    char out[160];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 9, out, sizeof(out)) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "R9;N8;"));
    TEST_ASSERT_NULL(strchr(out, '+'));
    TEST_ASSERT_NULL(strstr(out, "DA1AZ-1"));
}

void test_truncated_report_round_trip_clears_complete_flag(void)
{
    const char *calls[9] = {"DA1AA-1", "DA1AB-1", "DA1AC-1", "DA1AD-1", "DA1AE-1",
                            "DA1AF-1", "DA1AG-1", "DA1AH-1", "DA1AI-1"};
    for (int i = 0; i < 9; i++)
        add_direct(calls[i], 5);
    char out[160];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 9, out, sizeof(out)) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "N8+;"));

    // Empfaenger kennt den Absender DK5EN-98 als direkten Nachbarn.
    NbrMatrix r;
    nbrInit(r, "DK5EN-1", 0);
    nbrNoteFrame(r, "DK5EN-98", '@', NULL, false, -60, 6, 11);
    int applied = nbrNoteReport(r, "DK5EN-98", out, 11);
    TEST_ASSERT_TRUE(applied >= 0);
    int sx = nbrFind(r, "DK5EN-98");
    TEST_ASSERT_TRUE(sx > 0);
    TEST_ASSERT_FALSE(nbrRowHasFlag(r, sx, NBR_FLAG_RPT));   // gekappt: kein Veto
    // TRUNC-VETO: der schwaechste gelistete SNR (alle 5) ist gemerkt, +128 verschoben
    TEST_ASSERT_EQUAL_UINT8(5 + 128, r.rpt_snr[sx]);
}

void test_truncated_report_records_weakest_snr_not_first(void)
{
    NbrMatrix r;
    nbrInit(r, "DK5EN-1", 0);
    nbrNoteFrame(r, "DK5EN-98", '@', NULL, false, -60, 6, 11);
    int sx = nbrFind(r, "DK5EN-98");
    TEST_ASSERT_TRUE(sx > 0);
    TEST_ASSERT_TRUE(nbrNoteReport(r, "DK5EN-98", "R1;N2+;DA1AA-1,7;DA1AB-1,-9;", 11) >= 0);
    TEST_ASSERT_EQUAL_UINT8(-9 + 128, r.rpt_snr[sx]);
    // ein vollstaendiger Bericht loescht den Zustand
    TEST_ASSERT_TRUE(nbrNoteReport(r, "DK5EN-98", "R2;N1;DA1AA-1,7;", 12) >= 0);
    TEST_ASSERT_EQUAL_UINT8(0, r.rpt_snr[sx]);
}

void test_malformed_report_changes_no_truncated_state(void)
{
    NbrMatrix r;
    nbrInit(r, "DK5EN-1", 0);
    nbrNoteFrame(r, "DK5EN-98", '@', NULL, false, -60, 6, 11);
    int sx = nbrFind(r, "DK5EN-98");
    TEST_ASSERT_TRUE(nbrNoteReport(r, "DK5EN-98", "R1;N1+;DA1AA-1,-4;", 11) >= 0);
    TEST_ASSERT_EQUAL_UINT8(-4 + 128, r.rpt_snr[sx]);
    TEST_ASSERT_EQUAL_INT(-1, nbrNoteReport(r, "DK5EN-98", "R1;N2+;DA1AA-1,x;DA1AB-1,-30;", 12));
    TEST_ASSERT_EQUAL_UINT8(-4 + 128, r.rpt_snr[sx]);
    TEST_ASSERT_EQUAL_UINT16(11, r.row[sx].rpt_min);
}

// Kantenpool voll (Welle 2, Konzept 4.1): es weicht die aelteste Kante, die
// weder Zeile 0 noch Spalte 0 beruehrt -- auch wenn eine Kante an mir selbst
// noch aelter ist. Eigene Umgebung, weil native_nbr_matrix (5 Zeilen, 20
// Kanten) jede moegliche Kante halten kann und nie voll wird.
void test_full_edge_pool_evicts_oldest_edge_not_touching_row_zero(void)
{
    static NbrMatrix p;
    nbrInit(p, "DK5EN-98", 0);
    char call[NBR_CALL_LEN];
    int idx[NBR_MAX_ROWS];
    for (int i = 1; i < NBR_MAX_ROWS; i++)
    {
        snprintf(call, sizeof(call), "DA1A%c-1", 'A' + i);
        nbrNoteFrame(p, call, ':', NULL, false, -80, 5, 1);   // Kante (i, 0) mit Minute 1
        idx[i] = nbrFind(p, call);
        TEST_ASSERT_TRUE(idx[i] > 0);
    }
    // Den Rest des Pools mit Kanten zwischen Fremden fuellen, Minute 10, 11, ...
    int used = nbrEdgesUsed(p);
    uint16_t t = 10;
    int first_x = -1, first_y = -1;
    for (int x = 1; x < NBR_MAX_ROWS && used < NBR_MAX_EDGES; x++)
        for (int y = 1; y < NBR_MAX_ROWS && used < NBR_MAX_EDGES; y++)
        {
            if (x == y)
                continue;
            int e = nbrIEdgeAlloc(p, idx[x], idx[y], t, NULL);
            p.edge[e].cnt = 1;
            if (first_x < 0)
            {
                first_x = idx[x];
                first_y = idx[y];
            }
            t++;
            used++;
        }
    TEST_ASSERT_EQUAL_INT(NBR_MAX_EDGES, nbrEdgesUsed(p));

    // Eine noch fehlende Paarkante (x, y) zwischen zwei Fremden erzwingt die
    // Verdraengung (die ME-Kante (y, 0) des Rahmens gibt es schon).
    int nx = -1, ny = -1;
    for (int x = 1; x < NBR_MAX_ROWS && nx < 0; x++)
        for (int y = 1; y < NBR_MAX_ROWS && nx < 0; y++)
            if (x != y && nbrIEdgeFind(p, idx[x], idx[y]) < 0)
            {
                nx = x;
                ny = y;
            }
    TEST_ASSERT_TRUE(nx > 0);
    char path[32], cx[NBR_CALL_LEN], cy[NBR_CALL_LEN], cfx[NBR_CALL_LEN], cfy[NBR_CALL_LEN];
    nbrCallDecode(p.call[idx[nx]], cx);
    nbrCallDecode(p.call[idx[ny]], cy);
    nbrCallDecode(p.call[first_x], cfx);
    nbrCallDecode(p.call[first_y], cfy);
    snprintf(path, sizeof(path), "%s,%s", cx, cy);

    g_log[0] = '\0';
    g_nbr_capture = log_capture;
    nbrLogOn = true;
    nbrNoteFrame(p, path, '!', NULL, false, -80, 5, 200);
    nbrLogOn = false;
    g_nbr_capture = NULL;

    // Die aelteste Kante ueberhaupt ist eine Kante an mir (Minute 1); weichen
    // muss aber die aelteste Fremdkante (Minute 10).
    char expect[64];
    snprintf(expect, sizeof(expect), "[NBR]|EVICT-E|200|%s|%s\n", cfx, cfy);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(g_log, expect), g_log);
    TEST_ASSERT_TRUE(nbrIEdgeFind(p, first_x, first_y) < 0);
    TEST_ASSERT_TRUE(nbrIEdgeFind(p, idx[nx], idx[ny]) >= 0);
    for (int i = 1; i < NBR_MAX_ROWS; i++)
        TEST_ASSERT_TRUE(nbrIEdgeFind(p, idx[i], 0) >= 0);   // alle Kanten an mir leben noch
    TEST_ASSERT_FALSE(nbrMaskTest(p.heardBy[first_x], first_y));
    TEST_ASSERT_FALSE(nbrMaskTest(p.hears[first_y], first_x));
    TEST_ASSERT_EQUAL_INT(NBR_MAX_EDGES, nbrEdgesUsed(p));
}

// HN-RELAY-01 (2026-12-17): jeder Knoten sendet HN, Relay und Gateway eingeschlossen;
// NBR_REPORT_FROM_RELAYS 0 stellt die BL-01-Regel wieder her.
static void test_hn_sendet_von_jedem_knoten(void)
{
    TEST_ASSERT_TRUE(nbrReportShouldSend(false, false));
#if NBR_REPORT_FROM_RELAYS
    TEST_ASSERT_TRUE(nbrReportShouldSend(true, false));
    TEST_ASSERT_TRUE(nbrReportShouldSend(false, true));
    TEST_ASSERT_TRUE(nbrReportShouldSend(true, true));
#else
    TEST_ASSERT_FALSE(nbrReportShouldSend(true, false));
    TEST_ASSERT_FALSE(nbrReportShouldSend(false, true));
    TEST_ASSERT_FALSE(nbrReportShouldSend(true, true));
#endif
}

// Shared HN contract (firmware, reflector, MeshMap): vectors V1 to V5, read by a
// matrix whose own call is the uploader OE1ABC-98 and which hears the sender.
struct VecEntry { const char *call; int snr; };

static void check_vector(const char *payload, const VecEntry *want, int k, bool cut, int weakest)
{
    nbrInit(m, "OE1ABC-98", 0);
    add_direct("OE1ABC-14", 6);                         // the sender's row
    for (int i = 0; i < k; i++)
        if (strcmp(want[i].call, "OE1ABC-98") != 0)     // that one is row 0
            add_direct(want[i].call, 3);
    const int s = nbrFind(m, "OE1ABC-14");
    TEST_ASSERT_TRUE(s > 0);
    if (cut)                                            // a '+' must clear a set flag
    {
        TEST_ASSERT_EQUAL_INT(0, nbrNoteReport(m, "OE1ABC-14", "R0;N0;", 10));
        TEST_ASSERT_TRUE(nbrRowHasFlag(m, s, NBR_FLAG_RPT));
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(k, nbrNoteReport(m, "OE1ABC-14", payload, 11), payload);
    for (int i = 0; i < k; i++)
    {
        const int t = nbrFind(m, want[i].call);
        TEST_ASSERT_TRUE_MESSAGE(t >= 0, want[i].call);
        const int e = nbrIEdgeFind(m, t, s);            // "the sender hears t"
        TEST_ASSERT_TRUE_MESSAGE(e >= 0, want[i].call);
        TEST_ASSERT_EQUAL_INT_MESSAGE(want[i].snr, m.edge[e].snr, want[i].call);
    }
    TEST_ASSERT_EQUAL(!cut, nbrRowHasFlag(m, s, NBR_FLAG_RPT));
    TEST_ASSERT_EQUAL_UINT8(cut ? weakest + 128 : 0, m.rpt_snr[s]);
}

void test_contract_v1_normal_with_zero_snr(void)
{
    const VecEntry w[] = {{"OE1ABC-91", 11}, {"OE1ABC-1", 0}, {"OE1ABC-98", -4}};
    check_vector("R5;N3;OE1ABC-91,11;OE1ABC-1,0;OE1ABC-98,-4;", w, 3, false, 0);
}

void test_contract_v2_cut_list_with_eight_entries(void)
{
    const VecEntry w[] = {{"OE1ABC-21", 12}, {"OE1ABC-22", 11}, {"OE1ABC-23", 9},  {"OE1ABC-24", 5},
                          {"OE1ABC-25", 0},  {"OE1ABC-26", -3}, {"OE1ABC-27", -9}, {"OE1ABC-28", -16}};
    check_vector("R12;N8+;OE1ABC-21,12;OE1ABC-22,11;OE1ABC-23,9;OE1ABC-24,5;OE1ABC-25,0;OE1ABC-26,-3;"
                 "OE1ABC-27,-9;OE1ABC-28,-16;", w, 8, true, -16);
}

void test_contract_v3_empty_list(void)
{
    check_vector("R0;N0;", NULL, 0, false, 0);
}

void test_contract_v4_heard_smaller_than_entries(void)
{
    const VecEntry w[] = {{"OE1ABC-21", 12}, {"OE1ABC-22", 11}, {"OE1ABC-23", 9}, {"OE1ABC-24", 5}};
    check_vector("R2;N4;OE1ABC-21,12;OE1ABC-22,11;OE1ABC-23,9;OE1ABC-24,5;", w, 4, false, 0);
}

void test_contract_v5_cut_list_below_eight_entries(void)
{
    const VecEntry w[] = {{"OE1ABC-21", 7}, {"OE1ABC-22", -5}};
    check_vector("R9;N2+;OE1ABC-21,7;OE1ABC-22,-5;", w, 2, true, -5);
}

void test_contract_invalid_payloads_are_refused(void)
{
    static const char *const bad[] = {
        "R5;N2;OE1ABC-91,11;",                      // fewer entries than N
        "R5;N1;OE1ABC-91,11;OE1ABC-1,6;",           // more entries than N
        "R5;N1;OE1ABC-91,11;5,90,7;",               // HEY signal group appended
        "R9;N9;OE1ABC-21,1;OE1ABC-22,1;OE1ABC-23,1;OE1ABC-24,1;OE1ABC-25,1;OE1ABC-26,1;OE1ABC-27,1;"
        "OE1ABC-28,1;OE1ABC-29,1;",                 // more than 8 entries
        "R5;N1;OE1ABC-91,x;",                       // SNR not an integer
        "R5;N1;,11;",                               // empty call
        "R5;N1;OE1ABC-91,-98,11;",                  // RSSI with a sign
        "R5;N1;OE1ABC-91,256,11;",                  // RSSI out of range
        "R5;N1;OE1ABC-91,0098,11;",                 // RSSI with more than 3 digits
        "R5;N1;OE1ABC-91,,11;",                     // empty RSSI
        "R5;N1;OE1ABC-91,98,;",                     // empty SNR
        "R5;N1;OE1ABC-91,3,98,11;",                 // one field too many
        "R5;N1;OE1ABC-91,98,11;5,90,7;",            // HEY signal group appended to the new form
    };
    nbrInit(m, "OE1ABC-98", 0);
    add_direct("OE1ABC-14", 6);
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(-1, nbrNoteReport(m, "OE1ABC-14", bad[i], 11), bad[i]);
}

// --- RSSI in the entries: "CALL,rssi,snr" ----------------------------------------------

static void add_direct_rssi(const char *call, int rssi, int snr)
{
    add_direct(call, snr);
    NbrDirectInfo info;
    memset(&info, 0, sizeof(info));
    info.plt = ':';
    info.rssi = (int16_t)rssi;
    info.own_frame = true;
    nbrNoteDirect(m, call, info, 10);
}

void test_report_entries_carry_rssi_like_a_hey_group(void)
{
    add_direct_rssi("DA1AA-1", -98, 11);
    add_direct_rssi("DA1AB-1", -116, -15);
    add_direct("DA1AC-1", 3);                   // no direct slot: no RSSI, nothing invented
    add_direct_rssi("DA1AD-1", 0, 2);           // 0 dBm is no measurement
    char out[NBR_REPORT_BUF];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 4, out, sizeof(out)) > 0);
    TEST_ASSERT_EQUAL_STRING("R4;N4;DA1AA-1,98,11;DA1AC-1,3;DA1AD-1,2;DA1AB-1,116,-15;", out);
}

// The server refuses the whole report for one value outside RSSI -10..-160 dBm or SNR -30..20 dB.
void test_report_stays_inside_the_server_limits(void)
{
    add_direct_rssi("DA1AA-1", -9, 20);
    add_direct_rssi("DA1AB-1", -10, 19);
    add_direct_rssi("DA1AC-1", -159, 18);
    add_direct_rssi("DA1AD-1", -60, 31);
    char out[NBR_REPORT_BUF];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 4, out, sizeof(out)) > 0);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, ";DA1AA-1,20;"), out);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, ";DA1AB-1,10,19;"), out);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, ";DA1AC-1,159,18;"), out);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, ";DA1AD-1,60,20;"), out);
}

void test_report_rssi_is_the_last_frame(void)
{
    add_direct_rssi("DA1AA-1", -98, 5);
    add_direct_rssi("DA1AA-1", -103, 5);
    char out[NBR_REPORT_BUF];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 1, out, sizeof(out)) > 0);
    TEST_ASSERT_EQUAL_STRING("R1;N1;DA1AA-1,103,5;", out);
}

void test_longest_report_fits_the_send_buffer(void)
{
    char call[NBR_CALL_LEN];
    for (int i = 0; i < 9; i++)
    {
        snprintf(call, sizeof(call), "DA1AA%c-%d", 'A' + i, 10 + i);   // 9 characters
        add_direct_rssi(call, -140, -16);
    }
    char out[NBR_REPORT_BUF];
    const int n = nbrBuildReport(m, 11, NBR_NCNT_AIR_MAX, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT(8 + 8 * 18, n);       // "R99;N8+;" + 8 x "CCCCCC-SS,140,-16;"
    TEST_ASSERT_NOT_NULL(strstr(out, "R99;N8+;DA1AAA-10,140,-16;"));
}

void test_report_with_rssi_round_trip(void)
{
    add_direct_rssi("DA1AA-1", -98, 11);
    add_direct_rssi("DA1AB-1", -116, -15);
    add_direct("DA1AC-1", 3);
    char out[NBR_REPORT_BUF];
    TEST_ASSERT_TRUE(nbrBuildReport(m, 11, 3, out, sizeof(out)) > 0);
    const VecEntry w[] = {{"DA1AA-1", 11}, {"DA1AC-1", 3}, {"DA1AB-1", -15}};
    check_vector(out, w, 3, false, 0);
}

void test_contract_v6_rssi_and_v7_mixed_and_cut(void)
{
    const VecEntry w[] = {{"OE1ABC-91", 11}, {"OE1ABC-98", -4}};
    check_vector("R5;N2;OE1ABC-91,98,11;OE1ABC-98,112,-4;", w, 2, false, 0);
    check_vector("R5;N2;OE1ABC-91,98,11;OE1ABC-98,-4;", w, 2, false, 0);
    check_vector("R5;N2+;OE1ABC-91,11;OE1ABC-98,112,-4;", w, 2, true, -4);
}

// sendNbrReport() is in no native env: a smaller buffer there would silently send no report at all.
void test_sender_uses_the_report_buffer_size(void)
{
    const std::string code = src_strip_comments(repo_slurp("src/loop_functions.cpp"));
    TEST_ASSERT_EQUAL_INT(1, src_count(code, "char nbr_payload[NBR_REPORT_BUF];"));
    TEST_ASSERT_TRUE(src_has(code, "nbr_payload, sizeof(nbr_payload))"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_more_than_max_entries_truncates_with_plus);
    RUN_TEST(test_exactly_max_entries_has_no_plus);
    RUN_TEST(test_truncated_report_round_trip_clears_complete_flag);
    RUN_TEST(test_truncated_report_records_weakest_snr_not_first);
    RUN_TEST(test_malformed_report_changes_no_truncated_state);
    RUN_TEST(test_full_edge_pool_evicts_oldest_edge_not_touching_row_zero);
    RUN_TEST(test_hn_sendet_von_jedem_knoten);
    RUN_TEST(test_contract_v1_normal_with_zero_snr);
    RUN_TEST(test_contract_v2_cut_list_with_eight_entries);
    RUN_TEST(test_contract_v3_empty_list);
    RUN_TEST(test_contract_v4_heard_smaller_than_entries);
    RUN_TEST(test_contract_v5_cut_list_below_eight_entries);
    RUN_TEST(test_contract_invalid_payloads_are_refused);
    RUN_TEST(test_report_entries_carry_rssi_like_a_hey_group);
    RUN_TEST(test_report_stays_inside_the_server_limits);
    RUN_TEST(test_report_rssi_is_the_last_frame);
    RUN_TEST(test_longest_report_fits_the_send_buffer);
    RUN_TEST(test_report_with_rssi_round_trip);
    RUN_TEST(test_sender_uses_the_report_buffer_size);
    RUN_TEST(test_contract_v6_rssi_and_v7_mixed_and_cut);
    return UNITY_END();
}
