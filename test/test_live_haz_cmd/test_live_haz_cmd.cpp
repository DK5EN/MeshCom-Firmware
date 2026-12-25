// LIVE-HAZ-01 W4 (cmd): console command text arrives from serial, the 2323
// console, BLE/AppLink, the web GUI and remote management. Every sscanf in
// the command code (command_functions.cpp and src/commands/) must check its field count (or use cmdArg*), and
// the setting is written only on success. Source pins: the files need the
// whole firmware to compile, so the pins read the text.
#include <unity.h>
#include <regex>
#include <string>
#include <vector>

#include "../support/repo_file.h"
#include "../support/command_source.h"

static std::string src()
{
    return command_source();
}

void setUp(void) {}
void tearDown(void) {}

// no statement that starts with sscanf( (also behind a (void) cast) -- its result would be discarded
static void test_no_discarded_sscanf(void)
{
    const std::string s = src();
    size_t pos = 0;
    int bare = 0;
    std::string first;
    while (pos < s.size())
    {
        size_t eol = s.find('\n', pos);
        if (eol == std::string::npos)
            eol = s.size();
        std::string line = s.substr(pos, eol - pos);
        size_t i = line.find_first_not_of(" \t");
        if (i != std::string::npos && line.compare(i, 6, "(void)") == 0)   // a cast does not use the result
            i = line.find_first_not_of(" \t", i + 6);
        if (i != std::string::npos && line.compare(i, 7, "sscanf(") == 0)
        {
            if (first.empty())
                first = line;
            bare++;
        }
        pos = eol + 1;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, bare, first.c_str());
}

// The checked form sits in the command's own handler, so a neighbour's
// check cannot satisfy it. allow_assign: the site keeps the count in a variable and pins it in its own test (touch).
static void pin_site(const char *name, bool allow_assign = false)
{
    const std::string win = command_handler(name);
    // the result must be used: cmdArg* or cmdNumber* as the if condition, or a sscanf count compared against a field count >= 1
    const std::regex checked("if\\s*\\(\\s*!?\\s*(cmdArg(Int|Float)|cmdNumber(AutoBase)?)\\(|sscanf\\([^;]*\\)\\s*(==|!=|<|>=)\\s*[1-9]");
    const std::regex kept("const\\s+int\\s+nf\\s*=\\s*sscanf\\(");   // touch: nf is compared in its own pin
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(win, checked) || (allow_assign && std::regex_search(win, kept)), name);
    // discarded: a statement of its own (also behind (void)) or a stored-and-ignored count
    const std::regex discarded("[;{}\\n]\\s*(\\(void\\)\\s*)?(sscanf|cmdArg(Int|Float)|cmdNumber(AutoBase)?)\\(");
    TEST_ASSERT_FALSE_MESSAGE(std::regex_search(win, discarded), name);
    if (!allow_assign)
    {
        const std::regex stored("=\\s*sscanf\\(");
        TEST_ASSERT_FALSE_MESSAGE(std::regex_search(win, stored), name);
    }
}

static void test_site_rotate(void)      { pin_site("rotate "); }
static void test_site_maxv(void)
{
    pin_site("maxv");
    // nan / inf / out-of-range must not reach setMaxBatt(); same range as config_json.h node_maxv (0.0..20.0)
    TEST_ASSERT_TRUE(command_handler("maxv").find("!isfinite(fMaxv) || fMaxv < 0.0f || fMaxv > 20.0f") != std::string::npos);
}
static void test_site_button(void)      { pin_site("button gpio "); }
static void test_site_analog(void)      { pin_site("analog gpio "); }
static void test_site_gpsdebug(void)    { pin_site("gpsdebug "); }
static void test_site_ss_baud(void)     { pin_site("softser baud "); }
static void test_site_ss_rx(void)       { pin_site("softser rxpin "); }
static void test_site_ss_tx(void)       { pin_site("softser txpin "); }
static void test_site_btcode(void)
{
    pin_site("btcode ");
    // 0 = BLE security off: only an argument of 1..6 zeros, not "0abc" or "0x1E240" (strtol reads those as 0)
    TEST_ASSERT_TRUE(command_handler("btcode ").find("strspn(z, \"0\")") != std::string::npos);
}
static void test_site_setout(void)      { pin_site("setout "); }
static void test_site_setio(void)       { pin_site("setio "); }
static void test_site_setctry(void)     { pin_site("setctry "); }
static void test_site_maxhop(void)      { pin_site("maxhop "); }
static void test_site_storetime(void)   { pin_site("storetime "); }
static void test_site_storeslots(void)  { pin_site("storeslots "); }
static void test_site_touch(void)
{
    pin_site("touch ", true);
    // only "up" may come without coordinates; "tap"/"down" alone injected a touch at (0,0)
    TEST_ASSERT_TRUE(command_handler("touch ").find("(nf == 1 && strcmp(subcmd, \"up\") == 0)") != std::string::npos);
}
static void test_site_tab(void)         { pin_site("tab "); }
static void test_site_blink(void)       { pin_site("blink "); }
static void test_site_disptest(void)    { pin_site("disptest"); }
static void test_site_audiodbg(void)    { pin_site("audiodbg "); }

// cmdNumber*() is a checked form only as long as it hands the parse result back to its caller
static void test_number_helpers_return_the_parse_result(void)
{
    const std::string s = src();
    for (const char *call : {"return cmdNumberChecked(cmdArgInt(arg, out), label, arg);",
                             "return cmdNumberChecked(cmdArgFloat(arg, out), label, arg);",
                             "return cmdNumberChecked(cmdArgDbl(arg, out), label, arg);",
                             "return cmdNumberChecked(cmdArgIntBase(arg, 0, out), label, arg);",
                             "cmdArgNotNumber(label, arg);\n    return ok;"})
        TEST_ASSERT_TRUE_MESSAGE(s.find(call) != std::string::npos, call);
}

// ranges the new checks rely on
static void test_ranges_present(void)
{
    const std::string s = src();
    TEST_ASSERT_TRUE(s.find("Wrong BT Code only >= 100000 and <= 999999") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("Wrong SOFTSER") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_no_discarded_sscanf);
    RUN_TEST(test_site_rotate);
    RUN_TEST(test_site_maxv);
    RUN_TEST(test_site_button);
    RUN_TEST(test_site_analog);
    RUN_TEST(test_site_gpsdebug);
    RUN_TEST(test_site_ss_baud);
    RUN_TEST(test_site_ss_rx);
    RUN_TEST(test_site_ss_tx);
    RUN_TEST(test_site_btcode);
    RUN_TEST(test_site_setout);
    RUN_TEST(test_site_setio);
    RUN_TEST(test_site_setctry);
    RUN_TEST(test_site_maxhop);
    RUN_TEST(test_site_storetime);
    RUN_TEST(test_site_storeslots);
    RUN_TEST(test_site_touch);
    RUN_TEST(test_site_tab);
    RUN_TEST(test_site_blink);
    RUN_TEST(test_site_disptest);
    RUN_TEST(test_site_audiodbg);
    RUN_TEST(test_number_helpers_return_the_parse_result);
    RUN_TEST(test_ranges_present);
    return UNITY_END();
}
