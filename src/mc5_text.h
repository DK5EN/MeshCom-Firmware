// MeshCom 5 text compression, text kind 1 (campaign MC5-CODEC-01, docs/architecture/13-mc5-frame-format.md "Type 0").
// Pure C++: no Arduino, no heap, no static RAM beyond the const table in src/mc5_text_table.h.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_codec.h" // MC5_TEXT_MAX: longest text, plain or compressed

// `out` must not overlap `in` in either function. Coded text is not canonical (several last bytes can give the same text):
// never compare coded bytes to find duplicates.

// Compress `len` bytes. Returns the coded length, or 0 when the coded form is not shorter than `len` or does not fit `cap`,
// or when the text is longer than MC5_TEXT_MAX: then send the text plain (kind 0).
size_t mc5TextPack(const uint8_t *in, size_t len, uint8_t *out, size_t cap);

// Returns the text length (no NUL added), or -1: the text does not fit `cap` or MC5_TEXT_MAX, or the input is not a valid coded text.
// Terminates on any input.
int mc5TextUnpack(const uint8_t *in, size_t len, uint8_t *out, size_t cap);
