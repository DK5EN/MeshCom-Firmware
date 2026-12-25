// Erste native Testsuite: Rufzeichen-Validierung (checkRegexCall).
//
// Warum diese zuerst: checkRegexCall entscheidet, welche Absender- und
// Zielrufzeichen im Mesh akzeptiert werden. Sie ist reine Ein-/Ausgabe-Logik,
// haengt nur an Regexp.cpp und ist damit ohne jede Quelltextaenderung nativ
// pruefbar.
//
// Die Erwartungswerte stammen aus dem Amateurfunk-Rufzeichenschema und aus den
// im Code explizit gelisteten Sonderfaellen — nicht aus der Ausgabe der
// Funktion selbst. Ein Test, dessen Sollwert vom Pruefling erzeugt wurde,
// kann nur Regressionen finden, keine bestehenden Fehler.
//
//   pio test -e native

#include <unity.h>

#include <Arduino.h>
#include <regex_functions.h>
#include <Regexp.h>

void setUp(void) {}
void tearDown(void) {}

// ------------------------------------------------------------ gueltige Rufzeichen

static void test_akzeptiert_gaengige_rufzeichen(void)
{
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("OE1KBC"), "OE1KBC");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DK5EN"), "DK5EN");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DL2JA"), "DL2JA");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DB0ED"), "DB0ED");
}

static void test_akzeptiert_ssid_suffix(void)
{
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DK5EN-1"), "einstellige SSID");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DK5EN-98"), "zweistellige SSID");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("DL2JA-2"), "SSID 2");
}

// ------------------------------------------------------- dokumentierte Sonderfaelle
// Diese Werte stehen als explizite Vergleiche in regex_functions.cpp.

static void test_akzeptiert_dienstkennungen(void)
{
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("*"), "TOALL");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("H"), "HEY");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("HG"), "HEY vom Gateway");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("BOT GATE"), "BOT GATE");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("WLNK-1"), "WLNK-1");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("APRS2SOTA"), "APRS2SOTA");
}

// TM-42: "TEST" is the designated group for bench/injector traffic -- the
// central server filters it, unlike group "9999". checkRegexCall() lists it
// (and "TESTER") as explicit literal matches, same as "BOT GATE"/"WLNK-1"
// above; this pins that they stay accepted and that lookalikes the code does
// NOT list explicitly keep failing through the general callsign regex (no
// digit in "TESTX", lowercase not in the regex's [A-Z] class).
static void test_akzeptiert_gruppe_test(void)
{
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("TEST"), "TEST muss als Zielgruppe akzeptiert werden");
    TEST_ASSERT_TRUE_MESSAGE(checkRegexCall("TESTER"), "TESTER muss akzeptiert werden");
}

static void test_lehnt_test_variationen_ab(void)
{
    // Kein explizit gelisteter Sonderfall und faellt nicht unter die
    // Rufzeichen-Regex (kein Ziffernanteil) -- muss abgelehnt werden.
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("TESTX"), "TESTX ist kein gelisteter Sonderfall und hat keine Ziffer");
    // checkRegexCall() vergleicht "TEST" fallsensitiv (compareTo); Kleinschreibung
    // ist nicht gelistet und die Regex kennt nur [A-Z].
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("test"), "Kleinschreibung wird nicht akzeptiert (fallsensitiv)");
}

static void test_lehnt_swl_kennung_de_ab(void)
{
    // "DE" ist eine SWL-Kennung, kein sendeberechtigtes Rufzeichen.
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("DE"), "DE muss abgelehnt werden");
}

// ---------------------------------------------------------------- Randfaelle

static void test_lehnt_leeres_rufzeichen_ab(void)
{
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall(""), "leerer String");
}

static void test_lehnt_offensichtlichen_unsinn_ab(void)
{
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("ABCDEFGH"), "nur Buchstaben, keine Ziffer");
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("12345"), "nur Ziffern");
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("OE1KBC!"), "Sonderzeichen am Ende");
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall(" OE1KBC"), "fuehrendes Leerzeichen");
}

