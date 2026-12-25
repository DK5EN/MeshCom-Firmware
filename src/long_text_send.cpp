#include "long_text_send.h"

#include "loop_functions.h"          // sendMessage()
#include "backpressure.h"            // BP_SEND_OK
#include <mesh_log.h>
#if MC5_ENABLED
#include <Arduino.h>
#include "long_text.h"
#include "loop_functions_extern.h"   // bVIA
#include "aprs_functions.h"          // MC_HOP_PATH_RESERVE, CheckGroup()
#include "configuration_global.h"    // UDP_TX_BUF_SIZE
#endif

#if !MC5_ENABLED

// Releases do not change: sendMessage() and nothing else.
int sendLongText(const char *text, size_t len, unsigned int *out_first_msg_id, uint8_t *out_parts)
{
    const int rc = sendMessage((char *)text, (int)len, nullptr, out_first_msg_id);
    if(out_parts)
        *out_parts = rc == BP_SEND_OK ? 1 : 0;
    return rc;
}

#else

static int ltSend(void *, char *msg, int len, unsigned int *id)
{
    return sendMessage(msg, len, nullptr, id);
}

static int ltRoom(void *, unsigned parts, const char *dst, const char *text)
{
    return longTextRoom((int)parts, dst, text);
}

// Same test as sendMessage(): a station, not a group.
static bool ltIsDm(void *, const char *dst)
{
    String d = dst;
    d.toUpperCase();
    d.trim();
    return CheckGroup(d) == 0 && d != "*" && d != "WLNK-1" && d != "APRS2SOTA";
}

int sendLongText(const char *text, size_t len, unsigned int *out_first_msg_id, uint8_t *out_parts)
{
    // One part buffer, BSS: the nRF52 loop task has 4 KB of stack (N-22) and sendMessage() runs below this.
    static char part[3 + LT_WIRE_MAX + 1];

    LtSendEnv env;
    memset(&env, 0, sizeof(env));
    env.base.srcLen = (uint8_t)strlen(meshcom_settings.node_call);
    env.base.viaLen = (bVIA && meshcom_settings.node_via[0]) ? (uint8_t)strlen(meshcom_settings.node_via) : 0;   // checkVia()
    env.base.hops = (uint8_t)(meshcom_settings.max_hop_text & 0x0F);   // initAPRS(':') copies it into max_hop
    env.base.hopReserve = MC_HOP_PATH_RESERVE;
    env.base.frameLimit = UDP_TX_BUF_SIZE - 10;                        // aprsFrameFits()
    env.maxParts = LT_SEND_PARTS;
    env.send = ltSend;
    env.room = ltRoom;
    env.isDm = ltIsDm;

    LtSendOut out;
    const int rc = ltSendText(text, len, &env, part, sizeof(part), &out);
    if(out.parts > 1)
    {
        if(rc == BP_SEND_OK)
            mlog('I', "msg.send_ok num=%u parts=%u", out.first, (unsigned)out.parts);
        else
            mlog('W', "msg.send_fail why=tx res=err rc=%d sent=%u parts=%u", rc, (unsigned)out.sent, (unsigned)out.parts);
    }
    if(out_first_msg_id && out.sent)
        *out_first_msg_id = out.first;
    if(out_parts)
        *out_parts = out.sent;
    return rc;
}

#endif
