// Native Testsuite fuer den Config-Export/-Import als JSON
// (CS-03, BACKLOG.md #3.8h; Format und kanonische CRC-Form: src/config_json.h).
//
// Geprueft wird genau das, was die Akzeptanz von CS-03 verlangt:
//   * Export -> Import stellt JEDES exportierte Feld wieder her
//     (Vergleich ueber die ganze Struktur, nicht ueber eine Handvoll Felder)
//   * falsche CRC, falsche Layout-Generation, abgeschnittene Datei und ein
//     Wert ausserhalb seines Bereichs werden abgewiesen -- und in KEINEM
//     dieser Faelle darf ein einziges Byte in meshcom_settings landen
//   * unbekannte Schluessel werden ignoriert und gezaehlt, ohne die CRC zu
//     verletzen (sonst koennte keine aeltere Firmware eine neuere Datei lesen)
//   * die kanonische Form ist genau die, die der Header beschreibt: der Test
//     baut sie unabhaengig nach und rechnet die CRC selbst
//
//   pio test -e native_config

#include <settings_sanitize.h> /* WIFI-TXP-02 */
#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"

#include <string>
#include <cstring>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

#include <Arduino.h>
#include <configuration.h>
#include <nrf52/WisBlock-API.h>   // Shim aus test/test_config_json/stubs
#include <config_json.h>
#include <crc32_util.h>
#include <prod_lock.h>   // prodLockNormalise(): what the import path runs after configImportJson
#include <applink.h>     // APPLINK_SSET_WORD / APPLINK_SSET_BIT: the persisted "--applink on" bit

#include <ArduinoJson.h>

// ---- Link-Abhaengigkeiten von config_json.cpp ------------------------------
s_meshcom_settings meshcom_settings;
int BOARD_HARDWARE = 9;

// ---------------------------------------------------------------------------
// Helfer
// ---------------------------------------------------------------------------

static char g_buf[CONFIG_JSON_MAX];
static char g_err[160];

/* Alles auf 0 -- damit auch die Padding-Bytes definiert sind und der
 * Struktur-Vergleich im Round-Trip-Test nicht auf Muell hereinfaellt. */
static void wipe_settings(void)
{
    memset(&meshcom_settings, 0, sizeof(meshcom_settings));
}

/* Ein vollstaendig gefuellter Knoten. Die beiden Felder mit einer positiven
 * Untergrenze (max_hop_text 1..6, node_gpsbaud 1200..921600) MUESSEN gesetzt
 * werden -- ein genullter Knoten waere nicht exportierbar-importierbar. */
static void fill_settings(void)
{
    wipe_settings();

    snprintf(meshcom_settings.node_call, sizeof(meshcom_settings.node_call), "DK5EN-93");
    snprintf(meshcom_settings.node_short, sizeof(meshcom_settings.node_short), "5EN93");
    meshcom_settings.node_symid = 'S';
    meshcom_settings.node_symcd = '#';
    meshcom_settings.node_lat = 48.26940877;
    meshcom_settings.node_lon = 16.40922749;
    meshcom_settings.node_lat_c = 'N';
    meshcom_settings.node_lon_c = 'E';
    meshcom_settings.node_alt = 317;

    meshcom_settings.node_temp = 21.5f;
    meshcom_settings.node_hum = 44.0f;
    meshcom_settings.node_press = 1013.25f;

    snprintf(meshcom_settings.node_ossid, sizeof(meshcom_settings.node_ossid), "meshcom-srv");
    snprintf(meshcom_settings.node_opwd, sizeof(meshcom_settings.node_opwd), "srv-secret");

    meshcom_settings.node_hamnet_only = 1;
    meshcom_settings.node_sset = 0x0404;
    meshcom_settings.node_maxv = 4.24f;
    snprintf(meshcom_settings.node_extern, sizeof(meshcom_settings.node_extern), "192.168.100.100");
    meshcom_settings.node_msgid = 4711;

    meshcom_settings.max_hop_text = 3;

    meshcom_settings.node_power = 14;
    meshcom_settings.node_freq = 433.175f;
    meshcom_settings.node_bw = 250.0f;
    meshcom_settings.node_sf = 11;
    meshcom_settings.node_cr = 6;

    snprintf(meshcom_settings.node_atxt, sizeof(meshcom_settings.node_atxt), "bench node \"quoted\" & \\slash");
    meshcom_settings.node_sset2 = 0x0011;
    meshcom_settings.node_owgpio = 36;
    meshcom_settings.node_temp2 = 19.75f;
    meshcom_settings.node_utcoff = 2.0f;
    snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "CET-1CEST,M3.5.0,M10.5.0/3");
    meshcom_settings.node_gas_res = 12345.5f;
    meshcom_settings.node_co2 = 412.0f;

    meshcom_settings.node_mcp17io = 3;
    meshcom_settings.node_mcp17out = 5;
    meshcom_settings.node_mcp17in = 7;
    for (int i = 0; i < 16; i++)
        snprintf(meshcom_settings.node_mcp17t[i], sizeof(meshcom_settings.node_mcp17t[i]), "port%02d", i);

    for (int i = 0; i < 6; i++)
        meshcom_settings.node_gcb[i] = 100 + i;

    meshcom_settings.node_country = 8;
    meshcom_settings.node_track_freq = 433.9f;
    meshcom_settings.node_preamplebits = 32;
    meshcom_settings.node_ss_rx_pin = 12;
    meshcom_settings.node_ss_tx_pin = 13;
    meshcom_settings.node_ss_baud = 9600;
    meshcom_settings.node_postime = 30;
    snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "server-pwd");
    meshcom_settings.node_sset3 = 0x0002;
    meshcom_settings.bt_code = 123456;
    meshcom_settings.node_button_pin = 0;

    snprintf(meshcom_settings.node_ownip, sizeof(meshcom_settings.node_ownip), "192.168.68.66");
    snprintf(meshcom_settings.node_owngw, sizeof(meshcom_settings.node_owngw), "192.168.68.1");
    snprintf(meshcom_settings.node_ownms, sizeof(meshcom_settings.node_ownms), "255.255.255.0");
    snprintf(meshcom_settings.node_name, sizeof(meshcom_settings.node_name), "Martin");
    snprintf(meshcom_settings.node_webpwd, sizeof(meshcom_settings.node_webpwd), "web-secret");
    snprintf(meshcom_settings.node_ssid, sizeof(meshcom_settings.node_ssid), "home-wlan");
    snprintf(meshcom_settings.node_pwd, sizeof(meshcom_settings.node_pwd), "wlan-secret-in-clear");

    meshcom_settings.node_analog_pin = 2;
    meshcom_settings.node_analog_faktor = 1.5f;

    snprintf(meshcom_settings.node_parm, sizeof(meshcom_settings.node_parm), "PARM.A,B,C");
    snprintf(meshcom_settings.node_unit, sizeof(meshcom_settings.node_unit), "UNIT.V,A,W");
    snprintf(meshcom_settings.node_format, sizeof(meshcom_settings.node_format), "FMT.1");
    snprintf(meshcom_settings.node_eqns, sizeof(meshcom_settings.node_eqns), "EQNS.0,1,0");
    snprintf(meshcom_settings.node_values, sizeof(meshcom_settings.node_values), "1,2,3");
    meshcom_settings.node_parm_time = 15;

    meshcom_settings.node_wifi_power = 60;
    snprintf(meshcom_settings.node_lora_call, sizeof(meshcom_settings.node_lora_call), "DK5EN-1");

    meshcom_settings.node_analog_alpha = 0.25f;
    meshcom_settings.node_analog_slope = 1.0f;
    meshcom_settings.node_analog_offset = 0.5f;
    meshcom_settings.node_analog_atten = 0.125f;

    snprintf(meshcom_settings.node_gwsrv, sizeof(meshcom_settings.node_gwsrv), "AT");

    meshcom_settings.node_tempi_off = -1.5f;
    meshcom_settings.node_tempo_off = 2.25f;
    meshcom_settings.node_shunt = 0.002f;
    meshcom_settings.node_imax = 20.0f;
    meshcom_settings.node_isamp = 7;

    snprintf(meshcom_settings.node_owndns, sizeof(meshcom_settings.node_owndns), "192.168.68.1");
    meshcom_settings.node_contrast = 200;
    snprintf(meshcom_settings.node_ownntp, sizeof(meshcom_settings.node_ownntp), "ntp.example.org");

    meshcom_settings.node_gpsbaud = 9600;
    meshcom_settings.node_netmode = 1;
    meshcom_settings.node_gpsdebug = 2;
    meshcom_settings.node_relay = 0x0003;
    snprintf(meshcom_settings.node_via, sizeof(meshcom_settings.node_via), "DK5EN-99");
    meshcom_settings.node_sset4 = 0x0002;
    snprintf(meshcom_settings.node_aprsmc, sizeof(meshcom_settings.node_aprsmc), "MC");
    meshcom_settings.node_pingtime = 60;
    snprintf(meshcom_settings.node_pingcall, sizeof(meshcom_settings.node_pingcall), "OE1XAR-1");
    meshcom_settings.node_pingmax = 5;
    meshcom_settings.node_ethmtu = 1400;
    meshcom_settings.node_stor = 1; /* retired, still a schema row: default is 0, so 1 proves the round trip */
    meshcom_settings.node_rm = 1;   /* RM-06: default is 0, so 1 proves the round trip */
    meshcom_settings.node_rmstrict = 1; /* BF-01: default is 0, so 1 proves the round trip */
    meshcom_settings.node_autoupd = 1; /* AU-03: default is 0, so 1 proves the round trip (2 = auto is refused) */

    meshcom_settings.node_updchan = 1; /* AU-03: default is 0, so 1 proves the round trip */
}

