// Native Testsuite fuer die `--setlog on`-Zeilen (SL-00), seit LOG-FORMAT-01
// im Format "~1 <uptime> <nummer> <level> <area>.<event> name=value ...".
//
//   pio test -e native -f test_setlog_lines
//
// ring.stat schreibt setlog_lines.cpp selbst, hier laeuft der echte Aufruf.
// Die anderen Zeilen stehen in Dateien, die nativ nicht bauen: ihr
// Formatstring wird aus dem Quelltext gelesen und durch den echten Formatierer
// (mesh_log_format.h) geschickt. Geprueft werden Feldfolge und Schreibweise
// (Stringvergleich) und dass auch der Extremfall in eine Zeile passt
// (MLOG_LINE_MAX).

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include <Arduino.h>
#include <mesh_log.h>
#include <setlog_lines.h>

#include "../support/repo_file.h"

void setUp(void) { Serial.clear(); }
void tearDown(void) {}

// Die eine geschriebene Zeile ohne "~1 <uptime> <nummer> " und ohne Zeilenende.
static std::string geschrieben(void)
{
    const std::string s = Serial.captured();
    Serial.clear();
    TEST_ASSERT_TRUE_MESSAGE(s.size() > 3 && s.compare(0, 3, "~1 ") == 0, "keine Zeile geschrieben");
    TEST_ASSERT_TRUE_MESSAGE(s.size() <= MLOG_LINE_MAX, "Zeile zu lang");
    TEST_ASSERT_EQUAL_MESSAGE(s.size() - 1, s.find('\n'), "nicht genau eine Zeile");
    size_t at = 0;
    for (int i = 0; i < 3; i++)
        at = s.find(' ', at) + 1;
    return s.substr(at, s.size() - at - 1);
}

// Der Formatstring eines mlog()-Aufrufs aus src/: die aneinander stehenden
// Literale ab dem, das mit `anfang` beginnt.
static std::string format_aus(const char *datei, const char *anfang)
{
    const std::string src = repo_slurp(datei);
    size_t at = src.find(std::string("\"") + anfang);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, anfang);
    std::string out;
    while (at < src.size() && src[at] == '"')
    {
        for (at++; at < src.size() && src[at] != '"'; at++)
        {
            if (src[at] == '\\')
                at++;
            out += src[at];
        }
        at = src.find_first_not_of(" \t\r\n", at + 1);
    }
    return out;
}

// Eine [LOG]-Empfangszeile mit festen Werten (realer Relay-Empfang).
static std::string rxZeile(const char *nutzlast, int rssi, int snr, char dup, char own)
{
    const std::string fmt = format_aus("src/loop_functions.cpp", "rx.pkt via=%s len=%i");
    mlog('I', fmt.c_str(), "log", 231, ':', 0x1A2B3C4Du, 0x03, 1, 0, 0x01,
         9, "OE3XIR-12", "OE3XOC-12,OE3XWJ-12,OE3MAG-12,DK5EN-90,DB0ABC-12,OE1XYZ-11,OE5ABC-10", "*",
         9, 0x0, 3, 0xAB12, 35, 'p', 0x09, rssi, snr, dup, own, nutzlast);
    return geschrieben();
}

#define RX_KOPF "I rx.pkt via=log len=231 type=: msg=1A2B3C4D hop=03 srv=1 track=0 mesh=01 src=OE3XIR-12 " \
    "path=OE3XOC-12,OE3XWJ-12,OE3MAG-12,DK5EN-90,DB0ABC-12,OE1XYZ-11,OE5ABC-10 dst=* " \
    "hw=9 mod=0/3 fcs=AB12 fw=35 fwsub=p lh=09 "

// ---------------------------------------------------------------------------
// SL-01 -- Pegel, Dedup-Verdikt und Eigenecho der Empfangszeile
// ---------------------------------------------------------------------------

