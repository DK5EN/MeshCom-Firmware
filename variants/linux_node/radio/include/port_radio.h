// Node side of the radio seam on Linux (see ../SEAM.md).
//
// MeshCom's own external-radio code (src/esp32/external_radio_glue.cpp, unchanged) wants the bridge address
// as compile-time values and opens a TCP socket to it. This header, given to the compiler with `-include`,
// hands it a fixed placeholder address; port_radio sends that one connection to where the node's settings say:
//   radio=unix:<path>            the simulated air (replay needs a Unix socket)
//   radio=tcp:<ipv4>:<port>      our bridge to a real radio, or the air in real time
//   radio_password_file=<path>   optional; same file rule as the bridge's --password-file
// (--radio=... or a line in <dir>/node.conf; no radio= means the node runs without a radio.)
#ifndef PORT_RADIO_H
#define PORT_RADIO_H
#ifdef __cplusplus

extern "C" void port_radio_init(void);   // main(): once, after port_init() and before setup()
extern "C" void port_radio_loop(void);   // main(): after each pass of loop()
const char* port_radio_password();      // "" = open mode (no password)

#define EXTERNAL_RADIO_HOST     "0.0.0.1"   // the placeholder: never a real destination
#define EXTERNAL_RADIO_PORT     1
#define EXTERNAL_RADIO_PASSWORD port_radio_password()
#endif
#endif
