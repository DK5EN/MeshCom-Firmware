// MC5-FORMAT-01 wave 2: send a user text that may be longer than one message as numbered parts (long text).
// The cutter and the send logic are pure (long_text.h, host test test/test_long_text); this is the firmware glue.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "mc5_radio.h"   // MC5_ENABLED

// Most bytes of text sendLongText() takes (the {DEST} counts). Without MC5_ENABLED it is just sendMessage(),
// which checks the whole string against MSG_TEXT_TOTAL_MAX itself.
#if MC5_ENABLED
#define LT_SEND_MAX 700
#else
#define LT_SEND_MAX 160
#endif

// `text` has the form sendMessage() takes (":" or "::" in front, optional {DEST}); the length as there.
// Returns sendMessage()'s result (BpSendResult); out_first_msg_id = id of the first part, out_parts = parts sent.
// A text that fits one message, a '{' text, RM1 and commands are exactly one sendMessage() call with the same bytes.
int sendLongText(const char *text, size_t len, unsigned int *out_first_msg_id = nullptr, uint8_t *out_parts = nullptr);

#if MC5_ENABLED
// All-or-nothing check before the first part (loop_functions.cpp, needs bp_state): BP_SEND_OK, or the refusal with
// the same user notice as one refused message.
int longTextRoom(int parts, const char *dst, const char *text);
#endif
