// TELE-WEB-01 -- src/telemetry_parm.h: validation of --parm / --unit / --values.
#include <unity.h>
#include <string>
#include <set>
#include <vector>
#include "telemetry_parm.h"
#include "../support/repo_file.h"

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
    TEST_ASSERT_FALSE(telValuesListOk("wind,gust", false, &why));
    TEST_ASSERT_TRUE(telValuesListOk("uvindex,wind,gust", true, &why));
    TEST_ASSERT_TRUE(telValueKeywordKnown("wind", 4, true));
    TEST_ASSERT_FALSE(telValueKeywordKnown("wind", 4, false));
    TEST_ASSERT_FALSE(telValueKeywordKnown("windy", 4 + 1, true));
    TEST_ASSERT_FALSE(telValueKeywordKnown("temp", 0, true));
}

// The setters live in command_functions.cpp, which no native env compiles: pin the rung source.
// Each of --parm / --unit / --values must validate the raw argument and refuse (cmdRefuse + return)
// BEFORE the snprintf into the stored setting and before save_settings(). Before TELE-WEB-01 --unit
// and --values stored anything (6 items, unknown keywords) and every rung cut silently at 49 bytes.
static void check_rung(const std::string &cmd, const char *rung, const char *validator, const char *store)
{
    const size_t at = cmd.find(rung);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, rung);
    const size_t next = cmd.find("commandCheck(msg_text+2", at + 10);
    const std::string body = cmd.substr(at, next - at);
    const size_t v = body.find(validator);
    const size_t r = body.find("cmdRefuse(");
    const size_t ret = body.find("return;");
    const size_t st = body.find(store);
    const size_t sv = body.find("save_settings()");
    TEST_ASSERT_TRUE_MESSAGE(v != std::string::npos, (std::string(rung) + ": no validator").c_str());
    TEST_ASSERT_TRUE_MESSAGE(r != std::string::npos && ret != std::string::npos, (std::string(rung) + ": no refusal").c_str());
    TEST_ASSERT_TRUE_MESSAGE(st != std::string::npos && sv != std::string::npos, (std::string(rung) + ": no store/save").c_str());
    TEST_ASSERT_TRUE_MESSAGE(v < r && r < ret && ret < st && st < sv, (std::string(rung) + ": refusal is not before the store").c_str());
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_text[57]=0x00") == std::string::npos && body.find("msg_text[59]=0x00") == std::string::npos,
                             (std::string(rung) + ": still cuts the argument silently").c_str());
}

void test_setters_refuse_before_store(void)
{
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    check_rung(cmd, "commandCheck(msg_text+2, (char*)\"parm \")", "telLabelListOk(msg_text+7", "meshcom_settings.node_parm, sizeof");
    check_rung(cmd, "commandCheck(msg_text+2, (char*)\"unit \")", "telLabelListOk(msg_text+7", "meshcom_settings.node_unit, sizeof");
    check_rung(cmd, "commandCheck(msg_text+2, (char*)\"values \")", "telValuesListOk(msg_text+9", "meshcom_settings.node_values, sizeof");
}

// The web selects offer exactly the keywords the setter accepts (one list, TEL_VALUE_KEYWORDS).
void test_keyword_list_counts(void)
{
    TEST_ASSERT_EQUAL_UINT(11, telValueKeywordCount(false));
    TEST_ASSERT_EQUAL_UINT(14, telValueKeywordCount(true));
    for (size_t i = 0; i < telValueKeywordCount(true); i++)
        TEST_ASSERT_TRUE(telValueKeywordKnown(TEL_VALUE_KEYWORDS[i], strlen(TEL_VALUE_KEYWORDS[i]), true));
    const std::string web = repo_slurp("src/web_functions/web_functions.cpp") + repo_slurp("src/web_functions/web_page_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("static const char *const telKeys[]") == std::string::npos, "web keeps a second keyword list");
    TEST_ASSERT_TRUE_MESSAGE(web.find("TEL_VALUE_KEYWORDS[k2]") != std::string::npos, "web selects do not use TEL_VALUE_KEYWORDS");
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
    const size_t fn = src.find("void sendTelemetry(int ID)");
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
    const size_t fn = src.find("void sendTelemetry(int ID)");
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

// Web setup: one slot helper, gaps keep their position, an unoffered keyword stays visible.
void test_web_values_select_contract(void)
{
    const std::string web = repo_slurp("src/web_functions/web_page_setup.cpp");
    const size_t at = web.find("TELE-WEB-01: APRS telemetry lists");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string blk = web.substr(at, 8000);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("telValuesSlot(meshcom_settings.node_values") != std::string::npos, "web does not use telValuesSlot");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("strchr(vp") == std::string::npos, "web keeps its own split loop");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("if(x)v.push(x)") == std::string::npos, "web button drops empty slots");
    TEST_ASSERT_TRUE(blk.find("while(v.length&&!v[v.length-1])v.pop()") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("(unsupported)</option>") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("up to 13 entries (5 values + 8 bits), VALUES: 5 slots, a gap stays an empty slot; max 49 bytes each.") != std::string::npos);
}

// Advisor pass 2: an old persisted "T:..." in node_values must not go out on the ID 0 path as empty slots.
void test_id0_ignores_leftover_softser_values(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("void sendTelemetry(int ID)");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const std::string body = src.substr(fn, src.find("\nvoid ", fn + 10) - fn);
    const size_t guard = body.find("if(ID != 1 && memcmp(telValues, \"T:\", 2) == 0)");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos, "ID 0 does not treat a leftover T: VALUES as unset");
    const size_t ret = body.find("return;", guard);
    const size_t frame = body.find("PARM.%s");
    TEST_ASSERT_TRUE_MESSAGE(ret != std::string::npos && frame != std::string::npos && ret < frame, "leftover T: guard does not return before the first frame");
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
    RUN_TEST(test_softser_wipe_spares_operator_settings);
    RUN_TEST(test_web_values_select_contract);
    RUN_TEST(test_id0_ignores_leftover_softser_values);
    return UNITY_END();
}
