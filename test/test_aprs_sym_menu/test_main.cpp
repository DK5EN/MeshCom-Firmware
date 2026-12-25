// APRS symbol menu of the T-Deck SET page (src/t-deck/aprs_sym_menu.h, TD-SYM-01).
//
// "Car" was stored as '>' but looked up as '(', so the menu showed "Runner" again.

#include <unity.h>

#include "../../src/t-deck/aprs_sym_menu.h"
#include "../support/repo_file.h"

#include <string>

void setUp(void) {}
void tearDown(void) {}

static void test_every_choice_is_shown_again(void)
{
    for (int i = 0; i < APRS_SYM_MENU_N; i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(i, aprsSymMenuIndex(aprsSymMenuCode(APRS_SYM_MENU[i].label)), APRS_SYM_MENU[i].label);
}

static void test_car_is_the_aprs_car(void)
{
    TEST_ASSERT_EQUAL_CHAR('>', aprsSymMenuCode("Car"));
    TEST_ASSERT_EQUAL_INT(1, aprsSymMenuIndex('>'));
    TEST_ASSERT_EQUAL_INT(0, aprsSymMenuIndex('['));
}

static void test_unknown_values(void)
{
    TEST_ASSERT_EQUAL_CHAR('&', aprsSymMenuCode("Boat"));
    TEST_ASSERT_EQUAL_INT(0, aprsSymMenuIndex('&'));
}

static void test_menu_text_is_the_table(void)
{
    std::string want;
    for (int i = 0; i < APRS_SYM_MENU_N; i++)
        want += std::string(i ? "\n" : "") + APRS_SYM_MENU[i].label;
    TEST_ASSERT_EQUAL_STRING(want.c_str(), APRS_SYM_MENU_OPTIONS);
}

static void test_the_page_uses_the_table(void)
{
    const std::string ev = repo_slurp("src/t-deck/event_functions.cpp");
    TEST_ASSERT_TRUE(ev.find("meshcom_settings.node_symcd = aprsSymMenuCode(buf);") != std::string::npos);
    TEST_ASSERT_TRUE(ev.find("lv_dropdown_set_selected(dropdown_aprs, aprsSymMenuIndex(meshcom_settings.node_symcd));") != std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/t-deck/lv_obj_functions.cpp").find("lv_dropdown_set_options(dropdown_aprs, APRS_SYM_MENU_OPTIONS);") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_choice_is_shown_again);
    RUN_TEST(test_car_is_the_aprs_car);
    RUN_TEST(test_unknown_values);
    RUN_TEST(test_menu_text_is_the_table);
    RUN_TEST(test_the_page_uses_the_table);
    return UNITY_END();
}