// Sehr langes Rufzeichen: darf nicht abstuerzen und muss abgelehnt werden.
// Regexp.cpp arbeitet mit setjmp/longjmp — ein Ueberlauf waere hier sichtbar.
static void test_ueberlanges_rufzeichen_stuerzt_nicht_ab(void)
{
    String lang;
    for (int i = 0; i < 300; i++)
        lang += "A";
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall(lang), "300 Zeichen muessen abgelehnt werden");
}

// ------------------------------------------------------------- Shim-Selbsttest
// Wenn der Shim falsch ist, sind alle anderen Ergebnisse wertlos.

static void test_shim_string_verhaelt_sich_wie_erwartet(void)
{
    String s = "DK5EN-98";
    TEST_ASSERT_EQUAL_UINT(8, s.length());
    TEST_ASSERT_EQUAL_INT(5, s.indexOf('-'));
    TEST_ASSERT_EQUAL_STRING("DK5EN", s.substring(0, 5).c_str());
    TEST_ASSERT_EQUAL_STRING("98", s.substring(6).c_str());
    TEST_ASSERT_TRUE(s.startsWith("DK5"));
    TEST_ASSERT_EQUAL_INT(0, s.compareTo(String("DK5EN-98")));
}

static void test_shim_uhr_ist_steuerbar(void)
{
    mc_test_set_millis(1000);
    TEST_ASSERT_EQUAL_UINT32(1000, millis());
    mc_test_advance_millis(500);
    TEST_ASSERT_EQUAL_UINT32(1500, millis());
    // Verdict Finding 8a: Shim-Uhr auf 0 zuruecksetzen -- dieser Test liess
    // sie zuvor bei 1500 stehen und beeinflusste damit jeden spaeter in
    // dieser Suite laufenden Test, der sich (unbewusst) auf millis()==0 beim
    // Start verlaesst.
    mc_test_set_millis(0);
}

static void test_shim_zufall_ist_deterministisch(void)
{
    randomSeed(12345);
    long a1 = random(0, 11), a2 = random(0, 11), a3 = random(0, 11);
    randomSeed(12345);
    TEST_ASSERT_EQUAL_INT32(a1, random(0, 11));
    TEST_ASSERT_EQUAL_INT32(a2, random(0, 11));
    TEST_ASSERT_EQUAL_INT32(a3, random(0, 11));
}

// ------------------------------------------------------------ Board-Profil
// Sichert, dass der native Build dieselben Ringgroessen sieht wie die Boards,
// gegen die wir testen. Ohne explizites Profil faellt configuration_global.h
// in den #else-Zweig (MAX_DEDUP_RING 70 statt 100) und die Tests wuerden
// eine Konfiguration pruefen, die auf keiner Hardware existiert.

static void test_board_profil_ist_gepinnt(void)
{
    // MAX_MHEARD/MAX_MHPATH entfielen mit MHeard (MeshCom 5 Welle 4).
    TEST_ASSERT_EQUAL_INT_MESSAGE(20, MAX_RING, "MAX_RING (ESP32-S3/RAK-Profil)");
    TEST_ASSERT_EQUAL_INT_MESSAGE(100, MAX_DEDUP_RING, "MAX_DEDUP_RING");
}

// ------------------------------------------------------------ Via-Liste
// GW-CALL-01 (D5 = A): the refusal of a country prefix is by design, not by accident.
static void test_lehnt_laenderkennung_mit_schraegstrich_ab(void)
{
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("SV/OE3WFA"), "SV/OE3WFA");
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("SV1/OE3WFA"), "SV1/OE3WFA");
    TEST_ASSERT_FALSE_MESSAGE(checkRegexCall("OE3WFA/P"), "OE3WFA/P");
}

