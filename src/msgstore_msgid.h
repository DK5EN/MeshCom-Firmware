// LT-STORE-01: message id of a store node's delivery. New for every attempt (the receivers' dedup ring must not drop
// it), but with the sender's counter "{NNN" in the low 10 bits, as in every id a node makes for its own text: receivers
// group the parts of a long text by these bits (long_text.h, ltGroupKey()). Host tests: test_long_text.
#pragma once

#include <stdint.h>

static inline uint32_t msgstoreDeliveryId(uint32_t now_ms, uint16_t nnn)
{
    if(nnn > 999)                  // not a node's counter: nothing to keep
        return now_ms;
    const uint32_t id = (now_ms << 10) | nnn;   // upper 22 bits: repeats after 70 minutes
    return id != 0 ? id : (1u << 10);           // 0 means "no id"
}
