// Links the real MeshCom 4 encoder into the converter test (see real_encoder.h). The sources come in as includes, so the
// env native_mc5_from_mc4 needs no extra build_src_filter lines.
#include "real_encoder.h"

#include "../../src/mc_text.h"

#include <string.h>

#include <Arduino.h>
#include <aprs_functions.h>
#include <maxhop.h>
#include <nrf52/WisBlock-API.h>

#include "../../src/Regexp.cpp"
#include "../../src/aprs_functions.cpp"
#include "../../src/charset_filter.cpp"
#include "../../src/regex_functions.cpp"

static_assert(REAL_FRAME_MAX == UDP_TX_BUF_SIZE, "frame buffer size of the firmware");

// Link stubs of aprs_functions.cpp (same set as test_aprs_reencode and test_wire_golden).
s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;
int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

size_t realEncode(const RealMsg &m, uint8_t *buf, size_t cap)
{
    struct aprsMessage a;
    initAPRS(a, m.type);
    a.payload_type = m.type;
    a.msg_id = m.id;
    a.max_hop = m.maxHop;
    a.msg_server = m.srv;
    a.msg_track = m.trk;
    a.msg_app_offline = false;
    a.msg_mesh = m.mesh;
    mcSet(a.msg_source_path, sizeof(a.msg_source_path), m.src);
    mcSet(a.msg_destination_path, sizeof(a.msg_destination_path), m.dst);
    mcSet(a.msg_destination_call, sizeof(a.msg_destination_call), m.dst);
    mcSet(a.msg_payload, sizeof(a.msg_payload), m.payload);
    a.msg_source_hw = m.hw;
    a.msg_source_mod = m.mod;
    a.msg_source_fw_version = m.fw;
    a.msg_last_hw = m.lastHw;
    a.msg_source_fw_sub_version = m.fwSub;
    bMESH = m.mesh;
    if (cap < UDP_TX_BUF_SIZE)
        return 0;
    memset(buf, 0, cap);
    return encodeAPRS(buf, a);
}

// TODO(shared-module): the same step is relayOnce() in test/test_wire_golden/test_main.cpp; move both to test/support.
size_t realRelay(uint8_t *buf, size_t len, const char *relayCall)
{
    struct aprsMessage a;
    initAPRS(a, ':');
    decodeAPRS(buf, (uint16_t)len, a);
    a.max_hop = relayHopNext(a.max_hop);
    a.msg_last_hw = BOARD_HARDWARE | 0x80;
    a.msg_source_mod = (getMOD() & 0xF) | (meshcom_settings.node_country << 4);
    mcSet(a.msg_destination_path, sizeof(a.msg_destination_path), a.msg_destination_call);
    if (!appendCallToPath(a.msg_source_path, sizeof(a.msg_source_path), relayCall))
        return 0;
    if (a.payload_type == '@')
        appendHeySignalReport(a, -95, 7, 3);
    bMESH = true;
    memset(buf, 0, UDP_TX_BUF_SIZE);
    return encodeAPRS(buf, a);
}
