// Nativer Test fuer den Mitschnitt-Ring (src/capture_functions.cpp).
//
// Warum eigener Test: der Ring ist handgeschriebene Modulo-Arithmetik mit
// Umlauf, variabler Satzlaenge und einer Voll-Erkennung, die ein Byte frei
// laesst. Genau dort sitzt ein Off-by-one gern und faellt auf der Hardware
// erst nach Stunden auf -- als ein Frame, den niemand vermisst, weil der Ring
// ja "irgendwie laeuft".
//
// Nicht abgedeckt: das Wettrennen der beiden Produzenten (OnRxDone im
// Timer-Task, doTX im Loop-Task auf nRF52). Das braucht Praeemption, die es
// nativ nicht gibt. Der try-lock, der es abfaengt, ist in
// capture_functions.cpp begruendet; hier wird nur geprueft, dass ein
// vollstaendig geschriebener Satz unversehrt wieder herauskommt.
//
//   pio test -e native_capture

#include <unity.h>

#include <stdio.h>
#include <string.h>
#include <string>

#include <Arduino.h>
#include <configuration.h>
#include <printfdeb_functions.h>   // Shim aus test/support: g_testDroppedBytes
#include <capture_functions.h>

// capture_functions.cpp gated die Verlustmeldung auf den aktiven Mitschnitt.
bool bLORADEBUG = true;

void setUp(void) { g_testDroppedBytes = 0; }
void tearDown(void) {}

// Die Zeile, die captureDrain() schreibt, ohne "~1 <uptime> <nummer> "; "" ohne Zeile.
static std::string drained(void)
{
    Serial.clear();
    captureDrain();
    std::string s = Serial.captured();
    if (s.empty())
        return s;
    size_t at = 0;
    for (int i = 0; i < 3; i++)
        at = s.find(' ', at) + 1;
    TEST_ASSERT_EQUAL_INT_MESSAGE('\n', s.back(), "Zeile ohne Ende");
    return s.substr(at, s.size() - at - 1);
}

// Ring leerraeumen, damit jeder Test vom selben Zustand startet. Der Ring ist
// modulintern statisch -- Reihenfolge der Tests darf keine Rolle spielen.
static void drainAll(void)
{
    int guard = 0;
    while (!drained().empty())
    {
        TEST_ASSERT_LESS_THAN_MESSAGE(4096, ++guard, "captureDrain laeuft nicht leer");
    }
}

static void fillPattern(uint8_t *buf, uint16_t len, uint8_t seed)
{
    for (uint16_t i = 0; i < len; i++)
        buf[i] = (uint8_t)(seed + i);
}

// ---------------------------------------------------------------------------

static void test_leerer_ring_liefert_nichts(void)
{
    drainAll();
    TEST_ASSERT_EQUAL_STRING("", drained().c_str());
}

static void test_rx_satz_kommt_unversehrt_zurueck(void)
{
    drainAll();

    uint8_t frame[16];
    fillPattern(frame, sizeof(frame), 0x40);
    captureFrame('R', frame, sizeof(frame), -109, -7);

    // Negative RSSI/SNR muessen das Byte-Zerlegen im Ring ueberleben.
    TEST_ASSERT_EQUAL_STRING(
        "I instr.frame dir=rx len=16 rssi=-109 snr=-7 "
        "hex=404142434445464748494A4B4C4D4E4F", drained().c_str());

    TEST_ASSERT_EQUAL_STRING("", drained().c_str());
}

static void test_tx_satz_traegt_kein_rssi(void)
{
    drainAll();

    uint8_t frame[4] = { 0x3A, 0x01, 0x02, 0x03 };
    captureFrame('T', frame, sizeof(frame), 0, 0);

    TEST_ASSERT_EQUAL_STRING("I instr.frame dir=tx len=4 hex=3A010203", drained().c_str());
}

static void test_reihenfolge_bleibt_erhalten(void)
{
    drainAll();

    for (int i = 0; i < 5; i++)
    {
        uint8_t frame[8];
        fillPattern(frame, sizeof(frame), (uint8_t)(0x10 * (i + 1)));
        captureFrame('R', frame, sizeof(frame), (int16_t)(-50 - i), (int8_t)i);
    }

    for (int i = 0; i < 5; i++)
    {
        const std::string line = drained();
        char want[80];
        snprintf(want, sizeof(want), "I instr.frame dir=rx len=8 rssi=%d snr=%d hex=", -50 - i, i);
        TEST_ASSERT_EQUAL_STRING_LEN_MESSAGE(want, line.c_str(), strlen(want), "FIFO-Reihenfolge verletzt");
    }
    TEST_ASSERT_EQUAL_STRING("", drained().c_str());
}

