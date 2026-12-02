# FAQ: Node does not connect to the home router, but works with the phone hotspot

**Short answer:** most likely the router requires WPA3 or PMF. The MeshCom firmware connects with
WPA2 only. Set the router's 2.4 GHz network to "WPA2-PSK" or "WPA2/WPA3 mixed" and the node
connects.

Field case 2026-12-01: Heltec V3, ZTE router with split SSIDs (`ZTE_XXXXXX_2.4G` and
`ZTE_XXXXXX_5G`). No connection to the router; the phone hotspot worked straight away. Root cause
not yet confirmed by a console log.

## Why WPA3 does not work

- The firmware switches PMF (Protected Management Frames) off before it connects
  (`WIFI_SAE_POLICY 1`, `src/udp_functions.cpp`). Without PMF the ESP32 authenticates with
  WPA2-PSK.
- Reason: on the bench router (WPA2/WPA3 transition mode) the WPA3-SAE login failed in 24 of 24
  starts, WPA2-PSK succeeded in 24 of 24 (`docs/wifi-findings-20260829.md`).
- The consequence: a router set to "WPA3 only" or "PMF required" rejects the node.
- Newer Wi-Fi 6 routers (ZTE and others with separate `_2.4G` / `_5G` SSIDs) often offer or
  default to WPA3. Phone hotspots almost always run WPA2 or the mixed mode, so they work.
- This applies to upstream and every fork release since September 2026.

## Other causes, most likely first

| Cause               | What to check                                                                                                                                          |
| ------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Typo in the SSID    | The SSID is case-sensitive. ZTE suffixes are hex: `0` is a zero, not the letter O. Phone apps like to capitalise the first letter.                     |
| Router radio mode   | The ESP32 speaks 802.11 b/g/n on 2.4 GHz only. "802.11ax only" or a 5 GHz-only SSID locks it out. Channels 1-13 are fine.                              |
| Password            | Typo, a trailing space, or more than 63 characters.                                                                                                    |
| Router restrictions | MAC filter, client limit, guest network isolation.                                                                                                     |
| Signal              | The node is too far from the router. The diagnostic scan in the console log shows the channel and RSSI of the configured SSID (from the second start). |

## How to diagnose

Connect the node over USB, open the console and restart it. Look for:

```
[WIFI];event;disconnected;reason;N
```

| Reason `N` | Meaning (ESP-IDF 4.4)            | Points to                                       |
| ---------- | -------------------------------- | ----------------------------------------------- |
| 15, 204    | Handshake timeout                | Wrong password                                  |
| 201        | No AP found                      | SSID typo, 5 GHz only, radio mode, out of range |
| 2, 202     | Authentication expired or failed | WPA3 / PMF required                             |

The mapping of a WPA3-only router to a specific reason code has not been checked on hardware. The
log decides.

## Fix

In the router menu under WLAN 2.4 GHz:

1. Security: "WPA2-PSK" or "WPA2/WPA3 mixed". If PMF is a separate option, set it to "optional",
   not "required".
2. Radio mode: b/g/n or "mixed", not "ax only".
3. Re-enter SSID and password on the node (`--setssid`, `--setpwd`) and check the spelling.

A firmware build with WPA3 exists as a build flag (`WIFI_SAE_POLICY=2`, SAE with H2E). It is
untested in the field and is not the default.