static std::string do_export(void)
{
    size_t n = configExportJson(g_buf, sizeof(g_buf));
    TEST_ASSERT_TRUE_MESSAGE(n > 0, "export did not fit into CONFIG_JSON_MAX");
    TEST_ASSERT_TRUE(n == strlen(g_buf));
    return std::string(g_buf, n);
}

static int do_import(const std::string &doc)
{
    g_err[0] = '\0';
    return configImportJson(doc.data(), doc.size(), g_err, sizeof(g_err));
}

/* Ersetzt das erste Vorkommen; bricht den Test ab, wenn es das nicht gibt --
 * ein Test, der still nichts veraendert, wuerde sonst gruen luegen. */
static std::string replace_once(const std::string &s, const std::string &from, const std::string &to)
{
    size_t p = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, "pattern not found in exported document");
    return s.substr(0, p) + to + s.substr(p + from.size());
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

/* Die CRC-Parameter selbst: der Standard-Pruefwert. Stimmt der nicht, ist
 * jede weitere Aussage dieser Suite wertlos. */
static void test_crc32_check_value(void)
{
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926UL, crc32_buf("123456789", 9));
}

/* Export -> Import stellt die komplette Struktur wieder her. */
static void test_roundtrip_restores_every_field(void)
{
    fill_settings();

    s_meshcom_settings golden;
    memcpy(&golden, &meshcom_settings, sizeof(golden));

    std::string doc = do_export();

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));

    /* zuerst ein paar Felder namentlich -- ein memcmp-Fehler allein sagt
     * nicht, WELCHES Feld gelitten hat */
    TEST_ASSERT_EQUAL_STRING("DK5EN-93", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_STRING("wlan-secret-in-clear", meshcom_settings.node_pwd);
    TEST_ASSERT_EQUAL_STRING("bench node \"quoted\" & \\slash", meshcom_settings.node_atxt);
    TEST_ASSERT_EQUAL_STRING("port07", meshcom_settings.node_mcp17t[7]);
    TEST_ASSERT_EQUAL_INT(3, meshcom_settings.max_hop_text);
    TEST_ASSERT_EQUAL_INT(123456, meshcom_settings.bt_code);
    TEST_ASSERT_EQUAL_UINT32(9600u, (uint32_t)meshcom_settings.node_gpsbaud);
    /* TEST_ASSERT_EQUAL_DOUBLE ist in diesem Environment abgeschaltet
     * (Unity ohne UNITY_INCLUDE_DOUBLE) -- exakter Vergleich, der Wert ist
     * bei %.8f verlustfrei rundreisefaehig. */
    TEST_ASSERT_TRUE(meshcom_settings.node_lat == 48.26940877);
    TEST_ASSERT_TRUE(meshcom_settings.node_lon == 16.40922749);
    /* TZ-01: POSIX TZ string, byte-exact (commas, slashes, digits) */
    TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", meshcom_settings.node_tz);
    /* node_stor (retired, unused), default 0 -- the fill value 1 must survive */
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_stor);
    /* RM-06 (#1189): RM1 switch, default 0 -- the fill value 1 must survive */
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_rm);
    /* BF-01: RM strict security switch, default 0 -- the fill value 1 must survive */
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_rmstrict);
    /* AU-03 (#1187): auto update mode and channel, defaults 0 -- the fill values 2 / 1 must survive */
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_autoupd);
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_updchan);
    TEST_ASSERT_EQUAL_FLOAT(4.24f, meshcom_settings.node_maxv);
    TEST_ASSERT_EQUAL_FLOAT(0.002f, meshcom_settings.node_shunt);
    TEST_ASSERT_EQUAL_FLOAT(433.175f, meshcom_settings.node_freq);
    TEST_ASSERT_EQUAL_CHAR('N', meshcom_settings.node_lat_c);

    /* Bewusst NICHT in der Datei (config_json.cpp, Tabellenkommentar): die
     * laufenden Nachrichten-Zaehler und die letzten Sensorwerte. Sie bleiben
     * nach dem Import auf dem Wert des Knotens -- hier also auf dem Wipe. */
    TEST_ASSERT_EQUAL_INT(0, meshcom_settings.node_msgid);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_temp);
    golden.node_msgid = meshcom_settings.node_msgid;
    golden.node_temp = meshcom_settings.node_temp;
    golden.node_hum = meshcom_settings.node_hum;
    golden.node_press = meshcom_settings.node_press;
    golden.node_temp2 = meshcom_settings.node_temp2;
    golden.node_gas_res = meshcom_settings.node_gas_res;
    golden.node_co2 = meshcom_settings.node_co2;

    /* und dann die ganze Struktur, damit kein Feld unbemerkt durchrutscht */
    TEST_ASSERT_EQUAL_MEMORY(&golden, &meshcom_settings, sizeof(golden));
}

