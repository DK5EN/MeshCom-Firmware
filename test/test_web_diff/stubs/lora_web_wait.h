// Rig stand-in for src/lora_web_wait.h (found first through -I test/test_web_diff/stubs): the web rig has no
// radio, so the TDECK-LAG-01 wait service and its arm switch are no-ops here. The throttle decision itself is
// tested against the real header in test/test_web_txbuf.
#pragma once
#ifndef LORA_WEB_WAIT_H
#define LORA_WEB_WAIT_H

static inline void loraWebWaitArm(bool) {}
static inline void loraWebWaitService(void) {}

#endif
