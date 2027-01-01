// TELE-WEB-01 -- src/telemetry_parm.h: validation of --parm / --unit / --values.
#include <unity.h>
#include <string>
#include <set>
#include <vector>
#include "telemetry_parm.h"
#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

static bool label(const char *s, const char **why = nullptr)
{
    const char *w = nullptr;
    bool ok = telLabelListOk(s, &w);
    if (why) *why = w;
    return ok;
}

void test_label_valid(void)
{
    TEST_ASSERT_TRUE(label("Temp,Hum,Press"));
    TEST_ASSERT_TRUE(label("a"));
    TEST_ASSERT_TRUE(label("none"));
    TEST_ASSERT_TRUE(label("a,b,c,d,e"));
    TEST_ASSERT_TRUE(label("\xC2\xB0" "C,%,hPa"));  // degC in UTF-8
    TEST_ASSERT_TRUE(label("a:b,c}d"));              // : and } are fine (not APRS message text)
}

// PARM / UNIT: 5 analogue + 8 bit labels = 13 items; VALUES stays at 5.
void test_label_item_count(void)
{
    TEST_ASSERT_EQUAL_INT(13, TEL_LABEL_MAX_ITEMS);
    TEST_ASSERT_EQUAL_INT(5, TEL_LIST_MAX_ITEMS);
    TEST_ASSERT_TRUE(label("a,b,c,d,e,f"));
    TEST_ASSERT_TRUE(label("a,b,c,d,e,f,g,h,i,j,k,l,m"));      // 13
    const char *why = nullptr;
    TEST_ASSERT_FALSE(label("a,b,c,d,e,f,g,h,i,j,k,l,m,n", &why));   // 14
    TEST_ASSERT_NOT_NULL(why);
}

void test_label_length(void)
{
    std::string s49(49, 'x'), s50(50, 'x');
    TEST_ASSERT_TRUE(label(s49.c_str()));
    const char *why = nullptr;
    TEST_ASSERT_FALSE(label(s50.c_str(), &why));
    TEST_ASSERT_NOT_NULL(why);
}

void test_label_empty_items(void)
{
    TEST_ASSERT_FALSE(label(""));
    TEST_ASSERT_FALSE(label(nullptr));
    TEST_ASSERT_FALSE(label("a,,b"));
    TEST_ASSERT_FALSE(label(",a"));
    TEST_ASSERT_FALSE(label("a,"));
    TEST_ASSERT_FALSE(label(","));
}

void test_label_forbidden_bytes(void)
{
    TEST_ASSERT_FALSE(label("a{b"));
    TEST_ASSERT_FALSE(label("a|b"));
    TEST_ASSERT_FALSE(label("a~b"));
    TEST_ASSERT_TRUE(label("a:b"));
    TEST_ASSERT_TRUE(label("a}b"));
    TEST_ASSERT_FALSE(label("a\x01" "b"));
    TEST_ASSERT_FALSE(label("a\x7F" "b"));
    TEST_ASSERT_FALSE(label("a\nb"));
}

void test_label_null_why(void)
{
    TEST_ASSERT_FALSE(telLabelListOk("a|b", nullptr));
    TEST_ASSERT_TRUE(telLabelListOk("a", nullptr));
}

