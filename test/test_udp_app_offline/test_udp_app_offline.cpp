// WIRE-FIX-01 wave 1a, gateway UDP handler (src/udp_frame.cpp):
//
// WIRE-05: the BLE copy of a server DM for the own node carries the app-offline bit (0x20 in the hop byte)
// only while no phone is connected (isPhoneReady == 0), as in OnRxDone.
// WIRE-02: a server frame whose re-encode would cut the payload is not put on the LoRa ring.
//
// Reuses the twin test's stubs and recorders (the file is #included with its main() renamed, as
// test_udp_frame_diff does). Own cases only here.
//
//   pio test -e native_udp_frame_twin -f test_udp_app_offline

#define main udp_twin_main_not_run
#include "../test_udp_frame_twin/test_udp_frame_twin.cpp"
#undef main

// DM to the own node (as test_regression_txp02...): handled locally, BLE copy is built by the handler.
// phone_ready 0: the copy is the catch-up for an app that was offline, bit 0x20 in the hop byte set
// (the app does not announce such frames). phone_ready 1: the app is online, the bit must stay clear.
static void wire05_own_dm(int phone_ready, bool expect_bit)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "DK5EN-1", ':', "hello{011", 0x5A10);

    recorder_reset();
    isPhoneReady = phone_ready;
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

    TEST_ASSERT_TRUE_MESSAGE(g_ble.size() >= 1, "no BLE copy for the own-node DM");
    const std::vector<uint8_t> &f = g_ble[0];
    TEST_ASSERT_TRUE(f.size() > 6);
    char msg[80];
    snprintf(msg, sizeof(msg), "phone_ready %d: hop byte 0x%02X, bit 0x20 %s", phone_ready, f[5],
             expect_bit ? "missing (app offline)" : "set while the app is online");
    TEST_ASSERT_EQUAL_INT_MESSAGE(expect_bit ? 1 : 0, (f[5] & 0x20) != 0, msg);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x03, f[5] & 0x0F, "hop count must stay 3");
}

static void test_wire05_phone_not_ready_ble_copy_has_app_offline_bit(void)
{
    wire05_own_dm(0, true);
}

static void test_wire05_phone_ready_ble_copy_has_no_app_offline_bit(void)
{
    wire05_own_dm(1, false);
}

// The bit is for the BLE copy only: the frame of the same server text that goes to the LoRa ring never has it.
static void test_wire05_lora_ring_frame_never_has_app_offline_bit(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "hallo gruppe", 0x5A13);

    recorder_reset();
    isPhoneReady = 0;
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

    int slot = find_udp_rx_slot();
    TEST_ASSERT_TRUE_MESSAGE(slot >= 0, "server text was not queued for LoRa");
    TEST_ASSERT_TRUE(ringBuffer[slot][0] > 6);
    char msg[64];
    snprintf(msg, sizeof(msg), "LoRa frame hop byte 0x%02X carries 0x20", ringBuffer[slot][2 + 5]);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (ringBuffer[slot][2 + 5] & 0x20) != 0, msg);
}

// A server frame too long to re-encode without a cut: not queued for LoRa.
static void test_wire02_gateway_reencode_too_long_not_queued(void)
{
    uint8_t frame[BUF_CAP];
    uint16_t flen = build_frame(frame, "DK5EN-2", "9", ':', "x", 0x5A11);
    // splice a 245 char payload in front of the 0x00 trailer (the server does not clamp like encodeAPRS)
    uint16_t z = 6;
    while (z < flen && frame[z] != 0x00)
        z++;
    TEST_ASSERT_TRUE(z < flen);
    // payload starts after "DK5EN-2>9:" (10 bytes) behind the 6 byte header, "x" is 1 byte
    uint16_t pstart = z - 1;
    uint8_t tail[16];
    uint16_t tlen = flen - z;
    memcpy(tail, frame + z, tlen);
    const uint16_t plen = 230;
    memset(frame + pstart, 'z', plen);
    memcpy(frame + pstart + plen, tail, tlen);
    flen = pstart + plen + tlen;
    unsigned fcs = 0;   // byte sum up to and including HW/MOD, big endian behind them
    for (uint16_t i = 0; i < pstart + plen + 3; i++)
        fcs += frame[i];
    frame[pstart + plen + 3] = (fcs >> 8) & 0xFF;
    frame[pstart + plen + 4] = fcs & 0xFF;

    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    memcpy(tmpl, "GATE", 4);
    memcpy(tmpl + 4, frame, flen);
    uint16_t len = 4 + flen;

    recorder_reset();
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

    // it got as far as the enqueue site (insertOwnTx right before it), so the cut is the bFitsLora check
    // and not an earlier drop
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_insert_calls.size(), "long frame did not reach the enqueue site");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0x5A11, g_insert_calls[0], "wrong msg_id at the enqueue site");
    TEST_ASSERT_TRUE_MESSAGE(find_udp_rx_slot() < 0, "too long server frame was queued for LoRa");

    // control: a short frame of the same kind is queued
    uint8_t ctl[BUF_CAP];
    memset(ctl, 0, sizeof(ctl));
    uint16_t clen = build_gate_datagram(ctl, "DK5EN-2", "9", ':', "short", 0x5A12);
    recorder_reset();
    copy_into(buf, ctl, clen);
    handleUdpFrame_esp32(buf, clen, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_TRUE_MESSAGE(find_udp_rx_slot() >= 0, "control frame was not queued");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_wire05_phone_not_ready_ble_copy_has_app_offline_bit);
    RUN_TEST(test_wire05_phone_ready_ble_copy_has_no_app_offline_bit);
    RUN_TEST(test_wire05_lora_ring_frame_never_has_app_offline_bit);
    RUN_TEST(test_wire02_gateway_reencode_too_long_not_queued);
    return UNITY_END();
}
