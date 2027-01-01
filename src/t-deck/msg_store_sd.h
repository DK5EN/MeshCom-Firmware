// T-Deck chat messages on the SD card (F17): card access for msg_store.h. Loop task only; takes the SPI bus itself, so
// never call this while holding xSemaphore.
#pragma once

#include <stdint.h>

struct MsgRecord;

bool tdeck_msg_store_on();                      // "to SD" is on and a card was found at boot
void tdeck_msg_store_boot_note();               // says so once when only the removed flash storage was on
uint32_t tdeck_msg_store_new_id();
void tdeck_msg_store_put(const MsgRecord &r);   // buffered; no-op while off
void tdeck_msg_store_delete(uint32_t id);       // written at once, also while "to SD" is off; no-op without a card
void tdeck_msg_store_tick();                    // writes lines that are 5 minutes old
void tdeck_msg_store_flush();                   // writes now: before a restart, deep sleep, or switching "to SD" off
unsigned tdeck_msg_store_pending();
// every readable record, older file first. ids_only: id, group and delete mark only, the texts stay ""
void tdeck_msg_store_scan(void (*fn)(const MsgRecord &r, void *ctx), void *ctx, bool ids_only = false);