/* Ein zweiter Export nach dem Import muss byteidentisch sein -- das ist die
 * Akzeptanzbedingung aus dem Backlog. */
static void test_reexport_is_identical(void)
{
    fill_settings();
    std::string first = do_export();

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(first));

    std::string second = do_export();
    TEST_ASSERT_EQUAL_STRING(first.c_str(), second.c_str());
}

/* Die CRC haengt an den WERTEN, nicht an den Bytes: dieselbe Datei neu
 * formatiert (Einrueckung, andere Zahlenschreibweise) muss weiter passen. */
static void test_crc_survives_reformatting(void)
{
    fill_settings();
    std::string doc = do_export();

    JsonDocument parsed;
    TEST_ASSERT_FALSE(deserializeJson(parsed, doc));

    std::string pretty;
    serializeJsonPretty(parsed, pretty);
    TEST_ASSERT_TRUE(pretty != doc);

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(pretty));
    TEST_ASSERT_EQUAL_STRING("DK5EN-93", meshcom_settings.node_call);
}

/* Die kanonische Form unabhaengig nachgebaut (config_json.h, "CANONICAL
 * FORM"): Kopfzeile, layout/fw/hw, dann die vorhandenen Felder in
 * TABELLENreihenfolge -- hier bewusst gegen die Reihenfolge in der Datei,
 * in der node_alt vor node_call steht. */
static void test_canonical_form_is_as_documented(void)
{
    wipe_settings();
    meshcom_settings.max_hop_text = 4;      /* damit die Struktur exportierbar bleibt */
    meshcom_settings.node_gpsbaud = 38400;

    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);

    std::string canonical = head;
    canonical += "node_call=TEST-1\n";      /* node_call steht in der Tabelle vor ... */
    canonical += "node_alt=123\n";          /* ... node_alt */

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_alt\":\"123\",\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
    TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_INT(123, meshcom_settings.node_alt);
    /* fehlende Schluessel behalten den bisherigen Wert */
    TEST_ASSERT_EQUAL_INT(4, meshcom_settings.max_hop_text);
}

/* TZ-01: eine Datei OHNE node_tz (Export einer aelteren Firmware) bleibt
 * importierbar -- die CRC deckt nur vorhandene Schluessel ab -- und laesst
 * das node_tz des Knotens byteidentisch unveraendert. Gleicher Aufbau wie
 * test_canonical_form_is_as_documented (Dokument von Hand gebaut). */
static void test_import_without_node_tz_keeps_current_value(void)
{
    wipe_settings();
    meshcom_settings.max_hop_text = 4;
    meshcom_settings.node_gpsbaud = 38400;
    snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "CET-1CEST,M3.5.0,M10.5.0/3");

    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
    TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", meshcom_settings.node_tz);
}

/* TZ-01: ein leeres node_tz (= feste node_utcoff) wird als "" exportiert und
 * kommt als "" zurueck; ein 39-Zeichen-String passt, ein 40-Zeichen-String
 * (kein Platz fuer das NUL) weist die Datei ab. */
static void test_node_tz_empty_and_length_limit(void)
{
    fill_settings();
    meshcom_settings.node_tz[0] = '\0';
    std::string doc = do_export();
    TEST_ASSERT_TRUE(doc.find("\"node_tz\":\"\"") != std::string::npos);
    snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "<+0530>-5:30<+0630>-6:30,M3.5.0,M10.5.0"); /* valid POSIX TZ, 39 chars */
    TEST_ASSERT_EQUAL_INT(39, (int)strlen(meshcom_settings.node_tz));
    std::string doc39 = do_export();
    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc39));
    TEST_ASSERT_EQUAL_INT(39, (int)strlen(meshcom_settings.node_tz));

    /* 40 Zeichen: der Wert selbst wird im Dokument verlaengert (die CRC passt
     * dann nicht mehr, aber der Wertcheck laeuft vor der CRC -- config_json.h) */
    std::string bad = replace_once(doc39, "\"node_tz\":\"<", "\"node_tz\":\"<<");
    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_tz"));
}

/* TZ-02: node_tz must pass tzParse(); "" stays valid, anything else that does
 * not parse is refused (error names the key) and nothing is written. The CRC
 * is valid (exported from the bad value), so only the tz check can refuse. */
static void test_node_tz_invalid_is_refused(void)
{
    const char *bad[] = {"<+0x>junk", "GARBAGE!!", "CET-1CEST"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        fill_settings();
        snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "%s", bad[i]);
        std::string doc = do_export();

        wipe_settings();
        snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "CET-1CEST,M3.5.0,M10.5.0/3");
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_EVALUE, do_import(doc), bad[i]);
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_tz"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    /* valid rule and empty string still import */
    fill_settings();
    std::string good = do_export();
    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(good));
    TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", meshcom_settings.node_tz);

    fill_settings();
    meshcom_settings.node_tz[0] = '\0';
    std::string empty = do_export();
    wipe_settings();
    snprintf(meshcom_settings.node_tz, sizeof(meshcom_settings.node_tz), "CET-1");
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(empty));
    TEST_ASSERT_EQUAL_STRING("", meshcom_settings.node_tz);
}

static void test_crc_mismatch_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();

    /* nur die acht Hex-Ziffern austauschen, sonst bleibt die Datei identisch */
    std::string bad = doc;
    size_t p = bad.rfind("\"crc32\":\"");
    TEST_ASSERT_TRUE(p != std::string::npos);
    bad.replace(p + 9, 8, "deadbeef");
    TEST_ASSERT_TRUE(bad != doc);

    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));

    TEST_ASSERT_EQUAL_INT(CFG_IMP_ECRC, do_import(bad));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

static void test_layout_mismatch_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();

    char from[48];
    snprintf(from, sizeof(from), "\"layout\":%d", (int)FLASH_STRUCT_VERSION);
    std::string bad = replace_once(doc, from, "\"layout\":19700101");

    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));

    TEST_ASSERT_EQUAL_INT(CFG_IMP_ELAYOUT, do_import(bad));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

static void test_truncated_json_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    std::string bad = doc.substr(0, doc.size() / 2);

    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));

    TEST_ASSERT_EQUAL_INT(CFG_IMP_EPARSE, do_import(bad));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

/* Unbekannte Schluessel (Datei einer neueren Firmware) werden ignoriert und
 * gezaehlt -- und duerfen die CRC nicht kippen. */
static void test_unknown_key_is_ignored_and_counted(void)
{
    fill_settings();
    std::string doc = do_export();
    std::string mod = replace_once(doc, "\"settings\":{",
                                        "\"settings\":{\"node_futurefield\":\"42\",\"node_alsonew\":\"x\",");

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(mod));
    TEST_ASSERT_EQUAL_STRING("DK5EN-93", meshcom_settings.node_call);
    TEST_ASSERT_NOT_NULL(strstr(g_err, "2 unknown"));
}

/* Ein Wert ausserhalb seines Bereichs weist die GANZE Datei ab -- keine
 * halb angewandte Konfiguration. */
static void test_out_of_range_value_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    std::string bad = replace_once(doc, "\"max_hop_text\":\"3\"", "\"max_hop_text\":\"9\"");

    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));

    TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "max_hop_text"));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

/* #1183: node_ethmtu hat die Schemagrenzen 1280..1500 -- ein Import ausserhalb
 * (hier 1501 und 1279) weist die ganze Datei ab, der Wert bleibt unberuehrt. */
