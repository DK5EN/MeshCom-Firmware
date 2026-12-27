// No firmware update over the network on a PC: the answers of MeshCom's update module
// (src/esp32/fw_update_net.cpp, left out of the Linux program) for the code that asks it.
//
// The real file downloads an image over TLS, reaches into lwIP's inner TCP lists and writes flash
// partitions; none of that exists on a PC, where the node is updated like any PC program. MeshCom has
// no build switch for the module, so every public name of fw_update_net.h and of the ESP32 blocks
// of fw_update.h that lives in that file gets the answer "nothing known, nothing staged, cannot
// start" here. MeshCom's own headers are included: a changed name or signature that the program uses fails
// the build, at the compiler or at the linker.
//
// Built as part of the joined program (it needs MeshCom's include paths), not of port_net.
#include <Arduino.h>

#include "esp32/fw_update_net.h"
#include "fw_update.h"

bool fwNetStart(FwNetJob, uint8_t) { return false; }
bool fwNetStartLan(const char *, uint32_t, const char *) { return false; }
bool fwNetSessionActive(void) { return false; }
bool fwNetPhoneHeld(void) { return false; }
bool fwNetStagedPending(void) { return false; }
void fwNetForgetAvail(void) {}
bool fwNetForgetLast(void) { return false; }
void fwNetDropIdleBuf32(void) {}
uint32_t fwNetBuf32Held(void) { return 0; }
void fwNetSetHeapGateOverride(uint32_t) {}
void fwNetArmDryNomem(void) {}
void fwNetAutest(const char *) {}
void fwNetSchedTick(void) {}
void auLog(const char *, ...) {}

void fwNetGetStatus(FwNetStatus &out)
{
    memset(&out, 0, sizeof(out));   // FWS_IDLE, no release seen, nothing staged
}

bool fwNetSchedGet(FwSchedView &v)
{
    memset(&v, 0, sizeof(v));       // FWSCHED_NO_CANDIDATE, empty texts
    return false;
}

int64_t fwNetNodeUtc(bool &ok)
{
    ok = false;
    return 0;
}

void fwNetHeapNow(uint32_t *ifree, uint32_t *iblk)
{
    if (ifree != NULL)
        *ifree = 0;
    if (iblk != NULL)
        *iblk = 0;
}

// The stage record and the hand-over to the Safeboot image: there is neither.
bool fwNetLoadRecord(FwStageRecord &) { return false; }
void fwNetClearRecord(void) {}
bool fwNetMarkHandover(const char *) { return false; }
void fwNetUnmarkHandover(void) {}
bool fwNetVerifyPending(const char *) { return false; }
bool fwNetArmVerifyBoot(const char *) { return false; }
FwVerifyBoot fwNetVerifyBoot(char *tag, size_t n)
{
    if (tag != NULL && n > 0)
        tag[0] = '\0';
    return FWVB_NONE;
}
void fwNetLastInstalledTag(char *out, size_t n)
{
    if (out != NULL && n > 0)
        out[0] = '\0';
}

// No Safeboot image (version 0): automatic update cannot be switched on, the firmware says why ("old").
int fwNetSafebootVersion(void) { return 0; }
bool fwNetSafebootOld(void) { return false; }
bool fwNetSafebootCapable(void) { return false; }
bool fwNetBootloaderQio(void) { return true; }
uint32_t fwNetSpi0Ctrl(void) { return 0; }
const char *fwNetSafebootWhy(void) { return "old"; }
