// Native suite for hn_upload.h: a gateway with a live server link uploads a
// received HN neighbour report unchanged. No native env builds
// lora_functions.cpp, so the wiring in OnRxDone() is pinned on its source text.
//
//   pio test -e native -f test_hn_upload

#include <unity.h>

#include <string>

#include <hn_upload.h>

#include "../support/repo_file.h"
#include "../support/src_pin.h"

void setUp(void) {}
void tearDown(void) {}

static void test_live_link_configured_direct_source_uploads(void)
{
    TEST_ASSERT_TRUE(hnUploadable(true, false, "OE1ABC-14"));
}

static void test_each_guard_blocks(void)
{
    TEST_ASSERT_FALSE(hnUploadable(false, false, "OE1ABC-14"));            // no live server link
    TEST_ASSERT_FALSE(hnUploadable(true, true, "OE1ABC-14"));              // factory call
    TEST_ASSERT_FALSE(hnUploadable(true, false, "OE1ABC-14,OE1ABC-98"));   // relayed path
    TEST_ASSERT_FALSE(hnUploadable(true, false, ""));
    TEST_ASSERT_FALSE(hnUploadable(true, false, nullptr));
}

// DEF-HN: the default build uploads; the guards still hold.
static void test_upload_is_on(void)
{
    TEST_ASSERT_EQUAL_INT(1, HN_UPLOAD);
    TEST_ASSERT_TRUE(hnShouldUpload(true, false, "OE1ABC-14"));
    TEST_ASSERT_FALSE(hnShouldUpload(false, false, "OE1ABC-14"));
    TEST_ASSERT_FALSE(hnShouldUpload(true, true, "OE1ABC-14"));
    TEST_ASSERT_FALSE(hnShouldUpload(true, false, "OE1ABC-14,OE1ABC-98"));
}

// Position of the bracket that closes the one at `open`.
static size_t closing(const std::string &s, size_t open, char o, char c)
{
    int depth = 0;
    for (size_t i = open; i < s.size(); i++)
    {
        if (s[i] == o)
            depth++;
        else if (s[i] == c && --depth == 0)
            return i;
    }
    TEST_FAIL_MESSAGE("unbalanced brackets in the HN branch");
    return std::string::npos;
}

static void test_rx_hn_branch_uploads_the_received_frame_behind_the_predicate(void)
{
    const std::string code = src_strip_comments(repo_slurp("src/lora_functions.cpp"));
    const char *cond = "is_equ(aprsmsg.msg_destination_call, \"HN\")";
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, src_count(code, cond), "HN branch condition");
    const size_t from = code.find(cond);
    const size_t to = code.find("return;", from);
    TEST_ASSERT_TRUE_MESSAGE(to != std::string::npos, "return of the HN branch");
    const std::string branch = code.substr(from, to - from);

    TEST_ASSERT_FALSE(src_has(branch, "appendHeySignalReport"));
    TEST_ASSERT_FALSE(src_has(branch, "encodeHeyUpload"));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, src_count(branch, "addNodeData("), "one upload in the HN branch");

    // if(hnShouldUpload(...)) with nothing else in the condition
    const size_t guard = branch.find("if(hnShouldUpload(");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos, "if(hnShouldUpload( in the HN branch");
    // directly in the branch body: no further condition and no #if around it
    int depth = 0;
    for (size_t i = 0; i < guard; i++)
        depth += branch[i] == '{' ? 1 : branch[i] == '}' ? -1 : 0;
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, depth, "guard sits in the branch body");
    const std::string before = branch.substr(0, guard);
    TEST_ASSERT_EQUAL_INT_MESSAGE(src_count(before, "#endif"), src_count(before, "#if"), "no open #if before the guard");
    const size_t if_open = branch.find('(', guard);
    const size_t call_open = branch.find('(', if_open + 1);
    const size_t call_close = closing(branch, call_open, '(', ')');
    const size_t if_close = closing(branch, if_open, '(', ')');
    TEST_ASSERT_TRUE_MESSAGE(branch.find_first_not_of(" \r\n", call_close + 1) == if_close,
                             "hnShouldUpload() is the whole condition");

    const std::string args = branch.substr(call_open, call_close - call_open);
    TEST_ASSERT_TRUE(src_has(args, "gwLinkServerAlive(bGATEWAY, meshcom_settings.node_hasIPaddress, millis())"));
    TEST_ASSERT_TRUE(src_has(args, "isUnconfiguredCall(aprsmsg.msg_source_call)"));
    TEST_ASSERT_TRUE(src_has(args, "aprsmsg.msg_source_path"));

    const size_t open = branch.find_first_not_of(" \r\n", if_close + 1);
    TEST_ASSERT_TRUE_MESSAGE(open != std::string::npos && branch[open] == '{', "block behind the condition");
    const size_t close = closing(branch, open, '{', '}');
    const size_t up = branch.find("addNodeData(RcvBuffer, size, rssi, snr);");
    TEST_ASSERT_TRUE_MESSAGE(up != std::string::npos && up > open && up < close,
                             "upload of the received buffer inside the guarded block");
    TEST_ASSERT_EQUAL_INT(1, src_count(branch, "logGwUpload("));

    // after the matrix feed, before the nRF52 buffer is given back
    const char *order[] = {"topoUiChanged(now_min_hn);", "if(hnShouldUpload(", "rxBufInUse[rxBufIndex] = false;"};
    TEST_ASSERT_TRUE(src_in_order(branch, order, 3));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_live_link_configured_direct_source_uploads);
    RUN_TEST(test_each_guard_blocks);
    RUN_TEST(test_upload_is_on);
    RUN_TEST(test_rx_hn_branch_uploads_the_received_frame_behind_the_predicate);
    return UNITY_END();
}