static void test_ethmtu_out_of_range_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();

    const char *bad_values[] = {"1501", "1279"};
    for (const char *v : bad_values)
    {
        std::string bad = replace_once(doc, "\"node_ethmtu\":\"1400\"",
                                            std::string("\"node_ethmtu\":\"") + v + "\"");

        wipe_settings();
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_ethmtu"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(1400, meshcom_settings.node_ethmtu);
}

/* GWU-04: node_honly (node_hamnet_only) is the 3-state network mode 0..3
 * (0 legacy, 1 Hamnet, 2 auto, 3 Internet) -- 3 is accepted and round-trips, 4 refuses
 * the whole file. */
static void test_honly_mode_range(void)
{
    /* export with the value set, so the CRC matches the document */
    fill_settings();
    meshcom_settings.node_hamnet_only = 3;
    std::string ok = do_export();
    TEST_ASSERT_TRUE_MESSAGE(ok.find("\"node_honly\":\"3\"") != std::string::npos,
                             "node_honly 3 is not exported");
    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(ok));
    TEST_ASSERT_EQUAL_INT(3, meshcom_settings.node_hamnet_only);

    fill_settings();
    meshcom_settings.node_hamnet_only = 4;
    std::string bad = do_export();
    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));
    TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_honly"));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

/* node_stor (retired, unused) has the schema bounds 0..1 -- an import outside
 * (2 and -1) refuses the whole file and leaves the value untouched. */
static void test_stor_out_of_range_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_stor\":\"1\"") != std::string::npos,
                             "node_stor is not exported");

    const char *bad_values[] = {"2", "-1"};
    for (const char *v : bad_values)
    {
        std::string bad = replace_once(doc, "\"node_stor\":\"1\"",
                                            std::string("\"node_stor\":\"") + v + "\"");

        wipe_settings();
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_stor"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_stor);
}

/* SENS-05: node_dht (one-wire DHT type, 11 or 22) is persist-only: it is in
 * SETTINGS_PERSIST_ONLY_LIST, not in CFG_FIELD_LIST, so the JSON export never
 * writes it and the import treats a "node_dht" key as unknown and ignores it.
 * That is why the importer needs no 11/22 check -- this pins the property: if
 * the key ever moves into CFG_FIELD_LIST the export assertion fails and the
 * 11/22 rule must be added to the importer's range check. */
static void test_dht_type_is_not_part_of_the_json_config(void)
{
    fill_settings();
    meshcom_settings.node_dht_type = 22;
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("node_dht") == std::string::npos,
                             "node_dht is exported: add the 11/22 rule to the import range check");

    std::string mod = replace_once(doc, "\"settings\":{", "\"settings\":{\"node_dht\":\"15\",");
    wipe_settings();
    meshcom_settings.node_dht_type = 22;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(mod));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "1 unknown"));
    TEST_ASSERT_EQUAL_INT(22, meshcom_settings.node_dht_type);
}

/* A file WITHOUT node_stor (export of an older firmware) stays
 * importable -- the CRC covers present keys only -- and leaves the node's own
 * node_stor unchanged, in both states (hand-built document, same shape as
 * test_import_without_node_tz_keeps_current_value). */
static void test_import_without_node_stor_keeps_current_value(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    for (int keep = 0; keep <= 1; keep++)
    {
        wipe_settings();
        meshcom_settings.max_hop_text = 4;
        meshcom_settings.node_gpsbaud = 38400;
        meshcom_settings.node_stor = keep;

        TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
        TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
        TEST_ASSERT_EQUAL_INT(keep, meshcom_settings.node_stor);
    }
}

/* EXTUDP-STATUS-01 / RELAY-ORDER-01: node_inatx (default off since 2026-12-12) and node_relaynoise (default on) are exported,
 * and an older file without the keys leaves the node's own value alone. */
static std::string build_doc_inatx(const char *extra_canon, const char *extra_json)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);
    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";
    canonical += extra_canon;
    char crc[16];
    snprintf(crc, sizeof(crc), "%08x", (unsigned int)crc32_buf(canonical.data(), canonical.size()));
    char doc[640];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"%s},\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, extra_json, crc);
    return std::string(doc);
}

static void test_inatx_relaynoise_exported_and_defaults(void)
{
    s_meshcom_settings def;
    TEST_ASSERT_FALSE(def.node_inatx);   // default off since 2026-12-12 (operator); relaynoise stays on
    TEST_ASSERT_TRUE(def.node_relaynoise);
    fill_settings();
    meshcom_settings.node_inatx = true;
    meshcom_settings.node_relaynoise = true;
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_inatx\":\"1\"") != std::string::npos, "node_inatx not exported");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_relaynoise\":\"1\"") != std::string::npos, "node_relaynoise not exported");
    TEST_ASSERT_FALSE(def.node_posparmk);   // POS-PARM-01 default off
    meshcom_settings.node_posparmk = true;
    doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_posparmk\":\"1\"") != std::string::npos, "node_posparmk not exported");
    TEST_ASSERT_FALSE(def.node_uvtag);   // POS-CFG-01 wave 3 default off
    meshcom_settings.node_uvtag = true;
    doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_uvtag\":\"1\"") != std::string::npos, "node_uvtag not exported");
    TEST_ASSERT_EQUAL_INT(0, def.node_ina226off);   // INA226-01: auto detection
    meshcom_settings.node_ina226off = 1;
    doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_ina226off\":\"1\"") != std::string::npos, "node_ina226off not exported");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"layout\":" + std::to_string((int)FLASH_STRUCT_VERSION)) != std::string::npos,
                             "layout is not FLASH_STRUCT_VERSION");
}

static void test_import_without_inatx_relaynoise_keeps_true(void)
{
    std::string doc = build_doc_inatx("", "");
    wipe_settings();
    meshcom_settings.max_hop_text = 4;
    meshcom_settings.node_gpsbaud = 38400;
    meshcom_settings.node_inatx = true;
    meshcom_settings.node_relaynoise = true;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_TRUE(meshcom_settings.node_inatx);
    TEST_ASSERT_TRUE(meshcom_settings.node_relaynoise);
}

static void test_import_inatx_relaynoise_false_applies(void)
{
    std::string doc = build_doc_inatx("node_inatx=0\nnode_relaynoise=0\n",
                                      ",\"node_inatx\":\"0\",\"node_relaynoise\":\"0\"");
    wipe_settings();
    meshcom_settings.max_hop_text = 4;
    meshcom_settings.node_gpsbaud = 38400;
    meshcom_settings.node_inatx = true;
    meshcom_settings.node_relaynoise = true;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_FALSE(meshcom_settings.node_inatx);
    TEST_ASSERT_FALSE(meshcom_settings.node_relaynoise);
}

/* WEB-UI-02 D2: node_pospre (position precision step, 0..4) is exported, defaults to 0,
 * applies on import, is kept when the key is missing and refuses the file outside 0..4. */
