#pragma once
// Longest string sendMessage() takes after the %-decode, {DEST} included: 150 bytes of text (the external UDP
// maximum) plus 11 for "{9 chars}", the longest destination (F13). Arduino-free, used by the host test.
#define MSG_TEXT_TOTAL_MAX (150 + 11)