static void test_reject_hint_names_the_slash(void)
{
    String slash = callRejectHint("SV/OE3WFA");
    TEST_ASSERT_TRUE_MESSAGE(slash.indexOf("'/'") >= 0, "hint names the slash");
    TEST_ASSERT_TRUE_MESSAGE(slash.indexOf("-SSID") >= 0, "hint names the SSID");
    String plain = callRejectHint("XX");
    TEST_ASSERT_TRUE_MESSAGE(plain.indexOf("'/'") < 0, "plain text has no slash hint");
    TEST_ASSERT_TRUE_MESSAGE(plain.indexOf("-SSID") >= 0, "plain text names the grammar");
}

static void test_via_akzeptiert_gueltige_listen(void)
{
    TEST_ASSERT_TRUE(checkViaList(String("DK8VW-99")));
    TEST_ASSERT_TRUE(checkViaList(String("DK8VW")));
    TEST_ASSERT_TRUE(checkViaList(String("DK8VW-0")));
    TEST_ASSERT_TRUE(checkViaList(String("OE1KBC-24,OE1KFR-12")));
}

static void test_via_lehnt_ungueltige_ssid_ab(void)
{
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-P")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-100")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-P,10")));
    // Das eigene Rufzeichen eines Relais ist kanonisch "-5" (normalizeOwnCall),
    // checkMesh() vergleicht exakt: "-05" traefe nie
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-05")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-00")));
}