static void test_pospre_export_import_and_range(void)
{
    s_meshcom_settings def;
    TEST_ASSERT_EQUAL_INT(0, def.node_pospre);

    fill_settings();
    meshcom_settings.node_pospre = 3;
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_pospre\":\"3\"") != std::string::npos, "node_pospre not exported");

    doc = build_doc_inatx("node_pospre=2\n", ",\"node_pospre\":\"2\"");
    wipe_settings();
    meshcom_settings.max_hop_text = 4;
    meshcom_settings.node_gpsbaud = 38400;
    meshcom_settings.node_pospre = 0;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(2, meshcom_settings.node_pospre);

    doc = build_doc_inatx("", "");
    wipe_settings();
    meshcom_settings.max_hop_text = 4;
    meshcom_settings.node_gpsbaud = 38400;
    meshcom_settings.node_pospre = 4;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(4, meshcom_settings.node_pospre);

    doc = build_doc_inatx("node_pospre=5\n", ",\"node_pospre\":\"5\"");
    wipe_settings();
    meshcom_settings.node_pospre = 1;
    TEST_ASSERT_TRUE(do_import(doc) != CFG_IMP_OK);
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_pospre);
}

/* RM-06 (#1189): node_rm has the schema bounds 0..1 -- an import outside
 * (2 and -1) refuses the whole file and leaves the value untouched. */
static void test_rm_out_of_range_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_rm\":\"1\"") != std::string::npos,
                             "node_rm is not exported");

    const char *bad_values[] = {"2", "-1"};
    for (const char *v : bad_values)
    {
        std::string bad = replace_once(doc, "\"node_rm\":\"1\"",
                                            std::string("\"node_rm\":\"") + v + "\"");

        wipe_settings();
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_rm"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_rm);
}

/* RM-06: a file WITHOUT node_rm (export of an older firmware) stays importable
 * and leaves the node's own node_rm unchanged, in both states -- a restore must
 * never silently switch remote management on or off. */
static void test_import_without_node_rm_keeps_current_value(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    for (int keep = 0; keep <= 1; keep++)
    {
        wipe_settings();
        meshcom_settings.max_hop_text = 4;
        meshcom_settings.node_gpsbaud = 38400;
        meshcom_settings.node_rm = keep;

        TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
        TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
        TEST_ASSERT_EQUAL_INT(keep, meshcom_settings.node_rm);
    }
}

/* BF-01: node_rmstrict has the schema bounds 0..1 -- an import outside
 * (2 and -1) refuses the whole file and leaves the value untouched. */
static void test_rmstrict_out_of_range_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_rmstrict\":\"1\"") != std::string::npos,
                             "node_rmstrict is not exported");

    const char *bad_values[] = {"2", "-1"};
    for (const char *v : bad_values)
    {
        std::string bad = replace_once(doc, "\"node_rmstrict\":\"1\"",
                                            std::string("\"node_rmstrict\":\"") + v + "\"");

        wipe_settings();
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_rmstrict"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_rmstrict);
}

/* BF-01: a file WITHOUT node_rmstrict (export of an older firmware) stays importable
 * and leaves the node's own node_rmstrict unchanged, in both states -- a restore must
 * never silently switch the brute-force protection on or off. */
static void test_import_without_node_rmstrict_keeps_current_value(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    for (int keep = 0; keep <= 1; keep++)
    {
        wipe_settings();
        meshcom_settings.node_rmstrict = keep;

        TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
        TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
        TEST_ASSERT_EQUAL_INT(keep, meshcom_settings.node_rmstrict);
    }
}

/* AU-03 (#1187): node_autoupd has the schema bounds 0..2 (an imported 2 is normalised to 1 by prodLockNormalise), node_updchan 0..1 --
 * an import outside refuses the whole file and leaves the value untouched. */
static void test_autoupd_updchan_out_of_range_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_autoupd\":\"1\"") != std::string::npos,
                             "node_autoupd is not exported");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("\"node_updchan\":\"1\"") != std::string::npos,
                             "node_updchan is not exported");

    struct Case { const char *key; const char *good; const char *bad[2]; };
    const Case cases[] = {
        {"node_autoupd", "1", {"3", "-1"}},   /* 2 is accepted, see test_import_autoupd_two_is_normalised_to_one */
        {"node_updchan", "1", {"2", "-1"}},
    };
    for (const Case &c : cases)
    {
        for (const char *v : c.bad)
        {
            std::string bad = replace_once(doc, std::string("\"") + c.key + "\":\"" + c.good + "\"",
                                                std::string("\"") + c.key + "\":\"" + v + "\"");

            wipe_settings();
            s_meshcom_settings before;
            memcpy(&before, &meshcom_settings, sizeof(before));

            TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
            TEST_ASSERT_NOT_NULL(strstr(g_err, c.key));
            TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
        }
    }

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_autoupd);
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_updchan);
}

/* AU-03: a file WITHOUT node_autoupd / node_updchan (export of an older firmware)
 * stays importable and leaves the node's own values unchanged -- a restore must
 * never silently switch auto update on or move the update channel. */
static void test_import_without_autoupd_updchan_keeps_current_values(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    for (int keep = 0; keep <= 1; keep++)
    {
        wipe_settings();
        meshcom_settings.max_hop_text = 4;
        meshcom_settings.node_gpsbaud = 38400;
        meshcom_settings.node_autoupd = keep;
        meshcom_settings.node_updchan = keep & 1;

        TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
        TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
        TEST_ASSERT_EQUAL_INT(keep, meshcom_settings.node_autoupd);
        TEST_ASSERT_EQUAL_INT(keep & 1, meshcom_settings.node_updchan);
    }
}

/* Source text of a repo file; pio runs native tests from the project root, a few "../" are tolerated. */
static std::string read_file(const char *rel)
{
    return repo_slurp(rel);
}

/* Production lock: node_ptime / node_pingtime / node_pingmax keep their OLD wide import ranges
 * (0..1800, 0..86400, 0..100) so a backup written by an earlier build is not refused as a whole;
 * a value just outside those old ranges is still refused (whole file). The values inside are
 * repaired by prodLockNormalise (test_prod_lock_import_old_values_are_repaired). Edges cannot be
 * imported here: the CRC covers the value. */
static void test_prod_lock_import_ranges(void)
{
    fill_settings();
    std::string doc = do_export();

    struct Case { const char *key; const char *good; const char *bad[2]; };
    const Case cases[] = {
        {"node_ptime",    "15",    {"1801", "-1"}},
        {"node_pingtime", "60",    {"86401", "-1"}},
        {"node_pingmax",  "5",     {"101", "-1"}},
    };
    for (const Case &c : cases)
    {
        const std::string from = std::string("\"") + c.key + "\":\"" + c.good + "\"";
        TEST_ASSERT_TRUE_MESSAGE(doc.find(from) != std::string::npos, c.key);

        for (const char *v : c.bad)
        {
            wipe_settings();
            TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_EVALUE,
                do_import(replace_once(doc, from, std::string("\"") + c.key + "\":\"" + v + "\"")), c.key);
            TEST_ASSERT_NOT_NULL(strstr(g_err, c.key));
        }
    }
}

/* AppLink: the persisted "--applink on" bit must survive every path that rewrites the settings word:
 * the production normaliser (runs on every settings load and on a config import) and the config JSON
 * export/import (which clamps the sset words to 0..65535, config_json.h). A bit the normaliser retired
 * (sset4 0x0100) or one above bit 15 silently turned AppLink off after a reboot. */