static void test_rx_tail_typischer_fall(void)
{
    TEST_ASSERT_EQUAL_STRING(RX_KOPF "rssi=-108 snr=7 dupflag=n own=- text=\"QRV?\"",
                             rxZeile("QRV?", -108, 7, 'n', '-').c_str());
}

static void test_rx_tail_traegt_dup_verdikt(void)
{
    TEST_ASSERT_EQUAL_STRING(RX_KOPF "rssi=-95 snr=-3 dupflag=d own=e text=\"QRV?\"",
                             rxZeile("QRV?", -95, -3, 'd', 'e').c_str());

    // die Buchstaben kommen aus den beiden Bits der Empfangswerte
    const std::string src = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(src.find("rx->dup ? 'd' : 'n', rx->own ? 'e' : '-'") != std::string::npos);
}

static void test_rx_zeile_mit_langem_pfad(void)
{
    // int16-Minimum, int8-Minimum, 8 Rufzeichen und 100 Byte Nutzlast: ungekuerzt
    const std::string nutzlast(100, 'x');
    const std::string z = rxZeile(nutzlast.c_str(), -32768, -128, 'd', 'e');
    TEST_ASSERT_EQUAL_STRING((std::string(RX_KOPF "rssi=-32768 snr=-128 dupflag=d own=e text=\"") + nutzlast + "\"").c_str(),
                             z.c_str());

    // Ein zu langer Text wird gekuerzt, die Werte davor und das Anfuehrungszeichen bleiben.
    const std::string lang(600, 'y');
    const std::string k = rxZeile(lang.c_str(), -32768, -128, 'd', 'e');
    TEST_ASSERT_TRUE(k.find("own=e text=\"yyy") != std::string::npos);
    TEST_ASSERT_EQUAL_STRING("y...\"", k.substr(k.size() - 5).c_str());
}

// ---------------------------------------------------------------------------
// SL-02 -- Relay-Entscheidung
// ---------------------------------------------------------------------------

static void test_rly_eingereiht_und_abgelehnt(void)
{
    const std::string fmt = format_aus("src/lora_functions.cpp", "relay.queue msg=%08lX");
    mlog('I', fmt.c_str(), 0x1A2B3C4DUL, ':', 0x03u, "tx", 2, 7);
    TEST_ASSERT_EQUAL_STRING("I relay.queue msg=1A2B3C4D type=: hop=03 res=tx prio=2 slot=7", geschrieben().c_str());
    // Abgelehnt: kein Slot, keine Prio -- die Aufrufer geben 0 / -1 mit.
    mlog('I', fmt.c_str(), 1UL, '!', 0u, "hop", 0, -1);
    TEST_ASSERT_EQUAL_STRING("I relay.queue msg=00000001 type=! hop=00 res=hop prio=0 slot=-1", geschrieben().c_str());
}

// ---------------------------------------------------------------------------
// SL-03 -- TX
// ---------------------------------------------------------------------------

static void test_tx_typischer_fall(void)
{
    const std::string fmt = format_aus("src/lora_functions.cpp", "tx.start msg=%08lX");
    mlog('I', fmt.c_str(), 0xDEADBEEFUL, ':', 0x02u, 3, 'r', 1450UL, 2, 4, 87u);
    TEST_ASSERT_EQUAL_STRING("I tx.start msg=DEADBEEF type=: hop=02 prio=3 src=r wait=1450 q=2 cad=4 len=87",
                             geschrieben().c_str());
}