// Der eigentliche Grund fuer diesen Test: nach vielen Durchlaeufen liegt der
// Schreibzeiger irgendwo, und ein Satz muss ueber die Ringgrenze hinweg
// geschrieben und wieder gelesen werden koennen.
static void test_umlauf_ueber_die_ringgrenze(void)
{
    drainAll();

    uint8_t frame[100];

    // 100-Byte-Frames + 6 Byte Kopf: nach wenigen Runden ist die Ringgrenze
    // mehrfach ueberschritten.
    for (int round = 0; round < 40; round++)
    {
        fillPattern(frame, sizeof(frame), (uint8_t)round);
        captureFrame('R', frame, sizeof(frame), (int16_t)(-40 - round), 3);

        const std::string line = drained();
        TEST_ASSERT_FALSE_MESSAGE(line.empty(), "Satz nach Umlauf verschwunden");

        char want[300];
        int off = snprintf(want, sizeof(want), "I instr.frame dir=rx len=100 rssi=%d snr=3 hex=",
                           -40 - round);
        for (int i = 0; i < 100; i++)
            off += snprintf(want + off, sizeof(want) - off, "%02X", (uint8_t)(round + i));

        TEST_ASSERT_EQUAL_STRING_MESSAGE(want, line.c_str(), "Nutzdaten nach Umlauf verfaelscht");
    }
}

// Voller Ring: der ueberzaehlige Frame muss verworfen UND gezaehlt werden --
// und die Zaehlung muss beim Leerlaufen herauskommen. Ein stiller Verlust
// waere schlimmer als gar kein Mitschnitt: der Korpus behauptete dann
// Vollstaendigkeit, die er nicht hat.
static void test_ueberlauf_wird_gezaehlt_und_gemeldet(void)
{
    drainAll();

    uint8_t frame[UDP_TX_BUF_SIZE];
    fillPattern(frame, sizeof(frame), 0xA0);

    // 768 Byte Ring, Satz = 6 + 255 = 261 Byte -> zwei passen, der dritte
    // nicht mehr (2*261 = 522, frei sind 767).
    captureFrame('R', frame, sizeof(frame), -1, -1);
    captureFrame('R', frame, sizeof(frame), -2, -2);
    captureFrame('R', frame, sizeof(frame), -3, -3);   // muss verworfen werden

    std::string line = drained();
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line.c_str(), "rssi=-1 "), "erster Satz fehlt");
    // der groesste Frame passt ganz in eine Zeile
    TEST_ASSERT_EQUAL_INT(2 * UDP_TX_BUF_SIZE, (int)(line.size() - line.find("hex=") - 4));

    line = drained();
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line.c_str(), "rssi=-2 "), "zweiter Satz fehlt");

    // Ring leer -> jetzt muss die Verlustmeldung kommen.
    TEST_ASSERT_EQUAL_STRING_MESSAGE("I instr.frame why=dropped dropped=1 serial_bytes=0", drained().c_str(),
                                     "Verlustmeldung fehlt");

    // ... und danach Ruhe.
    TEST_ASSERT_EQUAL_STRING("", drained().c_str());
}

static void test_leere_und_ungueltige_eingaben(void)
{
    drainAll();

    uint8_t frame[4] = { 1, 2, 3, 4 };
    captureFrame('R', NULL, 4, 0, 0);        // kein Puffer
    captureFrame('R', frame, 0, 0, 0);       // Laenge 0

    TEST_ASSERT_EQUAL_STRING_MESSAGE("", drained().c_str(), "ungueltige Eingabe darf keinen Satz erzeugen");

    // Auch der Konsument muss Unsinn abweisen, ohne zu schreiben.
    CaptureRecord rec;
    char hex[8];
    TEST_ASSERT_EQUAL_INT(CAPTURE_NONE, captureNext(rec, NULL, 16));
    TEST_ASSERT_EQUAL_INT(CAPTURE_NONE, captureNext(rec, hex, 0));
}