static void test_applink_bit_survives_normalise_and_config_roundtrip(void)
{
    TEST_ASSERT_TRUE_MESSAGE((APPLINK_SSET_BIT & (APPLINK_SSET_BIT - 1)) == 0 && APPLINK_SSET_BIT > 0, "one bit");
    TEST_ASSERT_TRUE_MESSAGE(APPLINK_SSET_BIT <= 0x8000, "above bit 15 the config import clamps the word to 65535");

    /* production and INSTRUMENT */
    for (int instrument = 0; instrument < 2; instrument++)
    {
        wipe_settings();
        APPLINK_SSET_WORD(meshcom_settings) |= APPLINK_SSET_BIT;
        prodLockNormalise(meshcom_settings, instrument != 0, true);
        TEST_ASSERT_TRUE_MESSAGE((APPLINK_SSET_WORD(meshcom_settings) & APPLINK_SSET_BIT) != 0,
                                 "prodLockNormalise() cleared the AppLink bit");
    }

    /* export -> wipe -> import -> normalise (the sub_config_upload order) */
    fill_settings();
    APPLINK_SSET_WORD(meshcom_settings) |= APPLINK_SSET_BIT;
    const std::string doc = do_export();
    wipe_settings();
    TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_OK, do_import(doc), g_err);
    TEST_ASSERT_TRUE_MESSAGE((APPLINK_SSET_WORD(meshcom_settings) & APPLINK_SSET_BIT) != 0, "config import lost the AppLink bit");
    prodLockNormalise(meshcom_settings, false, true);
    TEST_ASSERT_TRUE_MESSAGE((APPLINK_SSET_WORD(meshcom_settings) & APPLINK_SSET_BIT) != 0,
                             "normalise after the import cleared the AppLink bit");

    /* not set by default */
    wipe_settings();
    TEST_ASSERT_TRUE((APPLINK_SSET_WORD(meshcom_settings) & APPLINK_SSET_BIT) == 0);
}

/* Stale bit: until v4.35p (2026-04) "--gpsdebug on" wrote node_sset2 0x0010. A node upgraded with
 * that bit still set must NOT come up with AppLink on: only a word written by "--applink on|off"
 * (which also sets the CONFIGURED marker) counts. Same pattern as the charge LED marker. */
static void test_applink_stale_gpsdebug_bit_is_off(void)
{
    TEST_ASSERT_FALSE_MESSAGE(applinkSettingOn(APPLINK_SSET_BIT), "stale --gpsdebug bit switched AppLink on");
    TEST_ASSERT_FALSE(applinkSettingOn(0));
    TEST_ASSERT_FALSE(applinkSettingOn(APPLINK_SSET_MARK));            /* configured, off */
    TEST_ASSERT_TRUE(applinkSettingOn(applinkSettingWrite(0, true)));
    TEST_ASSERT_TRUE(applinkSettingOn(applinkSettingWrite(APPLINK_SSET_BIT, true)));
    TEST_ASSERT_FALSE(applinkSettingOn(applinkSettingWrite(APPLINK_SSET_BIT, false)));  /* off clears the stale bit */
    TEST_ASSERT_EQUAL_HEX(0x4001 | APPLINK_SSET_MARK | APPLINK_SSET_BIT, applinkSettingWrite(0x4001, true));  /* other bits kept */
    TEST_ASSERT_TRUE((APPLINK_SSET_MARK & APPLINK_SSET_BIT) == 0 && APPLINK_SSET_MARK <= 0x8000);
    /* ACCEPTED residual risk (operator 2026-11-21, src/applink.h): --gpsdebug (0x0010, until 2026-04)
     * plus --checkmesh (0x2000, released v4.35p May-June 2026) both left on reads as "on". Pinned here
     * so a change of this rule is a deliberate decision, not an accident. */
    TEST_ASSERT_TRUE(applinkSettingOn(0x0010 | 0x2000));
    TEST_ASSERT_FALSE(applinkSettingOn(0x2000));   /* --checkmesh alone: off */
}

#define APPLINK_STR2(x) #x
#define APPLINK_STR(x) APPLINK_STR2(x)

/* The AppLink bit is not a bit another writer owns: no toggle-table row of that word may clear it (a row
 * mask such as 0xFFFFFFEF, or any 16-bit AND mask, would wipe it on an unrelated --xyz off). */
static void test_applink_bit_not_cleared_by_toggle_rows(void)
{
    const std::string src = command_source();
    const std::string word = std::string("&meshcom_settings.") + APPLINK_STR(APPLINK_SSET_FIELD) + ",";
    int rows = 0;
    size_t pos = 0;
    while ((pos = src.find(word, pos)) != std::string::npos)
    {
        size_t eol = src.find('\n', pos);
        std::string line = src.substr(pos, eol - pos);
        const unsigned long mask = strtoul(line.c_str() + word.size(), nullptr, 16);
        TEST_ASSERT_TRUE_MESSAGE((mask & APPLINK_SSET_BIT) != 0 && (mask & APPLINK_SSET_MARK) != 0, line.c_str());
        rows++;
        pos = eol;
    }
    TEST_ASSERT_TRUE_MESSAGE(rows > 5, "no toggle rows of the AppLink word found, the scan is broken");
}

/* A config file from a build before the production lock holds ptime 1800 / pingtime 5000 / pingmax 100
 * (the old setter ceilings). The import must succeed (not lock the operator out of a restore), and the
 * normaliser that sub_config_upload and the boot load run afterwards must end at legal values. */
static void test_prod_lock_import_old_values_are_repaired(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\nnode_ptime=1800\nnode_pingtime=5000\nnode_pingmax=100\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[640];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\",\"node_ptime\":\"1800\","
             "\"node_pingtime\":\"5000\",\"node_pingmax\":\"100\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    wipe_settings();
    TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_OK, do_import(std::string(doc)), g_err);
    TEST_ASSERT_EQUAL_INT(1800, meshcom_settings.node_parm_time);
    TEST_ASSERT_EQUAL_INT(5000, meshcom_settings.node_pingtime);
    TEST_ASSERT_EQUAL_INT(100, meshcom_settings.node_pingmax);

    TEST_ASSERT_TRUE(prodLockNormalise(meshcom_settings, false, true) > 0);
    TEST_ASSERT_EQUAL_INT(120, meshcom_settings.node_parm_time);
    TEST_ASSERT_EQUAL_INT(0, meshcom_settings.node_pingtime);   /* production: no ping call -> 0 */
    TEST_ASSERT_EQUAL_INT(5, meshcom_settings.node_pingmax);
    TEST_ASSERT_EQUAL_INT(0, prodLockNormalise(meshcom_settings, false, true));   /* idempotent */

    /* the import path calls the normaliser before it persists */
    const std::string web = read_file("src/web_functions/web_config.cpp"); /* 9g: moved out of web_functions.cpp */
    const size_t up = web.find("void sub_config_upload(");
    TEST_ASSERT_TRUE(up != std::string::npos);
    const size_t imp = web.find("configImportJson(", up);
    const size_t norm = web.find("prodLockNormalise(", imp);
    const size_t save = web.find("save_settings();", imp);
    TEST_ASSERT_TRUE_MESSAGE(norm != std::string::npos && save != std::string::npos && norm < save,
                             "sub_config_upload must run prodLockNormalise between the import and save_settings");
}

/* D1: an imported node_autoupd of 0 (export of an older firmware, "off") is still inside the schema
 * range 0..2 (it doubles as the nRF52 load clamp) and imports as 0; on ESP32 the next boot maps it to
 * notify in sanitize_loaded_settings() (test_esp32_flash_lifecycle). */