// OnTxDone(): meldet das Radio einen Fehler, gibt es eine tx.fail-Zeile statt
// tx.done -- ein Ereignis je Ausgang. lora_functions.cpp baut nativ nicht.
static void test_tx_ende_eine_zeile_je_ausgang(void)
{
    const std::string src = repo_slurp("src/lora_functions.cpp");
    const size_t a = src.find("void OnTxDone(void)\n{");
    const size_t b = src.find("void OnTxTimeout(void)\n{");
    TEST_ASSERT_TRUE(a != std::string::npos && b != std::string::npos && a < b);
    const std::string body = src.substr(a, b - a);
    const size_t fail = body.find("mlog('W', \"tx.fail why=radio rc=%d\"");
    const size_t done = body.find("mlog('D', \"tx.done\")");
    TEST_ASSERT_TRUE_MESSAGE(fail != std::string::npos, "OnTxDone() writes tx.done for a failed send too");
    TEST_ASSERT_TRUE(done != std::string::npos && fail < done);
    TEST_ASSERT_TRUE_MESSAGE(body.substr(fail, done - fail).find("else") != std::string::npos, "tx.done must be the else branch");

    // Die MeshCom-5-App-Sendung setzt den Zustand nicht selbst: ihr Ausgang geht vor OnTxDone() hinein.
    const std::string main_cpp = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(main_cpp.find("transmissionState = sent ? RADIOLIB_ERR_NONE : RADIOLIB_ERR_TX_TIMEOUT;") != std::string::npos,
                             "the end of an application send does not hand its outcome to OnTxDone()");
}

// ---------------------------------------------------------------------------
// SL-04 -- verlorener Frame
// ---------------------------------------------------------------------------

static void test_err_typisch_und_maximal(void)
{
    // nRF52: keine Laenge, kein Frequenzfehler -- beide 0
    const std::string nrf = format_aus("src/lora_functions.cpp", "rx.drop why=crc");
    mlog('W', nrf.c_str(), -121, -14);
    TEST_ASSERT_EQUAL_STRING("W rx.drop why=crc rssi=-121 snr=-14 len=0 ferr=0", geschrieben().c_str());

    const std::string esp = format_aus("src/esp32/esp32_main.cpp", "rx.drop why=crc");
    mlog('W', esp.c_str(), -32768, -128, 65535u, -2147483647L);
    TEST_ASSERT_EQUAL_STRING("W rx.drop why=crc rssi=-32768 snr=-128 len=65535 ferr=-2147483647",
                             geschrieben().c_str());
}

// ---------------------------------------------------------------------------
// SL-05 -- ring.stat kind=stat
// ---------------------------------------------------------------------------

static void fuelleStat(struct setlogStatFields *f)
{
    memset(f, 0, sizeof(*f));
    f->util_pct = 17;
    f->rx_ms = 51000;
    f->tx_ms = 2400;
    f->newid = 812;
    f->dup = 1943;
    f->err = 27;
    f->txn = 96;
    f->txfail = 1;
    f->ringmax = 7;
    f->ring_size = 20;
    f->drop[0] = 0;
    f->drop[1] = 0;
    f->drop[2] = 3;
    f->drop[3] = 0;
    f->drop[4] = 12;
    f->mh = 34;
    f->heap = 148320;
    f->trk_interval_s = 600;
    f->trk_consistent = 4;
    f->fw_major = 35;
    f->fw_sub = 'p';
    f->flash = 20260901u;
    f->up_s = 86400;
    f->t_ms = 86400000u;
    f->onrx_n = 1200;
    f->onrx_avg_ms = 3;
    f->onrx_p95_ms = 9;
    f->onrx_p99_ms = 21;
    f->onrx_max_ms = 47;
    f->onrx_warn = 0;
}

static void test_stat_typischer_fall(void)
{
    struct setlogStatFields f;
    fuelleStat(&f);
    logStatLine(f);

    TEST_ASSERT_EQUAL_STRING(
        "D ring.stat kind=stat util=17 rx_ms=51000 tx_ms=2400 newid=812 dup=1943 err=27 txn=96 txfail=1 "
        "ringmax=7 ringsize=20 d1=0 d2=0 d3=3 d4=0 d5=12 mh=34 heap=148320 trickle_s=600 consistent=4 "
        "fw=35 fwsub=p layout=20260901 up_s=86400"
        " onrx_n=1200 onrx_avg_ms=3 onrx_p95_ms=9 onrx_p99_ms=21 onrx_max_ms=47 onrx_warn=0",
        geschrieben().c_str());
}

