// Host test for src/ip_change_notify.h: resend SW to the phone on an IP change.
#include <unity.h>
#include <ip_change_notify.h>

void setUp(void) {}
void tearDown(void) {}

static IpNotify mk() { IpNotify s; ipNotifyInit(&s); return s; }

// Advisor W1: a phone that connected before the first DHCP lease got SW with an empty IP in its
// config burst; the first usable IP must be sent once.
void test_first_ip_with_phone_up_fires_once()
{
    IpNotify s = mk();
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "", true));
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "192.168.1.5", true));
    TEST_ASSERT_TRUE(s.primed);
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "192.168.1.5", true));
}

void test_change_fires_once_when_phone_ready()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "192.168.1.5", true);
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "192.168.1.9", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "192.168.1.9", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "192.168.1.9", true));
}

void test_change_without_phone_is_pending_until_ready()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "10.0.0.2", false);
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.3", false));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.3", false));
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "10.0.0.3", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.3", true));
}

void test_two_changes_while_no_phone_fire_once()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "10.0.0.2", false);
    ipNotifyDue(&s, "10.0.0.3", false);
    ipNotifyDue(&s, "10.0.0.4", false);
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "10.0.0.4", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.4", true));
}

void test_prime_while_no_phone_then_phone_ready_does_not_fire()
{
    IpNotify s = mk();
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.2", false));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.2", true));
}

void test_empty_null_and_zero_never_fire()
{
    IpNotify s = mk();
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, NULL, true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "0.0.0.0", true));
    TEST_ASSERT_FALSE(s.primed);
    ipNotifyDue(&s, "10.0.0.2", true);
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "", true));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "0.0.0.0", true));
    TEST_ASSERT_FALSE(s.pending);
}

void test_lost_lease_then_same_ip_is_no_change()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "10.0.0.2", true);
    ipNotifyDue(&s, "0.0.0.0", true);
    TEST_ASSERT_FALSE(ipNotifyDue(&s, "10.0.0.2", true));
}

void test_lost_lease_then_new_ip_fires()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "10.0.0.2", true);
    ipNotifyDue(&s, "", true);
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "10.0.0.7", true));
}

void test_change_back_to_earlier_ip_fires()
{
    IpNotify s = mk();
    ipNotifyDue(&s, "10.0.0.2", true);
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "10.0.0.3", true));
    TEST_ASSERT_TRUE(ipNotifyDue(&s, "10.0.0.2", true));
}

void test_long_ip_is_truncated_safely()
{
    IpNotify s = mk();
    char big[80];
    memset(big, '1', sizeof(big) - 1);
    big[sizeof(big) - 1] = 0;
    ipNotifyDue(&s, big, true);
    TEST_ASSERT_EQUAL(39, (int)strlen(s.last));
    TEST_ASSERT_FALSE(ipNotifyDue(&s, big, true));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_first_ip_with_phone_up_fires_once);
    RUN_TEST(test_change_fires_once_when_phone_ready);
    RUN_TEST(test_change_without_phone_is_pending_until_ready);
    RUN_TEST(test_two_changes_while_no_phone_fire_once);
    RUN_TEST(test_prime_while_no_phone_then_phone_ready_does_not_fire);
    RUN_TEST(test_empty_null_and_zero_never_fire);
    RUN_TEST(test_lost_lease_then_same_ip_is_no_change);
    RUN_TEST(test_lost_lease_then_new_ip_fires);
    RUN_TEST(test_change_back_to_earlier_ip_fires);
    RUN_TEST(test_long_ip_is_truncated_safely);
    return UNITY_END();
}
