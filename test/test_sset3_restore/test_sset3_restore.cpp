// GPS-AUTOSYM-01: both mains must restore bGPSAutosymbol (node_sset3 0x1000) at boot.
// The switches both platforms load alike live in src/settings_flags.cpp: once there, never again in a main.
//   pio test -e native -f test_sset3_restore
#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

static std::string slurp(const char *rel)
{
    return repo_slurp(rel);
}

static const char *const MAINS[] = {"src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp"};

static void test_both_mains_restore_autosymbol_bit(void)
{
    TEST_ASSERT_TRUE(slurp("src/settings_flags.cpp").find("bGPSAutosymbol = meshcom_settings.node_sset3 & 0x1000") != std::string::npos);
    for (const char *rel : MAINS)
        TEST_ASSERT_TRUE_MESSAGE(slurp(rel).find("    settingsToFlags();") != std::string::npos, rel);
}

static const char *const FLAGS[] = {
    "bDisplayVolt", "bDisplayOff", "bPosDisplay", "bDEBUG", "bButtonCheck", "bDisplayTrack", "bGPSON", "bBMPON",
    "bBMEON", "bLORADEBUG", "bSHORTPATH", "bGATEWAY", "bEXTUDP", "bDisplayCont", "bMsgWake", "bONEWIRE", "bLPS33",
    "bBME680ON", "bMCU811ON", "iGPSDEBUG", "bMESH", "bWEBSERVER", "bWIFIAP", "bGATEWAY_NOPOS", "bSOFTSERON",
    "bBOOSTEDGAIN", "bVIA", "bNoMSGtoALL", "bBLEDEBUG", "bAnalogCheck", "bBMP3ON", "bAHT20ON", "bUSER_BOARD_LED",
    "bWXDEBUG", "bGPSAutosymbol", "bGPSUBLOX", "bGPSL76K", "bDEBUGCSV", "bDEBUGEN", "bDisplayLog", "bTXCAPTURE",
    "bNBRDEBUG", "bNBRRELAY", "bNBRCANCEL", "bNBRSYM"};

// Lines of `src` that assign `flag` a value read from the stored settings words.
static int loads(const std::string &src, const char *flag)
{
    const std::regex re(std::string("^[ \\t]*") + flag + "\\b\\s*=[^;]*meshcom_settings\\.node_(sset[234]?|gpsdebug)\\b");
    std::istringstream lines(src);
    std::string line;
    int n = 0;
    while (std::getline(lines, line))
        n += std::regex_search(line, re) ? 1 : 0;
    return n;
}

static void test_each_shared_flag_is_loaded_once_and_only_there(void)
{
    const std::string shared = slurp("src/settings_flags.cpp");
    for (const char *flag : FLAGS)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, loads(shared, flag), flag);
        for (const char *rel : MAINS)
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, loads(slurp(rel), flag), (std::string(rel) + ": " + flag).c_str());
    }
}

// The call stands before the first line that reads or overrides a loaded flag.
static void test_call_precedes_readers(void)
{
    const std::vector<const char *> needles[] = {
        {"bDisplayOff = false;", "if(bDisplayTrack)\n        mlog", "if (boardLedPinUsable())",
         "lowpowerLatch(meshcom_settings", "bDisplayInfo = bLORADEBUG;"},
        {"if(bDisplayTrack)\n        mlog", "lowpowerLatch(meshcom_settings", "lowpowerNrf52Apply();",
         "bDisplayInfo = bLORADEBUG;"}};
    for (int i = 0; i < 2; i++)
    {
        const std::string src = slurp(MAINS[i]);
        const size_t call = src.find("    settingsToFlags();");
        TEST_ASSERT_TRUE_MESSAGE(call != std::string::npos, MAINS[i]);
        for (const char *needle : needles[i])
        {
            const size_t at = src.find(needle);
            TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos && call < at, needle);
        }
    }
}

static void test_writers_use_the_same_bit(void)
{
    std::string s = command_source();
    size_t a = s.find("bGPSAutosymbol = true;");
    TEST_ASSERT_TRUE(a != std::string::npos);
    size_t b = s.find("node_sset3 |= 0x1000", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    TEST_ASSERT_TRUE(b - a < 200);
    size_t c = s.find("bGPSAutosymbol = false;");
    TEST_ASSERT_TRUE(c != std::string::npos);
    size_t d = s.find("node_sset3 &= ~0x1000", c);
    TEST_ASSERT_TRUE(d != std::string::npos);
    TEST_ASSERT_TRUE(d - c < 200);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_both_mains_restore_autosymbol_bit);
    RUN_TEST(test_writers_use_the_same_bit);
    RUN_TEST(test_each_shared_flag_is_loaded_once_and_only_there);
    RUN_TEST(test_call_precedes_readers);
    return UNITY_END();
}