static void test_import_autoupd_zero_is_accepted(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\nnode_autoupd=0\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\",\"node_autoupd\":\"0\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    wipe_settings();
    meshcom_settings.node_autoupd = 2;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
    TEST_ASSERT_EQUAL_STRING("TEST-1", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_INT(0, meshcom_settings.node_autoupd);
}

/* An imported node_autoupd of 2 passes the schema (0..2) and ends at 1 after prodLockNormalise, the call
 * sub_config_upload() makes between configImportJson() and save_settings(). */
static void test_import_autoupd_two_is_normalised_to_one(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\nnode_autoupd=2\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\",\"node_autoupd\":\"2\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
    TEST_ASSERT_EQUAL_INT(2, meshcom_settings.node_autoupd);
    TEST_ASSERT_TRUE(prodLockNormalise(meshcom_settings, true, true) > 0);
    TEST_ASSERT_EQUAL_INT(1, meshcom_settings.node_autoupd);
}

/* WIFI-TXP-02: a backup from before #1355 holds node_wifip 60 (quarter dBm). The import still takes it (schema
 * 0..100, refusing it would refuse the whole file), and sub_config_upload() maps it to dBm before it is saved. */
static void test_import_legacy_wifi_power_is_sanitized_before_save(void)
{
    char fw[24];
    snprintf(fw, sizeof(fw), "%s%s", SOURCE_VERSION, SOURCE_VERSION_SUB);

    char head[128];
    snprintf(head, sizeof(head), "MC-CFG-1\nlayout=%d\nfw=%s\nhw=%d\n",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE);
    std::string canonical = head;
    canonical += "node_call=TEST-1\nnode_wifip=60\n";

    char crc[16];
    snprintf(crc, sizeof(crc), "%08x",
             (unsigned int)crc32_buf(canonical.data(), canonical.size()));

    char doc[512];
    snprintf(doc, sizeof(doc),
             "{\"meshcom_config\":{\"layout\":%d,\"fw\":\"%s\",\"hw\":%d,"
             "\"settings\":{\"node_call\":\"TEST-1\",\"node_wifip\":\"60\"},"
             "\"crc32\":\"%s\"}}",
             (int)FLASH_STRUCT_VERSION, fw, BOARD_HARDWARE, crc);

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(std::string(doc)));
    TEST_ASSERT_EQUAL_INT(60, meshcom_settings.node_wifi_power);   /* accepted as stored */
    TEST_ASSERT_TRUE(sanitize_wifi_power(meshcom_settings.node_wifi_power, nullptr));
    TEST_ASSERT_EQUAL_INT(15, meshcom_settings.node_wifi_power);

    /* the upload path runs the sanitizer between the import and save_settings */
    const std::string web = read_file("src/web_functions/web_config.cpp");
    const size_t up = web.find("void sub_config_upload(");
    TEST_ASSERT_TRUE(up != std::string::npos);
    const size_t imp = web.find("configImportJson(", up);
    const size_t san = web.find("sanitize_wifi_power(meshcom_settings.node_wifi_power", imp);
    const size_t save = web.find("save_settings();", imp);
    TEST_ASSERT_TRUE_MESSAGE(san != std::string::npos && save != std::string::npos && san < save,
                             "sub_config_upload must run sanitize_wifi_power between the import and save_settings");
}

/* TXP-MIN-01: a backup with a TX power of -9..0 dBm, which could be set until 12/2026, still restores, as the lowest value; on a board
 * with an SX127x 18 and 19 restore as 17, 20 stays. This env has the limits of the T-Beam. */
static void test_import_older_tx_power_is_mapped(void)
{
    const int vals[][2] = {{-9, 2}, {0, 2}, {1, 2}, {5, 5}, {17, 17}, {18, 17}, {19, 17}, {20, 20}, {22, 20}, {23, 99}, {-10, 99}, {2000000000, 99}};
    for (const auto &v : vals)
    {
        fill_settings();
        meshcom_settings.node_power = v[0];
        const std::string doc = do_export();
        wipe_settings();
        meshcom_settings.node_power = 99;
        const int rc = do_import(doc);
        TEST_ASSERT_EQUAL_INT(v[1] == 99 ? CFG_IMP_EVALUE : CFG_IMP_OK, rc);
        TEST_ASSERT_EQUAL_INT(v[1], meshcom_settings.node_power);
    }
}

/* POSFRAME-BUILDER: node_posvals must be "", "-" or known letters without duplicates; an unknown letter is refused
 * (error names the key) and nothing is written. The CRC is valid (exported from the bad value). */
static void test_node_posvals_import_validation(void)
{
    const char *bad[] = {"ZZ", "PP", "P-", "p", "PHTOFQGCUISDP"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        fill_settings();
        snprintf(meshcom_settings.node_posvals, sizeof(meshcom_settings.node_posvals), "%s", bad[i]);
        std::string doc = do_export();

        wipe_settings();
        snprintf(meshcom_settings.node_posvals, sizeof(meshcom_settings.node_posvals), "PH");
        s_meshcom_settings before;
        memcpy(&before, &meshcom_settings, sizeof(before));

        TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_EVALUE, do_import(doc), bad[i]);
        TEST_ASSERT_NOT_NULL(strstr(g_err, "node_posvals"));
        TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
    }

    const char *good[] = {"PHTO", "-", "", "PHTOFQGCUISD"};
    for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); i++)
    {
        fill_settings();
        snprintf(meshcom_settings.node_posvals, sizeof(meshcom_settings.node_posvals), "%s", good[i]);
        std::string doc = do_export();
        wipe_settings();
        snprintf(meshcom_settings.node_posvals, sizeof(meshcom_settings.node_posvals), "XX");
        TEST_ASSERT_EQUAL_INT_MESSAGE(CFG_IMP_OK, do_import(doc), good[i]);
        TEST_ASSERT_EQUAL_STRING(good[i], meshcom_settings.node_posvals);
    }
}

/* Zu langer String fuer sein Zielfeld: dieselbe Abweisung, kein Ueberlauf. */
static void test_oversized_string_is_refused(void)
{
    fill_settings();
    std::string doc = do_export();
    std::string bad = replace_once(doc, "\"node_call\":\"DK5EN-93\"",
                                        "\"node_call\":\"DK5EN-93-MUCH-TOO-LONG\"");

    wipe_settings();
    s_meshcom_settings before;
    memcpy(&before, &meshcom_settings, sizeof(before));

    TEST_ASSERT_EQUAL_INT(CFG_IMP_EVALUE, do_import(bad));
    TEST_ASSERT_EQUAL_MEMORY(&before, &meshcom_settings, sizeof(before));
}

/* TX-Power-Sentinel -20 ("noch nichts gespeichert") liegt ausserhalb des
 * TX_POWER_MIN..MAX-Fensters mancher Boards und muss trotzdem durchgehen --
 * sonst kann ein fabrikfrischer Knoten seinen eigenen Export nicht lesen. */
static void test_power_sentinel_is_accepted(void)
{
    fill_settings();
    meshcom_settings.node_power = -20;
    std::string doc = do_export();

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_INT(-20, meshcom_settings.node_power);
}

