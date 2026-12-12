// D1 (WEB-UI-02): --nopmother (node_sset3 & 0x8000) keeps foreign DMs off EXTUDP and KISS TCP.
// Predicate: gwTextIsForeignDm() in src/gw_phone_route.h; call sites pinned by source grep.
#include <unity.h>
#include <string>
#include "gw_phone_route.h"
#include "kiss_ax25.h"
#include "repo_file.h"

void setUp() {}
void tearDown() {}

static const char *OWN = "DK5EN-1";

static void test_truth_table()
{
    TEST_ASSERT_TRUE(gwTextIsForeignDm("OE1ABC-1", "DL1XYZ-2", OWN, false));
    TEST_ASSERT_FALSE(gwTextIsForeignDm(OWN, "DL1XYZ-2", OWN, false));      // to me
    TEST_ASSERT_FALSE(gwTextIsForeignDm("OE1ABC-1", OWN, OWN, false));      // from me
    TEST_ASSERT_FALSE(gwTextIsForeignDm("*", "DL1XYZ-2", OWN, false));      // broadcast
    TEST_ASSERT_FALSE(gwTextIsForeignDm("9999", "DL1XYZ-2", OWN, true));    // group
    TEST_ASSERT_TRUE(gwTextIsForeignDm("TEST", "DL1XYZ-2", OWN, false));    // name, not group
}

static void test_ssid_variants()
{
    TEST_ASSERT_TRUE(gwTextIsForeignDm("DK5EN-12", "DL1XYZ-2", OWN, false));
    TEST_ASSERT_TRUE(gwTextIsForeignDm("DK5EN", "DL1XYZ-2", OWN, false));
    TEST_ASSERT_TRUE(gwTextIsForeignDm("DL1XYZ-2", "DK5EN-12", OWN, false));
    TEST_ASSERT_TRUE(gwTextIsForeignDm("DL1XYZ-2", "DK5EN", OWN, false));
}

static void test_empty_strings()
{
    // empty dst is not "*", not own, not a group: foreign unless src is own
    TEST_ASSERT_TRUE(gwTextIsForeignDm("", "", OWN, false));
    TEST_ASSERT_FALSE(gwTextIsForeignDm("", OWN, OWN, false));
    TEST_ASSERT_FALSE(gwTextIsForeignDm("*", "", OWN, false));
}

// KISS own = any SSID of the base call (baseCallMatches), the same rule the TX source check uses
static bool kissForeign(const char *dst, const char *src, const char *node)
{
    return gwTextIsForeignDmOwn(dst, false, baseCallMatches(dst, node), baseCallMatches(src, node));
}

static void test_kiss_own_is_the_base_call()
{
    const char *NODE = "DK5EN-12";
    TEST_ASSERT_FALSE(kissForeign("OE1ABC-1", "DK5EN-7", NODE));    // client's own DM out
    TEST_ASSERT_FALSE(kissForeign("DK5EN-7", "OE1ABC-1", NODE));    // DM / ack to the client SSID
    TEST_ASSERT_FALSE(kissForeign("DK5EN", "OE1ABC-1", NODE));
    TEST_ASSERT_TRUE(kissForeign("OE1ABC-1", "DL1XYZ-2", NODE));
    TEST_ASSERT_TRUE(kissForeign("DK5ENX-1", "DL1XYZ-2", NODE));    // other base call
    // EXTUDP stays exact
    TEST_ASSERT_TRUE(gwTextIsForeignDm("DK5EN-7", "OE1ABC-1", NODE, false));
}

static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

static void test_extudp_calls_predicate()
{
    std::string s = repo_slurp("src/extudp_functions.cpp");
    TEST_ASSERT_TRUE(has(s, "gwTextIsForeignDm("));
    TEST_ASSERT_TRUE(has(s, "node_sset3 & 0x8000"));
    TEST_ASSERT_TRUE(has(s, "[EXT] pm dropped (NoPMOther)"));
}

static void test_kiss_calls_predicate()
{
    std::string s = repo_slurp("src/kiss_functions.cpp");
    TEST_ASSERT_TRUE(has(s, "gwTextIsForeignDmOwn("));
    TEST_ASSERT_TRUE(has(s, "node_sset3 & 0x8000"));
    TEST_ASSERT_TRUE(has(s, "[KISS] pm dropped (NoPMOther)"));
    size_t a = s.find("gwTextIsForeignDmOwn(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::string body = s.substr(a, 400);
    TEST_ASSERT_TRUE(has(body.c_str(), "baseCallMatches(m.msg_destination_call"));
    TEST_ASSERT_TRUE(has(body.c_str(), "baseCallMatches(m.msg_source_call"));
    TEST_ASSERT_FALSE(has(s, "gwTextIsForeignDm(m."));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_truth_table);
    RUN_TEST(test_ssid_variants);
    RUN_TEST(test_empty_strings);
    RUN_TEST(test_kiss_own_is_the_base_call);
    RUN_TEST(test_extudp_calls_predicate);
    RUN_TEST(test_kiss_calls_predicate);
    return UNITY_END();
}