void test_values_valid(void)
{
    const char *why = nullptr;
    TEST_ASSERT_TRUE(telValuesListOk("none", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("temp", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("temp,hum,press", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("press,hum,temp,onewire,gasres", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("co2,batt,proz,vbus,vcurrent", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("qnh", false, &why));
}

void test_values_spaces(void)
{
    const char *why = nullptr;
    TEST_ASSERT_TRUE(telValuesListOk("temp, hum , press", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("temp, ,press", false, &why));   // blank = empty slot
    TEST_ASSERT_FALSE(telValuesListOk("te mp", false, &why));
}

void test_values_count_and_length(void)
{
    const char *why = nullptr;
    TEST_ASSERT_TRUE(telValuesListOk("temp,hum,press,qnh,batt", false, &why));
    TEST_ASSERT_FALSE(telValuesListOk("temp,hum,press,qnh,batt,co2", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("temp,,hum", false, &why));      // gap = empty analogue slot
    TEST_ASSERT_TRUE(telValuesListOk(",temp", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("temp,", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk(",,,,temp", false, &why));       // 5 positions
    TEST_ASSERT_FALSE(telValuesListOk(",,,,,temp", false, &why));     // 6 positions
    TEST_ASSERT_EQUAL_STRING("more than 5 slots", why);
    TEST_ASSERT_FALSE(telValuesListOk(",", false, &why));             // no keyword at all
    TEST_ASSERT_FALSE(telValuesListOk(", ,,", false, &why));
    TEST_ASSERT_FALSE(telValuesListOk("", false, &why));
    std::string s50 = "temp" + std::string(46, ' ');   // 50 bytes, valid keyword padded with spaces
    TEST_ASSERT_EQUAL(50, (int)s50.size());
    TEST_ASSERT_FALSE(telValuesListOk(s50.c_str(), false, &why));
    std::string s49 = "temp" + std::string(45, ' ');
    TEST_ASSERT_TRUE(telValuesListOk(s49.c_str(), false, &why));
}

void test_values_unknown_and_wx(void)
{
    const char *why = nullptr;
    TEST_ASSERT_FALSE(telValuesListOk("temp,bogus", false, &why));
    TEST_ASSERT_EQUAL_STRING("unknown keyword", why);
    TEST_ASSERT_FALSE(telValuesListOk("TEMP", false, &why));
    TEST_ASSERT_FALSE(telValuesListOk("tempx", false, &why));
    TEST_ASSERT_FALSE(telValuesListOk("uvindex", false, &why));
    // wind and rain can come from outside (UDP), so every build offers them (nRF52 included)
    TEST_ASSERT_TRUE(telValuesListOk("wind,gust,wdir,rain1h,rain24h", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("uvindex,wind,gust", true, &why));
    TEST_ASSERT_TRUE(telValueKeywordKnown("uvindex", 7, true));
    TEST_ASSERT_FALSE(telValueKeywordKnown("uvindex", 7, false));
    TEST_ASSERT_FALSE(telValueKeywordKnown("windy", 4 + 1, true));
    TEST_ASSERT_FALSE(telValueKeywordKnown("temp", 0, true));
}

// This env does not compile the command code: pin the handler source.
// Each of --parm / --unit / --values must validate the raw argument and refuse (cmdRefuse + return)
// BEFORE the snprintf into the stored setting and before save_settings(). Before TELE-WEB-01 --unit
// and --values stored anything (6 items, unknown keywords) and every command cut silently at 49 bytes.
static void check_handler(const char *name, const char *validator, const char *store)
{
    const std::string body = command_handler(name);
    const size_t v = body.find(validator);
    const size_t r = body.find("cmdRefuse(");
    const size_t ret = body.find("return CMD_DONE;");
    const size_t st = body.find(store);
    const size_t sv = body.find("save_settings()");
    TEST_ASSERT_TRUE_MESSAGE(v != std::string::npos, (std::string(name) + ": no validator").c_str());
    TEST_ASSERT_TRUE_MESSAGE(r != std::string::npos && ret != std::string::npos, (std::string(name) + ": no refusal").c_str());
    TEST_ASSERT_TRUE_MESSAGE(st != std::string::npos && sv != std::string::npos, (std::string(name) + ": no store/save").c_str());
    TEST_ASSERT_TRUE_MESSAGE(v < r && r < ret && ret < st && st < sv, (std::string(name) + ": refusal is not before the store").c_str());
    for (const char *cut : {"ctx.msg[57]=0x00", "ctx.msg[57] = 0x00", "ctx.msg[59]=0x00", "ctx.msg[59] = 0x00"})
        TEST_ASSERT_TRUE_MESSAGE(body.find(cut) == std::string::npos, (std::string(name) + ": still cuts the argument silently").c_str());
}

void test_setters_refuse_before_store(void)
{
    check_handler("parm ", "telLabelListOk(ctx.msg+7", "meshcom_settings.node_parm, sizeof");
    check_handler("unit ", "telLabelListOk(ctx.msg+7", "meshcom_settings.node_unit, sizeof");
    check_handler("values ", "telValuesListOk(ctx.msg+9", "meshcom_settings.node_values, sizeof");
}

// The web selects offer exactly the keywords the setter accepts (one list, TEL_VALUE_KEYWORDS).
void test_keyword_list_counts(void)
{
    TEST_ASSERT_EQUAL_UINT(16, telValueKeywordCount(false));
    TEST_ASSERT_EQUAL_UINT(17, telValueKeywordCount(true));
    for (size_t i = 0; i < telValueKeywordCount(true); i++)
        TEST_ASSERT_TRUE(telValueKeywordKnown(TEL_VALUE_KEYWORDS[i], strlen(TEL_VALUE_KEYWORDS[i]), true));
    // WEB-UI-02: the card prints one chip per TEL_KEYWORD_INFO row (kept in step with TEL_VALUE_KEYWORDS by test_defaults_table_complete)
    const std::string web = repo_slurp("src/web_functions/web_functions.cpp") + repo_slurp("src/web_functions/web_page_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("static const char *const telKeys[]") == std::string::npos, "web keeps a second keyword list");
    TEST_ASSERT_TRUE_MESSAGE(web.find("sizeof(TEL_KEYWORD_INFO) / sizeof(TEL_KEYWORD_INFO[0])") != std::string::npos, "web chips do not come from TEL_KEYWORD_INFO");
    TEST_ASSERT_TRUE_MESSAGE(web.find("class=\\\"telchip\\\" data-kw=\\\"%s\\\"") != std::string::npos, "web does not print the telchip pool");
}

// One slot helper for the web preselect: a gap, an out-of-range index, "none", "" and "T:..." give "".
void test_values_slot(void)
{
    char o[50];
    TEST_ASSERT_TRUE(telValuesSlot("temp,,hum", 0, o, sizeof(o)));
    TEST_ASSERT_EQUAL_STRING("temp", o);
    telValuesSlot("temp,,hum", 1, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot("temp,,hum", 2, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("hum", o);
    telValuesSlot("temp,,hum", 3, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot("temp, hum ,press", 1, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("hum", o);
    telValuesSlot(",temp", 0, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot(",temp", 1, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("temp", o);
    telValuesSlot("none", 0, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot("", 0, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot("T:30.1,22.7", 0, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot(NULL, 0, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    telValuesSlot("temp", -1, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("", o);
    char small[4];                                   // cut to fit, always terminated
    telValuesSlot("onewire", 0, small, sizeof(small));
    TEST_ASSERT_EQUAL_STRING("one", small);
    TEST_ASSERT_FALSE(telValuesSlot("temp", 0, NULL, 4));
    TEST_ASSERT_FALSE(telValuesSlot("temp", 0, o, 0));
}

// Every keyword sendTelemetry() resolves (strValue == "kw") is in TEL_VALUE_KEYWORDS and vice versa;
// the ones inside the wx #if block are exactly the last TEL_VALUE_KEYWORDS_WX entries.
static std::vector<std::string> keywords_in(const std::string &src, size_t from, size_t to)
{
    std::vector<std::string> out;
    const std::string pat = "strValue == \"";
    for (size_t at = src.find(pat, from); at != std::string::npos && at < to; at = src.find(pat, at + pat.size()))
    {
        const size_t b = at + pat.size();
        out.push_back(src.substr(b, src.find('"', b) - b));
    }
    return out;
}

void test_keywords_match_consumer(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("static bool telemetryBuildFrame(int ID, bool dryRun");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const size_t end = src.find("\nvoid ", fn + 10);
    TEST_ASSERT_TRUE(end != std::string::npos);

    const std::vector<std::string> all = keywords_in(src, fn, end);
    std::set<std::string> consumer(all.begin(), all.end());
    std::set<std::string> header;
    for (size_t i = 0; i < telValueKeywordCount(true); i++) header.insert(TEL_VALUE_KEYWORDS[i]);
    TEST_ASSERT_EQUAL_UINT(header.size(), (size_t)telValueKeywordCount(true));   // no duplicates
    TEST_ASSERT_TRUE_MESSAGE(consumer == header, "TEL_VALUE_KEYWORDS and the strValue == \"..\" chain differ");

    const size_t wx = src.find("#if defined(ENABLE_LTR390) || defined(ENABLE_WIND)", src.find("strValue == \"qnh\"", fn));
    TEST_ASSERT_TRUE(wx != std::string::npos && wx < end);
    const size_t wxEnd = src.find("#endif", wx);
    TEST_ASSERT_TRUE(wxEnd != std::string::npos);
    const std::vector<std::string> wxKw = keywords_in(src, wx, wxEnd);
    TEST_ASSERT_EQUAL_UINT(TEL_VALUE_KEYWORDS_WX, wxKw.size());
    const size_t total = telValueKeywordCount(true);
    for (size_t i = 0; i < wxKw.size(); i++)
        TEST_ASSERT_EQUAL_STRING(TEL_VALUE_KEYWORDS[total - TEL_VALUE_KEYWORDS_WX + i], wxKw[i].c_str());
    // and none of the non-wx keywords sits inside the wx block
    for (size_t i = 0; i < total - TEL_VALUE_KEYWORDS_WX; i++)
        for (const std::string &k : wxKw) TEST_ASSERT_TRUE(k != TEL_VALUE_KEYWORDS[i]);
}

// SOFTSER bug: the app's unit/values live in softserTeleUnit / softserTeleValues; the T: wipe in
// sendTelemetry must never touch the operator's meshcom_settings.node_unit / node_values.
void test_softser_wipe_spares_operator_settings(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("static bool telemetryBuildFrame(int ID, bool dryRun");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const size_t end = src.find("\nvoid ", fn + 10);
    const std::string body = src.substr(fn, end - fn);
    TEST_ASSERT_TRUE_MESSAGE(body.find("memset(meshcom_settings.node_unit") == std::string::npos, "sendTelemetry wipes node_unit");
    TEST_ASSERT_TRUE_MESSAGE(body.find("memset(meshcom_settings.node_values") == std::string::npos, "sendTelemetry wipes node_values");
    TEST_ASSERT_TRUE(body.find("memset(softserTeleUnit") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("memset(softserTeleValues") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("ID == 1 && memcmp(softserTeleValues, \"T:\", 2) == 0") != std::string::npos);

    const std::string xml = repo_slurp("src/tinyxml_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(xml.find("snprintf(meshcom_settings.node_unit") == std::string::npos, "tinyxml writes node_unit");
    TEST_ASSERT_TRUE_MESSAGE(xml.find("snprintf(meshcom_settings.node_values") == std::string::npos, "tinyxml writes node_values");
}

// Web setup (TELE-WEB-02): one telemetry card, one setvalue('telemetry', 'values|parm|unit|ptime'). The page carries the stored
// lists as data attributes (the script splits them, gaps keep their position); the chips come from TEL_KEYWORD_INFO.
void test_web_values_select_contract(void)
{
    const std::string web = repo_slurp("src/web_functions/web_page_setup.cpp");
    const size_t at = web.find("id=\\\"telcard\\\"");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, "no #telcard in the setup page");
    const std::string blk = web.substr(at, 4500);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("data-values=\\\"%s\\\" data-parm=\\\"%s\\\" data-unit=\\\"%s\\\" data-ptime=\\\"%i\\\"") != std::string::npos, "telcard lacks its data attributes");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("meshcom_settings.node_values") != std::string::npos && blk.find("meshcom_settings.node_parm)") != std::string::npos &&
                             blk.find("meshcom_settings.node_unit") != std::string::npos && blk.find("meshcom_settings.node_parm_time") != std::string::npos, "telcard attributes do not come from the stored settings");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("htmlEscape(String(meshcom_settings.node_values))") != std::string::npos, "stored VALUES is not escaped");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("memcmp(meshcom_settings.node_values, \"T:\", 2)") != std::string::npos, "the SOFTSER leftover hint is gone");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("id=\\\"telpool\\\"") != std::string::npos, "no #telpool");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("TEL_KEYWORD_INFO[i]") != std::string::npos && blk.find("data-kw=") != std::string::npos, "chips are not generated from TEL_KEYWORD_INFO");
    for (const char *id : {"telrows", "telptime", "teloff", "telsave", "telprev", "telstat"})
        TEST_ASSERT_TRUE_MESSAGE(blk.find(std::string("id=\\\"") + id + "\\\"") != std::string::npos, id);
    TEST_ASSERT_TRUE(blk.find("up to 13 entries (5 values + 8 bits), VALUES: 5 slots, a gap stays an empty slot; max 49 bytes per list; sent every interval once all three are set.") != std::string::npos);
    // the five old selects are gone
    TEST_ASSERT_TRUE_MESSAGE(web.find("TEL_VALUE_KEYWORDS[k2]") == std::string::npos, "the TELE-WEB-01 select loop is back");
    TEST_ASSERT_TRUE_MESSAGE(web.find("TELE-WEB-01: APRS telemetry lists") == std::string::npos, "the TELE-WEB-01 rows are back");
    // one save path: the script sends the whole card as one setvalue('telemetry', ...)
    const std::string js = repo_slurp("src/web_functions/web/mc.js");
    const size_t jb = js.find("// TELE-JS-BEGIN"), je = js.find("// TELE-JS-END");
    TEST_ASSERT_TRUE_MESSAGE(jb != std::string::npos && je != std::string::npos && jb < je, "mc.js has no TELE-JS block");
    TEST_ASSERT_TRUE_MESSAGE(js.substr(jb, je - jb).find("setvalue('telemetry',") != std::string::npos, "TELE-JS does not save through setvalue('telemetry', ...)");
}

// POSFRAME-BUILDER 3b: the POSB-JS block of mc.js (position frame builder, same page as the telemetry card)
void test_posb_js_block(void)
{
    const std::string js = repo_slurp("src/web_functions/web/mc.js");
    const size_t jb = js.find("// POSB-JS-BEGIN"), je = js.find("// POSB-JS-END");
    TEST_ASSERT_TRUE_MESSAGE(jb != std::string::npos && je != std::string::npos && jb < je, "mc.js has no POSB-JS block");
    const std::string b = js.substr(jb, je - jb);
    TEST_ASSERT_TRUE_MESSAGE(b.find("setvalue('posframe',") != std::string::npos, "POSB-JS does not save through setvalue('posframe', ...)");
    TEST_ASSERT_TRUE_MESSAGE(b.find("Not saved: over budget by ") != std::string::npos && b.find("Remove a value first.") != std::string::npos, "POSB-JS lacks the over-budget refusal text");
    TEST_ASSERT_TRUE_MESSAGE(b.find("addEventListener('telchange'") != std::string::npos, "POSB-JS does not listen for telchange");
    for (const char *a : {"aria-label=\"Move ", "aria-label=\"Remove ", "&#8593;", "&#8595;", "&#10005;"})
        TEST_ASSERT_TRUE_MESSAGE(b.find(a) != std::string::npos, a);
    // rework: the byte math is one pure function (node test tools/tests/test_webgui_posbuilder.mjs), the node's refusal reaches #posstat
    TEST_ASSERT_TRUE_MESSAGE(b.find("function posbModel(") != std::string::npos, "POSB-JS lacks the pure posbModel()");
    TEST_ASSERT_TRUE_MESSAGE(b.find("Not saved by the node: ") != std::string::npos, "POSB-JS does not show the node's refusal in #posstat");
    TEST_ASSERT_TRUE_MESSAGE(js.find("function setvalue(param,value,refresh,done") != std::string::npos, "setvalue() has no callback for the refusal");
    const size_t tb = js.find("// TELE-JS-BEGIN"), te = js.find("// TELE-JS-END");
    TEST_ASSERT_TRUE_MESSAGE(js.substr(tb, te - tb).find("new Event('telchange')") != std::string::npos, "telR() does not dispatch telchange");
    TEST_ASSERT_TRUE_MESSAGE(js.substr(tb, te - tb).find("function telSay(t,e,id)") != std::string::npos, "telSay has no id argument");
    // posbInit runs from telInit(), which loadPage() calls (web_functions.cpp is outside this wave)
    const size_t ti = js.find("function telInit(){");
    TEST_ASSERT_TRUE_MESSAGE(ti != std::string::npos && js.find("posbInit=='function')posbInit();", ti) != std::string::npos, "telInit does not call posbInit()");
}

// Advisor pass 2: an old persisted "T:..." in node_values must not go out on the ID 0 path as empty slots.
void test_id0_ignores_leftover_softser_values(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("static bool telemetryBuildFrame(int ID, bool dryRun");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const std::string body = src.substr(fn, src.find("\nvoid ", fn + 10) - fn);
    const size_t guard = body.find("if(ID != 1 && memcmp(telValues, \"T:\", 2) == 0)");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos, "ID 0 does not treat a leftover T: VALUES as unset");
    const size_t ret = body.find("return false;", guard);
    const size_t frame = body.find("PARM.%s");
    TEST_ASSERT_TRUE_MESSAGE(ret != std::string::npos && frame != std::string::npos && ret < frame, "leftover T: guard does not return before the first frame");
}

// ---- TELE-WEB-02: telApplyAll ----
struct Out { char v[50], p[50], u[50]; int pt; };
static Out fresh(void)
{
    Out o; memset(&o, 0, sizeof(o));
    strcpy(o.v, "OLDV"); strcpy(o.p, "OLDP"); strcpy(o.u, "OLDU"); o.pt = 77;
    return o;
}
static bool apply(const char *in, Out *o, const char **why = nullptr)
{
    const char *w = nullptr;
    bool ok = telApplyAllEx(in, true, o->v, o->p, o->u, &o->pt, &w);
    if (why) *why = w;
    return ok;
}
static void refused(const char *in, const char *reason)
{
    Out o = fresh();
    const char *why = nullptr;
    TEST_ASSERT_FALSE_MESSAGE(apply(in, &o, &why), in);
    TEST_ASSERT_NOT_NULL(why);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(reason, why, in);
    TEST_ASSERT_EQUAL_STRING("OLDV", o.v);   // nothing written on refusal
    TEST_ASSERT_EQUAL_STRING("OLDP", o.p);
    TEST_ASSERT_EQUAL_STRING("OLDU", o.u);
    TEST_ASSERT_EQUAL_INT(77, o.pt);
}

void test_apply_valid(void)
{
    Out o = fresh();
    TEST_ASSERT_TRUE(apply("temp,hum|Temp,Hum|degC,%|15", &o));
    TEST_ASSERT_EQUAL_STRING("temp,hum", o.v);
    TEST_ASSERT_EQUAL_STRING("Temp,Hum", o.p);
    TEST_ASSERT_EQUAL_STRING("degC,%", o.u);
    TEST_ASSERT_EQUAL_INT(15, o.pt);
    TEST_ASSERT_TRUE(apply("temp|Temp|degC|5", &o));
    TEST_ASSERT_EQUAL_INT(5, o.pt);
    TEST_ASSERT_TRUE(apply("temp|Temp|degC|120", &o));
    TEST_ASSERT_EQUAL_INT(120, o.pt);
    TEST_ASSERT_TRUE(apply("temp|Temp,Hum|degC|15", &o) == false);   // more PARM positions than slots
}

void test_apply_refusals(void)
{
    refused("", "empty");
    refused("temp|Temp|degC", "expected values|parm|unit|ptime");
    refused("temp|Temp|degC|15|x", "expected values|parm|unit|ptime");
    refused("bogus|Temp|degC|15", "unknown keyword");
    refused("temp,hum,press,qnh,batt,co2|a|b|15", "more than 5 slots");
    refused("temp||degC|15", "empty, use none to clear");
    refused("temp|Temp|degC|", "interval must be 5 to 120");
    refused("temp|Tem~p|degC|15", "contains | ~ or {");
    refused("temp|Temp|de{gC|15", "contains | ~ or {");
    refused("temp|Temp,Hum|degC|15", "more positions than values");
    refused("temp,hum|Temp,Hum|degC,%,x|15", "more positions than values");
    refused("temp,hum|Temp,|degC,%|15", "empty label under a used value");
    refused("temp|Temp|degC|abc", "interval must be 5 to 120");
    refused("temp|Temp|degC|1x", "interval must be 5 to 120");
    // PARM that is a list of gaps only
    refused(",temp|,|a,b|15", "empty label under a used value");
}

void test_apply_ptime_bounds(void)
{
    refused("temp|Temp|degC|4", "interval must be 5 to 120");
    refused("temp|Temp|degC|121", "interval must be 5 to 120");
    refused("temp|Temp|degC|0", "interval must be 5 to 120");
    refused("temp|Temp|degC|-5", "interval must be 5 to 120");
    refused("temp|Temp|degC|1000", "interval must be 5 to 120");
}

void test_apply_gap_and_none(void)
{
    Out o = fresh();
    TEST_ASSERT_TRUE(apply("temp,,press|Temp,,Press|degC,,hPa|20", &o));
    TEST_ASSERT_EQUAL_STRING("temp,,press", o.v);
    TEST_ASSERT_EQUAL_STRING("Temp,,Press", o.p);
    TEST_ASSERT_EQUAL_STRING("degC,,hPa", o.u);
    TEST_ASSERT_EQUAL_INT(20, o.pt);
    // fewer label positions than slots is fine; a trailing gap too
    TEST_ASSERT_TRUE(apply("temp,,press|Temp|degC|20", &o));
    TEST_ASSERT_TRUE(apply("temp,,|Temp,,|degC,,|20", &o));
    // gap in values, label present at that gap: still valid text
    TEST_ASSERT_TRUE(apply("temp,,press|Temp,x,Press|degC,y,hPa|20", &o));

    o = fresh();
    TEST_ASSERT_TRUE(apply("none|ignored|ignored|30", &o));
    TEST_ASSERT_EQUAL_STRING("none", o.v);
    TEST_ASSERT_EQUAL_STRING("none", o.p);
    TEST_ASSERT_EQUAL_STRING("none", o.u);
    TEST_ASSERT_EQUAL_INT(30, o.pt);
    o = fresh();
    TEST_ASSERT_TRUE(apply("none|none|none|15", &o));
    // PARM "none" under real values stays valid
    TEST_ASSERT_TRUE(apply("temp|none|none|15", &o));
    TEST_ASSERT_EQUAL_STRING("none", o.p);
    // a bad interval refuses even for none
    refused("none|none|none|3", "interval must be 5 to 120");
}

void test_apply_wx_by_build(void)
{
    char v[50], p[50], u[50]; int pt = 0; const char *why = nullptr;
    TEST_ASSERT_FALSE(telApplyAllEx("uvindex|UV|idx|15", false, v, p, u, &pt, &why));
    TEST_ASSERT_EQUAL_STRING("unknown keyword", why);
    TEST_ASSERT_TRUE(telApplyAllEx("uvindex|UV|idx|15", true, v, p, u, &pt, &why));
    TEST_ASSERT_TRUE(telApplyAllEx("wind|Wind|km/h|15", false, v, p, u, &pt, &why));
    // the build-selecting wrapper compiles and agrees on a non-wx list (no ENABLE_* in the host env)
    TEST_ASSERT_TRUE(telApplyAll("temp|Temp|degC|15", v, p, u, &pt, nullptr));
}

void test_apply_max_bytes(void)
{
    // 49 bytes of labels fit, 50 do not
    std::string l49 = "aaaaaaa,bbbbbbb,ccccccc,ddddddd,eeeeeee";   // 39
    Out o = fresh();
    std::string in = "temp,hum,press,qnh,batt|" + l49 + "|" + l49 + "|15";
    TEST_ASSERT_TRUE(apply(in.c_str(), &o));
    std::string too = "temp|" + std::string(50, 'a') + "|x|15";
    refused(too.c_str(), "longer than 49 bytes");
}

void test_defaults_table_complete(void)
{
    const size_t n = sizeof(TEL_VALUE_KEYWORDS) / sizeof(TEL_VALUE_KEYWORDS[0]);
    TEST_ASSERT_EQUAL_UINT(n, sizeof(TEL_KEYWORD_INFO) / sizeof(TEL_KEYWORD_INFO[0]));
    for (size_t i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_STRING(TEL_VALUE_KEYWORDS[i], TEL_KEYWORD_INFO[i].kw);
        TEST_ASSERT_TRUE(strlen(TEL_KEYWORD_INFO[i].label) >= 1 && strlen(TEL_KEYWORD_INFO[i].label) <= 7);
        TEST_ASSERT_TRUE(strlen(TEL_KEYWORD_INFO[i].unit) >= 1 && strlen(TEL_KEYWORD_INFO[i].unit) <= 7);
        // the defaults themselves pass the validator
        const char *why = nullptr;
        TEST_ASSERT_TRUE(telLabelListOk(TEL_KEYWORD_INFO[i].label, &why));
        TEST_ASSERT_TRUE(telLabelListOk(TEL_KEYWORD_INFO[i].unit, &why));
    }
    // spot checks against the spec table (concept section 3)
    for (size_t i = 0; i < n; i++)
    {
        const TelKeywordInfo &k = TEL_KEYWORD_INFO[i];
        if (!strcmp(k.kw, "onewire")) { TEST_ASSERT_EQUAL_STRING("TempOut", k.label); TEST_ASSERT_EQUAL_INT(TEL_SENS_ONEWIRE, k.sensor); }
        if (!strcmp(k.kw, "gasres"))  { TEST_ASSERT_EQUAL_STRING("kOhm", k.unit); TEST_ASSERT_EQUAL_INT(TEL_SENS_BME680, k.sensor); }
        if (!strcmp(k.kw, "co2"))     TEST_ASSERT_EQUAL_INT(TEL_SENS_MCU811, k.sensor);
        if (!strcmp(k.kw, "vbus"))    TEST_ASSERT_EQUAL_INT(TEL_SENS_INA226, k.sensor);
        if (!strcmp(k.kw, "vcurrent")) { TEST_ASSERT_EQUAL_STRING("mA", k.unit); TEST_ASSERT_EQUAL_INT(TEL_SENS_INA226, k.sensor); }
        if (!strcmp(k.kw, "proz"))    TEST_ASSERT_EQUAL_STRING("%", k.unit);
    }
}

void test_web_setup_uses_telapplyall(void)
{
    const std::string src = repo_slurp("src/web_functions/web_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("paramName.equals(\"telemetry\")") != std::string::npos, "no telemetry handler");
    TEST_ASSERT_TRUE_MESSAGE(src.find("telApplyAll(") != std::string::npos, "telemetry does not use telApplyAll");
    TEST_ASSERT_TRUE_MESSAGE(src.find("telemetry_parm.h") != std::string::npos, "web_setup.cpp does not include telemetry_parm.h");
    // one save, only on success
    const size_t at = src.find("paramName.equals(\"telemetry\")");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string blk = src.substr(at, 1800);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("setupData->why") != std::string::npos, "refusal does not fill why");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("save_settings()") != std::string::npos, "telemetry does not save");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("save_settings()") == blk.rfind("save_settings()"), "more than one save_settings");
    TEST_ASSERT_TRUE(blk.find("node_parm_time") != std::string::npos);
    // the old rows stay
    TEST_ASSERT_TRUE(src.find("WSP_STR   (\"parm\"") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("WSP_INT   (\"ptime\"") != std::string::npos);
}

// ---- WEB-UI-02 R2: a web save keeps the stored MCP23017 bit labels (PARM / UNIT positions 6..13) ----
static const char *const STORED13_P = "Temp,Hum,Press,,,b1,b2,b3,b4,b5,b6,b7,b8";
static const char *const STORED13_U = "degC,%,hPa,,,i1,i2,i3,i4,i5,i6,i7,i8";

static bool applyKeep(const char *in, Out *o, const char *sp, const char *su, const char **why = nullptr)
{
    const char *w = nullptr;
    bool ok = telApplyAllEx(in, true, o->v, o->p, o->u, &o->pt, &w, sp, su);
    if (why) *why = w;
    return ok;
}

void test_keep_tail_after_three_channel_save(void)
{
    Out o = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp,hum,press|Temp,Hum,Press|degC,%,hPa|15", &o, STORED13_P, STORED13_U));
    TEST_ASSERT_EQUAL_STRING("temp,hum,press", o.v);
    TEST_ASSERT_EQUAL_STRING("Temp,Hum,Press,,,b1,b2,b3,b4,b5,b6,b7,b8", o.p);
    TEST_ASSERT_EQUAL_STRING("degC,%,hPa,,,i1,i2,i3,i4,i5,i6,i7,i8", o.u);
    TEST_ASSERT_EQUAL_INT(13, telPositions(o.p));
    TEST_ASSERT_EQUAL_INT(13, telPositions(o.u));
    TEST_ASSERT_EQUAL_INT(15, o.pt);
}

void test_keep_tail_five_channels_and_new_labels(void)
{
    Out o = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp,hum,press,batt,vbus|T,H,P,B,V|a,b,c,d,e|20", &o, STORED13_P, STORED13_U));
    TEST_ASSERT_EQUAL_STRING("T,H,P,B,V,b1,b2,b3,b4,b5,b6,b7,b8", o.p);   // analogue part is the new one, tail the stored one
    TEST_ASSERT_EQUAL_STRING("a,b,c,d,e,i1,i2,i3,i4,i5,i6,i7,i8", o.u);
}

void test_keep_tail_gap_channels_keep_positions(void)
{
    Out o = fresh();
    // gap at slot 2: the empty item stays at position 2, the tail still starts at position 6
    TEST_ASSERT_TRUE(applyKeep("temp,,press|Temp,,Press|degC,,hPa|15", &o, "x,y,z,,,k1,k2", "x,y,z,,,m1,m2"));
    TEST_ASSERT_EQUAL_STRING("Temp,,Press,,,k1,k2", o.p);
    TEST_ASSERT_EQUAL_STRING("degC,,hPa,,,m1,m2", o.u);
    // a stored list that stops at position 6 or 7
    Out q = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp|Temp|degC|15", &q, "A,B,C,D,E,F", "a,b,c,d,e,f"));
    TEST_ASSERT_EQUAL_STRING("Temp,,,,,F", q.p);
    TEST_ASSERT_EQUAL_STRING("degC,,,,,f", q.u);
}

void test_keep_tail_overflow_refused_nothing_written(void)
{
    Out o = fresh();
    const char *why = nullptr;
    // 5 + 8 long bit labels: the merged list is over 49 bytes
    const char *bigP = "A,B,C,D,E,1234567,1234567,1234567,1234567,1234567,1234567";
    TEST_ASSERT_FALSE(applyKeep("temp,hum,press,batt,vbus|Temperature,Humidity,Pressure,Battery,Vbus|a,b,c,d,e|15", &o, bigP, "none", &why));
    TEST_ASSERT_NOT_NULL(why);
    TEST_ASSERT_EQUAL_STRING("MCP23017 bit labels would not fit; shorten labels", why);
    TEST_ASSERT_EQUAL_STRING("OLDV", o.v);
    TEST_ASSERT_EQUAL_STRING("OLDP", o.p);
    TEST_ASSERT_EQUAL_STRING("OLDU", o.u);
    TEST_ASSERT_EQUAL_INT(77, o.pt);
    // padding counts: a 3-channel save of a stored 49-byte list
    Out q = fresh();
    TEST_ASSERT_FALSE(applyKeep("temp,hum,press|Temp,Hum,Press|a,b,c|15", &q,
                                "a,b,c,d,e,1234567,1234567,1234567,1234567,1234567", "none", &why));
    TEST_ASSERT_EQUAL_STRING("OLDP", q.p);
}

void test_keep_tail_none_and_no_tail_is_old_behaviour(void)
{
    // no stored lists passed: exactly the old result
    Out a = fresh(), b = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp,hum,press|Temp,Hum,Press|degC,%,hPa|15", &a, nullptr, nullptr));
    TEST_ASSERT_TRUE(apply("temp,hum,press|Temp,Hum,Press|degC,%,hPa|15", &b));
    TEST_ASSERT_EQUAL_STRING(b.p, a.p);
    TEST_ASSERT_EQUAL_STRING("Temp,Hum,Press", a.p);
    TEST_ASSERT_EQUAL_STRING("degC,%,hPa", a.u);
    // stored lists without a tail: no padding added
    Out c = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp,hum,press|Temp,Hum,Press|degC,%,hPa|15", &c, "Temp,Hum,Press,Batt,Vbus", "none"));
    TEST_ASSERT_EQUAL_STRING("Temp,Hum,Press", c.p);
    TEST_ASSERT_EQUAL_STRING("degC,%,hPa", c.u);
    Out d = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp|Temp|degC|15", &d, "", "x"));
    TEST_ASSERT_EQUAL_STRING("Temp", d.p);
    TEST_ASSERT_EQUAL_STRING("degC", d.u);
}

void test_keep_tail_invalid_stored_tail_is_dropped(void)
{
    // an empty item inside the stored tail is not a valid bit label list: not carried over
    Out o = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp|Temp|degC|15", &o, "A,B,C,D,E,x,,y", "a,b,c,d,e,x|y"));
    TEST_ASSERT_EQUAL_STRING("Temp", o.p);
    TEST_ASSERT_EQUAL_STRING("degC", o.u);
}

void test_keep_tail_values_none_drops_labels(void)
{
    // VALUES none: sendTelemetry() returns before any T# frame (the MCP bits ride in that frame), so nothing to keep
    Out o = fresh();
    TEST_ASSERT_TRUE(applyKeep("none|none|none|15", &o, STORED13_P, STORED13_U));
    TEST_ASSERT_EQUAL_STRING("none", o.v);
    TEST_ASSERT_EQUAL_STRING("none", o.p);
    TEST_ASSERT_EQUAL_STRING("none", o.u);
    // PARM or UNIT none with values set: also no frame, no tail
    Out q = fresh();
    TEST_ASSERT_TRUE(applyKeep("temp|none|degC|15", &q, STORED13_P, STORED13_U));
    TEST_ASSERT_EQUAL_STRING("none", q.p);
    TEST_ASSERT_EQUAL_STRING("degC,,,,,i1,i2,i3,i4,i5,i6,i7,i8", q.u);
}

void test_keep_tail_other_refusals_unchanged(void)
{
    Out o = fresh();
    const char *why = nullptr;
    TEST_ASSERT_FALSE(applyKeep("temp|Temp,Hum|degC|15", &o, STORED13_P, STORED13_U, &why));
    TEST_ASSERT_EQUAL_STRING("more positions than values", why);
    TEST_ASSERT_EQUAL_STRING("OLDP", o.p);
}

void test_web_setup_passes_stored_lists(void)
{
    const std::string src = repo_slurp("src/web_functions/web_setup.cpp");
    const size_t at = src.find("paramName.equals(\"telemetry\")");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const size_t call = src.find("telApplyAll(", at);
    TEST_ASSERT_TRUE_MESSAGE(call != std::string::npos, "telemetry does not call telApplyAll");
    const size_t end = src.find(") {", call);
    TEST_ASSERT_TRUE(end != std::string::npos);
    const std::string args = src.substr(call, end - call);
    TEST_ASSERT_TRUE_MESSAGE(args.find("meshcom_settings.node_parm") != std::string::npos, "stored PARM not passed");
    TEST_ASSERT_TRUE_MESSAGE(args.find("meshcom_settings.node_unit") != std::string::npos, "stored UNIT not passed");
}

// A value the node does not have leaves an empty slot instead of 0; external wind / rain fill theirs.
void test_empty_slots_and_external_values(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("static bool telemetryBuildFrame(int ID, bool dryRun");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const std::string body = src.substr(fn, src.find("\nvoid ", fn + 10) - fn);
    const char *const guards[] = {"put(node_temp_ok, ", "put(node_temp2_ok, ", "put(meshcom_settings.node_press > 0.0f, ",
                                  "put(meshcom_settings.node_hum > 0.0f, ", "put(meshcom_settings.node_gas_res > 0.0f, ",
                                  "put(meshcom_settings.node_co2 > 0.0f, ", "if(own || extWxText(strValue.c_str()",
                                  "own = wxTelemetryValue(strValue.c_str()"};
    for (const char *g : guards)
        TEST_ASSERT_TRUE_MESSAGE(body.find(g) != std::string::npos, g);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_label_valid);
    RUN_TEST(test_label_item_count);
    RUN_TEST(test_label_length);
    RUN_TEST(test_label_empty_items);
    RUN_TEST(test_label_forbidden_bytes);
    RUN_TEST(test_label_null_why);
    RUN_TEST(test_values_valid);
    RUN_TEST(test_values_spaces);
    RUN_TEST(test_values_count_and_length);
    RUN_TEST(test_values_unknown_and_wx);
    RUN_TEST(test_setters_refuse_before_store);
    RUN_TEST(test_keyword_list_counts);
    RUN_TEST(test_values_slot);
    RUN_TEST(test_keywords_match_consumer);
    RUN_TEST(test_empty_slots_and_external_values);
    RUN_TEST(test_softser_wipe_spares_operator_settings);
    RUN_TEST(test_web_values_select_contract);
    RUN_TEST(test_id0_ignores_leftover_softser_values);
    RUN_TEST(test_apply_valid);
    RUN_TEST(test_apply_refusals);
    RUN_TEST(test_apply_ptime_bounds);
    RUN_TEST(test_apply_gap_and_none);
    RUN_TEST(test_apply_wx_by_build);
    RUN_TEST(test_apply_max_bytes);
    RUN_TEST(test_defaults_table_complete);
    RUN_TEST(test_web_setup_uses_telapplyall);
    RUN_TEST(test_keep_tail_after_three_channel_save);
    RUN_TEST(test_keep_tail_five_channels_and_new_labels);
    RUN_TEST(test_keep_tail_gap_channels_keep_positions);
    RUN_TEST(test_keep_tail_overflow_refused_nothing_written);
    RUN_TEST(test_keep_tail_none_and_no_tail_is_old_behaviour);
    RUN_TEST(test_keep_tail_invalid_stored_tail_is_dropped);
    RUN_TEST(test_keep_tail_values_none_drops_labels);
    RUN_TEST(test_keep_tail_other_refusals_unchanged);
    RUN_TEST(test_web_setup_passes_stored_lists);
    RUN_TEST(test_posb_js_block);
    return UNITY_END();
}
