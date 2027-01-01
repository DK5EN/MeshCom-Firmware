#pragma once

// Shadow of src/net_console.h for the U3 serial-command twin.
//
// The real header declares netConsoleRead()/netConsoleAvailable() only
// inside `#if defined(ESP32) && !defined(DISABLE_NET_CONSOLE)`. Neither macro
// is defined in this native build, so the real header would hide both
// functions, while the ESP32 build of serial_command.cpp calls them.
//
// This stub declares both unconditionally instead. It reaches the build by
// shadowing debugconf.h (this same directory), which is what actually
// includes "net_console.h" -- the real debugconf.h does the same include,
// as a quote-include resolved relative to debugconf.h's own directory, so
// only shadowing debugconf.h itself (not this file directly) gets a stub
// net_console.h picked up over src/net_console.h.
//
// Definitions live in test_serial_command_twin.cpp, backed by a byte queue
// the test feeds explicitly -- the same shape as SerialStub's input side.
int netConsoleRead();
bool netConsoleAvailable();
bool isNetConsoleConnected();