// Zu kleiner Ausgabepuffer: das Hex darf verkuerzt werden, aber der Ring muss
// weiterruecken. Bliebe er stehen, laege derselbe Satz beim naechsten Aufruf
// wieder an -- der Mitschnitt haenge fest und wiederholte ewig eine Zeile.
static void test_zu_kleiner_puffer_haengt_den_ring_nicht_auf(void)
{
    drainAll();

    uint8_t frame[32];
    fillPattern(frame, sizeof(frame), 0x70);
    captureFrame('R', frame, sizeof(frame), -60, 4);
    captureFrame('T', frame, sizeof(frame), 0, 0);

    // Nicht Platz fuer alle 64 Hexzeichen. Der Puffer darf bis auf das letzte
    // Byte gefuellt werden, aber keines darueber hinaus -- ASan im
    // Testenvironment faengt einen Ueberlauf zusaetzlich ab.
    char small[12];
    CaptureRecord rec;
    TEST_ASSERT_EQUAL_INT(CAPTURE_FRAME, captureNext(rec, small, sizeof(small)));
    TEST_ASSERT_EQUAL_STRING("7071727374", small);
    TEST_ASSERT_EQUAL_UINT16(32, rec.len);

    // Der zweite Satz muss jetzt kommen -- nicht noch einmal der erste.
    TEST_ASSERT_EQUAL_STRING(
        "I instr.frame dir=tx len=32 "
        "hex=707172737475767778797A7B7C7D7E7F808182838485868788898A8B8C8D8E8F", drained().c_str());

    TEST_ASSERT_EQUAL_STRING("", drained().c_str());
}

// Zweite Verlustquelle: printfdeb() verwirft auf nRF52 Ausgabe, wenn der
// USB-CDC-Puffer voll bleibt. Ein sauber durch den Ring gelaufener Frame kann
// so trotzdem unvollstaendig im Log landen -- die Zahl muss deshalb neben der
// Ringverlustzahl stehen, und sie muss als Zuwachs gemeldet werden, nicht als
// Gesamtstand seit dem Start.
static void test_serielle_verluste_werden_als_zuwachs_gemeldet(void)
{
    drainAll();

    g_testDroppedBytes = 4096;
    TEST_ASSERT_EQUAL_STRING("I instr.frame why=dropped dropped=0 serial_bytes=4096", drained().c_str());

    // Kein weiterer Zuwachs -> keine Wiederholung. Der Gesamtstand bleibt ja
    // stehen; gemeldet wird nur, was seit der letzten Meldung dazukam.
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", drained().c_str(), "Gesamtstand statt Zuwachs gemeldet");

    g_testDroppedBytes = 4096 + 512;
    TEST_ASSERT_EQUAL_STRING("I instr.frame why=dropped dropped=0 serial_bytes=512", drained().c_str());
}

// Bei abgeschaltetem Mitschnitt gehoert die Meldung nicht ins Log -- der
// Zaehlerstand muss aber mitlaufen, sonst meldet das Einschalten den ganzen
// Rueckstau seit dem Systemstart.
static void test_ohne_mitschnitt_keine_meldung(void)
{
    drainAll();

    bLORADEBUG = false;
    bTXCAPTURE = false;
    g_testDroppedBytes = 10000;

    TEST_ASSERT_EQUAL_STRING("", drained().c_str());

    bLORADEBUG = true;
    g_testDroppedBytes = 10000 + 64;
    TEST_ASSERT_EQUAL_STRING_MESSAGE("I instr.frame why=dropped dropped=0 serial_bytes=64", drained().c_str(),
                                     "nur der Zuwachs seit dem Einschalten zaehlt");
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_leerer_ring_liefert_nichts);
    RUN_TEST(test_rx_satz_kommt_unversehrt_zurueck);
    RUN_TEST(test_tx_satz_traegt_kein_rssi);
    RUN_TEST(test_reihenfolge_bleibt_erhalten);
    RUN_TEST(test_umlauf_ueber_die_ringgrenze);
    RUN_TEST(test_ueberlauf_wird_gezaehlt_und_gemeldet);
    RUN_TEST(test_leere_und_ungueltige_eingaben);
    RUN_TEST(test_zu_kleiner_puffer_haengt_den_ring_nicht_auf);
    RUN_TEST(test_serielle_verluste_werden_als_zuwachs_gemeldet);
    RUN_TEST(test_ohne_mitschnitt_keine_meldung);
    return UNITY_END();
}
