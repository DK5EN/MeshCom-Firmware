// hn_upload.h -- decision helper for the gateway upload of received HN reports.
//
// A HN neighbour report ('@' to "HN", max_hop 0) says whom its sender hears. A
// gateway passes the received frame on to the server unchanged.
//
// Platform-neutral on purpose: compiled into the native suite.
#pragma once

#include <string.h>

// true = a gateway passes this received HN report on to the server.
//   server_link_alive    gwLinkServerAlive(); it carries the gateway role, and
//                        without it every node with WiFi would upload on ESP32
//   source_unconfigured  factory call: the HN branch runs before OnRxDone's
//                        general drop of those frames
//   source_path          HN is never relayed, so a comma (or no path at all)
//                        means the frame is not a report as sent
inline bool hnShouldUpload(bool server_link_alive, bool source_unconfigured, const char *source_path)
{
    if(!server_link_alive || source_unconfigured)
        return false;
    if(source_path == nullptr || source_path[0] == '\0')
        return false;
    return strchr(source_path, ',') == nullptr;
}