// Alle Zaehler am uint32-Anschlag: kein Wert darf am Zeilenende wegfallen.
static void test_stat_maximalfall(void)
{
    struct setlogStatFields f;

    memset(&f, 0, sizeof(f));
    f.util_pct = 100;
    f.rx_ms = f.tx_ms = 4294967295u;
    f.newid = f.dup = f.err = f.txn = f.txfail = 4294967295u;
    f.ringmax = f.ring_size = 255;
    for(int i = 0; i < 5; i++)
        f.drop[i] = 65535u;
    f.mh = 65535u;
    f.heap = 4294967295u;
    f.trk_interval_s = 4294967295u;
    f.trk_consistent = 65535u;
    f.fw_major = 255;
    f.fw_sub = 'z';
    f.flash = 4294967295u;
    f.up_s = 4294967295u;
    f.t_ms = 4294967295u;
    f.onrx_n = f.onrx_avg_ms = f.onrx_p95_ms = f.onrx_p99_ms = 4294967295u;
    f.onrx_max_ms = f.onrx_warn = 4294967295u;

    logStatLine(f);
    const std::string z = geschrieben();
    printf("[setlog] ring.stat im Extremfall: %d Byte\n", (int)z.size());
    TEST_ASSERT_TRUE(z.find(" rx_ms=4294967295 tx_ms=4294967295 newid=4294967295 ") != std::string::npos);
    TEST_ASSERT_EQUAL_STRING(" onrx_warn=4294967295", z.substr(z.size() - 21).c_str());
}

// ---------------------------------------------------------------------------
// SL-06 -- Gateway-Einspeisung und -Upload
// ---------------------------------------------------------------------------

static void test_gwi_und_gwu(void)
{
    const std::string gwi = format_aus("src/udp_frame.cpp", "gw.pkt dir=down msg=%08X");
    mlog('I', gwi.c_str(), 0x0A0B0C0Du, ':', 0x04u, "OE1KBC-12");
    TEST_ASSERT_EQUAL_STRING("I gw.pkt dir=down msg=0A0B0C0D type=: hop=04 src=OE1KBC-12", geschrieben().c_str());

    const std::string gwu = format_aus("src/lora_functions.cpp", "gw.pkt dir=up msg=%08lX");
    mlog('I', gwu.c_str(), 0x0A0B0C0DUL, ':', 0x03u);
    TEST_ASSERT_EQUAL_STRING("I gw.pkt dir=up msg=0A0B0C0D type=: hop=03", geschrieben().c_str());
}

// ---------------------------------------------------------------------------
// WQ-01 (2026-09-05): queue panel on the rxlog web page -- Dedup-Fenster
// ---------------------------------------------------------------------------
//
// window_min = round(ring_size * interval_s / (newid * 60)), siehe
// setlog_lines.h. Die Feldmessung in src/dedup_functions.h setzt den
// sicheren Korridor bei 40-48 Minuten an; die Faelle unten pruefen die
// Formel selbst, nicht diesen Korridor.

static void test_dedup_fenster_newid_null_ist_na(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, setlogDedupWindowMin(0, 300, 100));
}

static void test_dedup_fenster_interval_null_ist_na(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, setlogDedupWindowMin(12, 0, 100));
}

static void test_dedup_fenster_rundet_auf(void)
{
    // 100*300/(12*60) = 30000/720 = 41.667 -> 42
    TEST_ASSERT_EQUAL_UINT32(42, setlogDedupWindowMin(12, 300, 100));
}

static void test_dedup_fenster_ein_neuling_pro_intervall(void)
{
    // 100*300/(1*60) = 30000/60 = 500
    TEST_ASSERT_EQUAL_UINT32(500, setlogDedupWindowMin(1, 300, 100));
}

static void test_dedup_fenster_kleiner_ring(void)
{
    // 10*300/(3*60) = 3000/180 = 16.667 -> 17
    TEST_ASSERT_EQUAL_UINT32(17, setlogDedupWindowMin(3, 300, 10));
}