static void test_via_lehnt_leere_eintraege_ab(void)
{
    TEST_ASSERT_FALSE(checkViaList(String("")));
    TEST_ASSERT_FALSE(checkViaList(String(",DK8VW-99")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-99,")));
    TEST_ASSERT_FALSE(checkViaList(String("DK8VW-99,,OE1KBC-1")));
}

static void test_via_lehnt_sondermarken_und_ueberlaenge_ab(void)
{
    TEST_ASSERT_FALSE(checkViaList(String("*")));
    TEST_ASSERT_FALSE(checkViaList(String("H")));
    TEST_ASSERT_FALSE(checkViaList(String("HG")));
    TEST_ASSERT_FALSE(checkViaList(String("OE1KBC-24,H")));
    // 39 Zeichen gehen, 40 nicht
    TEST_ASSERT_TRUE(checkViaList(String("OE1KBC-24,OE1KFR-12,OE1ABC-12,OE1DEF-22")));
    TEST_ASSERT_FALSE(checkViaList(String("OE1KBC-24,OE1KFR-12,OE1ABC-12,DL10DEF-22")));
    TEST_ASSERT_FALSE(checkViaList(String("OE1KBC-24,OE1KFR-12,OE1ABC-1,OE1DEF-2,OE1GHI-3")));
}

// Die Web-GUI ("setvia") vergleicht gegen diese Form; ohne sie meldete sie
// bei "dk8vw-99" oder "none" FAIL, obwohl --via den Wert uebernommen hatte.
static void test_via_kanonische_form(void)
{
    TEST_ASSERT_EQUAL_STRING("DK8VW-99", viaCanonical(String(" dk8vw-99 ")).c_str());
    TEST_ASSERT_EQUAL_STRING("OE1KBC-24,OE1KFR-12", viaCanonical(String("oe1kbc-24,oe1kfr-12")).c_str());
    TEST_ASSERT_EQUAL_STRING("", viaCanonical(String("none")).c_str());
    TEST_ASSERT_EQUAL_STRING("", viaCanonical(String("NONE")).c_str());
    TEST_ASSERT_EQUAL_STRING("", viaCanonical(String("  ")).c_str());
}

// ------------------------------------------------ own callsign, nine character limit

// meshcom_settings.node_call holds nine characters. A longer own call is refused
// in every branch of normalizeOwnCall(), never cut: "DL10ABC-12" cut to nine
// would be "DL10ABC-1", another station.
static void test_own_call_over_nine_characters_is_refused_unchanged(void)
{
    static const char *const tooLong[] = {
        "DL10ABC-12",   // base over six characters
        "OE100ABC-1",   // same, would be stored as "OE100ABC-"
        "OE100ABCDE",   // no SSID
        "A-12345678",   // base under three
        "ABCDEF-123",   // base without a digit
        "OE1/AB-123",   // base with another character
        "OE1ABC-1AB",   // SSID not a number
        "OE1ABC-123",   // canonical form still too long
    };

    for (const char *call : tooLong)
    {
        String s(call);
        TEST_ASSERT_FALSE_MESSAGE(normalizeOwnCall(s), call);
        TEST_ASSERT_EQUAL_STRING(call, s.c_str());
    }
}

static void test_own_call_up_to_nine_characters_still_passes(void)
{
    static const char *const same[] = {
        "*", "H", "HG", "TEST", "TESTER", "WLNK-1", "APRS2SOTA", "OE2YOTA-1",
        "XX0XXX-99", "DL10ABC-1", "DL1ABC-12",
    };

    for (const char *call : same)
    {
        String s(call);
        TEST_ASSERT_TRUE_MESSAGE(normalizeOwnCall(s), call);
        TEST_ASSERT_EQUAL_STRING(call, s.c_str());
    }

    // the limit applies to the canonical form
    String s("DL1ABC-001");
    TEST_ASSERT_TRUE(normalizeOwnCall(s));
    TEST_ASSERT_EQUAL_STRING("DL1ABC-1", s.c_str());

    // checkRegexCall() also judges received frames and has no length limit
    TEST_ASSERT_TRUE(checkRegexCall("DL10ABC-12"));
}

// --------------------------------------------------------- matcher error path

// The error exit of the matcher returns through the jump buffer of its own
// MatchState; a second object must be unaffected.
static void test_malformed_pattern_returns_error_code(void)
{
    char target[] = "OE1KBC";
    char bad[] = "(OE";
    char unclosed[] = "[A-Z";
    char good[] = "^OE";

    MatchState a(target);
    MatchState b(target);

    TEST_ASSERT_EQUAL_INT(REGEXP_MATCHED, b.Match(good));
    TEST_ASSERT_EQUAL_INT(ERR_MALFORMED_PATTERN_ENDS_WITH_RH_SQUARE_BRACKET, (signed char)a.Match(unclosed));
    (void)a.Match(bad);   // unfinished capture: must return, not crash
    TEST_ASSERT_EQUAL_INT(REGEXP_MATCHED, b.GetResult());
    TEST_ASSERT_EQUAL_INT(REGEXP_MATCHED, a.Match(good));
}

int main(int, char **)
{
    UNITY_BEGIN();

    RUN_TEST(test_shim_string_verhaelt_sich_wie_erwartet);
    RUN_TEST(test_shim_uhr_ist_steuerbar);
    RUN_TEST(test_shim_zufall_ist_deterministisch);
    RUN_TEST(test_board_profil_ist_gepinnt);

    RUN_TEST(test_akzeptiert_gaengige_rufzeichen);
    RUN_TEST(test_akzeptiert_ssid_suffix);
    RUN_TEST(test_akzeptiert_dienstkennungen);
    RUN_TEST(test_akzeptiert_gruppe_test);
    RUN_TEST(test_lehnt_test_variationen_ab);
    RUN_TEST(test_lehnt_swl_kennung_de_ab);
    RUN_TEST(test_lehnt_leeres_rufzeichen_ab);
    RUN_TEST(test_lehnt_offensichtlichen_unsinn_ab);
    RUN_TEST(test_ueberlanges_rufzeichen_stuerzt_nicht_ab);

    RUN_TEST(test_lehnt_laenderkennung_mit_schraegstrich_ab);
    RUN_TEST(test_reject_hint_names_the_slash);

    RUN_TEST(test_via_akzeptiert_gueltige_listen);
    RUN_TEST(test_via_lehnt_ungueltige_ssid_ab);
    RUN_TEST(test_via_lehnt_leere_eintraege_ab);
    RUN_TEST(test_via_lehnt_sondermarken_und_ueberlaenge_ab);
    RUN_TEST(test_via_kanonische_form);

    RUN_TEST(test_own_call_over_nine_characters_is_refused_unchanged);
    RUN_TEST(test_own_call_up_to_nine_characters_still_passes);
    RUN_TEST(test_malformed_pattern_returns_error_code);

    return UNITY_END();
}
