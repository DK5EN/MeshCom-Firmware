// N-01 / MCP-ADDR-01: the remote switch message {mcp} checks the password in order and switches only nodes it is
// meant for. The old check accepted any five characters that occur somewhere in the password, and an empty password.
#include <unity.h>

#include "../../src/mcp_password.h"
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static const char *const NODE = "Secret77      "; // as --setpwd stores it: padded to 14

static void test_first_five_characters_in_order(void)
{
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01ON2Secre", NODE));
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01ON2Secret77", NODE)); // whole password typed
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2erceS", NODE));    // same letters, wrong order
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2eeeee", NODE));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2secre", NODE));    // case counts
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2Secr", NODE));     // too short
}

static void test_empty_password_never_switches(void)
{
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2", NODE));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2     ", NODE));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2", ""));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2     ", "              "));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}", NODE));
    TEST_ASSERT_FALSE(mcpPasswordOk("", NODE));
}

static void test_short_password_has_to_match_in_full(void)
{
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01ON2abc", "abc           "));
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01ON2abc  ", "abc"));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2ab", "abc"));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2abcd", "abc"));
}

// The sender puts "OF" and "F<password>" on the air when the operator types OFF
static void test_of_and_off_before_the_password(void)
{
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01OF2Secre", NODE));
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01OF2FSecret77", NODE));
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01of2fSecre", NODE));
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01OF2Foxes", "Foxes         ")); // password that starts with F
    TEST_ASSERT_TRUE(mcpPasswordOk("{mcp}0A01OF2FFoxes", "Foxes         "));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01ON2FSecre", NODE)); // only after OF
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01OF2F", NODE));
    TEST_ASSERT_FALSE(mcpPasswordOk("{mcp}0A01OF2XSecre", NODE));
}

// A personal message can end with its number "{NNN"; a "{" in the password must not be taken for it.
static void test_brace_in_the_password(void)
{
    TEST_ASSERT_EQUAL_INT(0, mcpMessageNumberAt("{mcp}0A01ON2ab{cd", 14));
    TEST_ASSERT_EQUAL_INT(16, mcpMessageNumberAt("{mcp}0A01ON2ab{c{123", 14));
    TEST_ASSERT_EQUAL_INT(0, mcpMessageNumberAt("{MCP}", -1));
    TEST_ASSERT_EQUAL_INT(5, mcpMessageNumberAt("Hello{123", 5)); // any other text as before
    TEST_ASSERT_EQUAL_INT(-1, mcpMessageNumberAt("Hello", -1));
}

static void test_the_firmware_uses_both_rules(void)
{
    for (const char *f : {"src/lora_functions.cpp", "src/udp_frame.cpp"})
        TEST_ASSERT_TRUE_MESSAGE(repo_slurp(f).find("iEnqPos=mcpMessageNumberAt(") != std::string::npos, f);

    const std::string handler = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(handler.find("bool bpass = mcpPasswordOk(cset, meshcom_settings.node_passwd);") != std::string::npos);

    const std::string rx = repo_slurp("src/lora_functions.cpp");
    const size_t at = rx.find("memcmp(aprsmsg.msg_payload, \"{MCP}\", 5) == 0");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const size_t queued = rx.find("queueDisplayText(", at);
    const size_t rule = rx.find("if(gwUdpTextForNode(destination_call, meshcom_settings.node_call, bNoMSGtoALL))", at);
    TEST_ASSERT_TRUE_MESSAGE(rule < queued, "a {MCP} message for another station must not reach the switch code");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_first_five_characters_in_order);
    RUN_TEST(test_empty_password_never_switches);
    RUN_TEST(test_short_password_has_to_match_in_full);
    RUN_TEST(test_of_and_off_before_the_password);
    RUN_TEST(test_brace_in_the_password);
    RUN_TEST(test_the_firmware_uses_both_rules);
    return UNITY_END();
}