static void test_dedup_fenster_rundet_ab(void)
{
    // 100*300/(15*60) = 30000/900 = 33.33 -> 33
    TEST_ASSERT_EQUAL_UINT32(33, setlogDedupWindowMin(15, 300, 100));
}

// ---------------------------------------------------------------------------
// SL-06 -- Herkunftskennung fuer ringSource[]
// ---------------------------------------------------------------------------

// setlogRingSourceCode() ist die Abbildung, die addTxRingEntry()
// (src/txring_functions.cpp) auf jeden Enqueue anwendet. Sie steht als
// Header-Inline in setlog_lines.h, damit txring_functions.cpp sie ohne
// Link-Abhaengigkeit nutzen kann -- und damit sie hier ohne den ganzen
// Ring-Fixture pruefbar ist. Die Verdraengungs-Kopie
// (ringSource[worst_slot] = ringSource[r]) steht neben der bestehenden
// ringEnqueueTime-Kopie und wird von test_txring (env:native_aprs) mit
// abgedeckt, sobald dort ein Fall dafuer entsteht -- siehe Wellenbericht.
static void test_ring_source_code_bildet_die_labels_ab(void)
{
    // Relay eines Empfangs
    TEST_ASSERT_EQUAL_INT('r', (int)setlogRingSourceCode("rx_relay"));
    TEST_ASSERT_EQUAL_INT('r', (int)setlogRingSourceCode("rx_ack_fwd"));
    TEST_ASSERT_EQUAL_INT('r', (int)setlogRingSourceCode("rx_dm_ack_gw"));
    TEST_ASSERT_EQUAL_INT('r', (int)setlogRingSourceCode("rx_dm_ack_new"));

    // vom Server eingespeist (WiFi-UDP und RAK-Ethernet nutzen dasselbe Label)
    TEST_ASSERT_EQUAL_INT('g', (int)setlogRingSourceCode("udp_rx"));

    // alles Eigene
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("user_msg"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("user_pos"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("user_wx"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("user_hey"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("auto_pos"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("beacon"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("phone_msg"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("phone_raw"));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("test_loratx"));
    // "retransmit" kopiert einen bestehenden Slot: die Kennung wird dort neu
    // aus dem Label abgeleitet und faellt auf 'o' zurueck -- siehe
    // Eskalation im Wellenbericht (Aufrufstelle liegt in Welle 1).
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("retransmit"));

    // kein Label -> kein Absturz
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode(NULL));
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode(""));
    // "rx" ohne Unterstrich ist kein Relay-Label
    TEST_ASSERT_EQUAL_INT('o', (int)setlogRingSourceCode("rx"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_rx_tail_typischer_fall);
    RUN_TEST(test_rx_tail_traegt_dup_verdikt);
    RUN_TEST(test_rx_zeile_mit_langem_pfad);
    RUN_TEST(test_rly_eingereiht_und_abgelehnt);
    RUN_TEST(test_tx_typischer_fall);
    RUN_TEST(test_tx_ende_eine_zeile_je_ausgang);
    RUN_TEST(test_err_typisch_und_maximal);
    RUN_TEST(test_stat_typischer_fall);
    RUN_TEST(test_stat_maximalfall);
    RUN_TEST(test_gwi_und_gwu);
    RUN_TEST(test_ring_source_code_bildet_die_labels_ab);
    RUN_TEST(test_dedup_fenster_newid_null_ist_na);
    RUN_TEST(test_dedup_fenster_interval_null_ist_na);
    RUN_TEST(test_dedup_fenster_rundet_auf);
    RUN_TEST(test_dedup_fenster_ein_neuling_pro_intervall);
    RUN_TEST(test_dedup_fenster_kleiner_ring);
    RUN_TEST(test_dedup_fenster_rundet_ab);
    return UNITY_END();
}