static void test_empty_and_oversized_input_is_refused(void)
{
    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_EARG, configImportJson(NULL, 0, g_err, sizeof(g_err)));

    std::string huge(CONFIG_JSON_MAX + 1, 'x');
    TEST_ASSERT_EQUAL_INT(CFG_IMP_EARG, do_import(huge));
}

/* Ein zu kleiner Puffer liefert 0 und einen leeren String, statt zu schreiben,
 * was gerade noch passte. */
static void test_export_into_small_buffer_fails_cleanly(void)
{
    fill_settings();

    char small[64];
    memset(small, 'A', sizeof(small));
    TEST_ASSERT_TRUE(configExportJson(small, sizeof(small)) == 0);
    TEST_ASSERT_EQUAL_STRING("", small);
}

/* CMD-06 (H-2): an old backup may hold a bad address. The file is still taken; only a
 * bad IP field is cleared, and named. "none" and host names elsewhere stay. */
static void test_import_bad_ipv4_is_cleared_rest_applied(void)
{
    fill_settings();
    snprintf(meshcom_settings.node_ownip, sizeof(meshcom_settings.node_ownip), "192.168.1.500");
    snprintf(meshcom_settings.node_owngw, sizeof(meshcom_settings.node_owngw), "none");
    snprintf(meshcom_settings.node_ownms, sizeof(meshcom_settings.node_ownms), " 255.255.255.0 ");
    snprintf(meshcom_settings.node_owndns, sizeof(meshcom_settings.node_owndns), "dns.local");
    snprintf(meshcom_settings.node_ownntp, sizeof(meshcom_settings.node_ownntp), "pool.ntp.org");
    std::string doc = do_export();

    wipe_settings();
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_STRING("", meshcom_settings.node_ownip);
    TEST_ASSERT_EQUAL_STRING("none", meshcom_settings.node_owngw);
    TEST_ASSERT_EQUAL_STRING("255.255.255.0", meshcom_settings.node_ownms);
    TEST_ASSERT_EQUAL_STRING("", meshcom_settings.node_owndns);
    TEST_ASSERT_EQUAL_STRING("pool.ntp.org", meshcom_settings.node_ownntp);
    TEST_ASSERT_EQUAL_STRING("DK5EN-93", meshcom_settings.node_call);
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_ownip"));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_owndns"));
    TEST_ASSERT_NULL(strstr(g_err, "node_owngw"));
}

/* CMD-10 (H-2): a stored nan/inf must not refuse the whole backup; that field keeps
 * the node's value and is named. */
static void test_import_non_finite_is_skipped_rest_applied(void)
{
    fill_settings();
    meshcom_settings.node_analog_faktor = NAN;
    meshcom_settings.node_analog_alpha = INFINITY;
    meshcom_settings.node_lat = NAN;
    std::string doc = do_export();

    wipe_settings();
    meshcom_settings.node_analog_faktor = 4.25f;
    meshcom_settings.node_analog_alpha = NAN;
    TEST_ASSERT_EQUAL_INT(CFG_IMP_OK, do_import(doc));
    TEST_ASSERT_EQUAL_FLOAT(4.25f, meshcom_settings.node_analog_faktor);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_analog_alpha);
    TEST_ASSERT_TRUE(meshcom_settings.node_lat == 0.0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-93", meshcom_settings.node_call);
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_afakt"));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "node_lat"));
}

/* WEB-01: the file's checksum text reaches the error page only when it is a checksum. */
static void test_crc_error_does_not_echo_foreign_text(void)
{
    fill_settings();
    std::string doc = do_export();
    const size_t a = doc.find("\"crc32\":\"") + 9;
    TEST_ASSERT_TRUE(a != std::string::npos + 9);

    std::string bad = doc;
    bad.replace(a, 8, "<img src=x onerror=alert(1)>");
    TEST_ASSERT_EQUAL_INT(CFG_IMP_ECRC, do_import(bad));
    TEST_ASSERT_NULL(strchr(g_err, '<'));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "not a checksum"));

    bad = doc;
    bad.replace(a, 8, "0123abCD");
    TEST_ASSERT_EQUAL_INT(CFG_IMP_ECRC, do_import(bad));
    TEST_ASSERT_NOT_NULL(strstr(g_err, "0123abCD"));
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();

    RUN_TEST(test_crc32_check_value);
    RUN_TEST(test_import_bad_ipv4_is_cleared_rest_applied);
    RUN_TEST(test_import_non_finite_is_skipped_rest_applied);
    RUN_TEST(test_crc_error_does_not_echo_foreign_text);
    RUN_TEST(test_roundtrip_restores_every_field);
    RUN_TEST(test_reexport_is_identical);
    RUN_TEST(test_crc_survives_reformatting);
    RUN_TEST(test_canonical_form_is_as_documented);
    RUN_TEST(test_import_without_node_tz_keeps_current_value);
    RUN_TEST(test_node_tz_empty_and_length_limit);
    RUN_TEST(test_node_tz_invalid_is_refused);
    RUN_TEST(test_crc_mismatch_is_refused);
    RUN_TEST(test_layout_mismatch_is_refused);
    RUN_TEST(test_truncated_json_is_refused);
    RUN_TEST(test_unknown_key_is_ignored_and_counted);
    RUN_TEST(test_out_of_range_value_is_refused);
    RUN_TEST(test_ethmtu_out_of_range_is_refused);
    RUN_TEST(test_honly_mode_range);
    RUN_TEST(test_stor_out_of_range_is_refused);
    RUN_TEST(test_dht_type_is_not_part_of_the_json_config);
    RUN_TEST(test_import_without_node_stor_keeps_current_value);
    RUN_TEST(test_inatx_relaynoise_exported_and_defaults);
    RUN_TEST(test_import_without_inatx_relaynoise_keeps_true);
    RUN_TEST(test_import_inatx_relaynoise_false_applies);
    RUN_TEST(test_pospre_export_import_and_range);
    RUN_TEST(test_rm_out_of_range_is_refused);
    RUN_TEST(test_import_without_node_rm_keeps_current_value);
    RUN_TEST(test_rmstrict_out_of_range_is_refused);
    RUN_TEST(test_import_without_node_rmstrict_keeps_current_value);
    RUN_TEST(test_autoupd_updchan_out_of_range_is_refused);
    RUN_TEST(test_import_without_autoupd_updchan_keeps_current_values);
    RUN_TEST(test_import_autoupd_zero_is_accepted);
    RUN_TEST(test_import_autoupd_two_is_normalised_to_one);
    RUN_TEST(test_import_legacy_wifi_power_is_sanitized_before_save);
    RUN_TEST(test_prod_lock_import_ranges);
    RUN_TEST(test_applink_bit_survives_normalise_and_config_roundtrip);
    RUN_TEST(test_applink_bit_not_cleared_by_toggle_rows);
    RUN_TEST(test_applink_stale_gpsdebug_bit_is_off);
    RUN_TEST(test_prod_lock_import_old_values_are_repaired);
    RUN_TEST(test_oversized_string_is_refused);
    RUN_TEST(test_node_posvals_import_validation);
    RUN_TEST(test_power_sentinel_is_accepted);
    RUN_TEST(test_import_older_tx_power_is_mapped);
    RUN_TEST(test_empty_and_oversized_input_is_refused);
    RUN_TEST(test_export_into_small_buffer_fails_cleanly);

    return UNITY_END();
}
