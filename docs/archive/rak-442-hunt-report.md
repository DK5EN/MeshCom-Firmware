# RAK4631 with Ethernet on v4.42a: test matrix, findings, leads

> Archive, not maintained. Reports are named by their ticket. Open points: `docs/BACKLOG.md`, RAK-442, LFS-RENAME-01, UPD-CHAIN-01.
>
> Added 2027-01-02, 15:00: P-0662 is solved on the same v4.42a. The owner flashed it again, switched the web server off and on over Bluetooth and
> restarted. Which of the three steps helped is not known, so the cause stays open.
> P-0664 is solved by a power cycle. Before it, Bluetooth connected but the settings download timed out. With ping alive and page and gateway gone, this
> fits a hung main program (lead 7), not lead 1: a power cycle does not change the network mode. What made it hang is not known.

State: 2027-01-02, midday. Bench node: DK5EN-90 (RAK4631 + RAK13800, W5100S), DHCP in a home LAN,
test server TT, 2 dBm. Official files are the GitHub release files of v4.41a and v4.42a. Older
versions were built from the upstream source, because no release files older than v4.41a exist.

## Short version

- The two reports could not be reproduced. A normal update to v4.42a keeps settings, Ethernet,
  gateway link and web page in every run.
- One likely cause for the gateway of P-0664 (4.40 to 4.42): a node on DHCP with a 44.x address and
  no stored network mode now uses the Internet server. Read from the code, not tested on hardware.
- One real fault in the settings storage: a save can fail in the first boot after a new file is
  created, and changes made in that boot are lost. Seen on 4.40a and 4.42a, not in the reporters'
  update step.
- Storage overflow is ruled out: 74 of 224 blocks in use on a fresh 4.42a setup.

## The reports

| Report | From  | Symptom                                                                           |
| ------ | ----- | --------------------------------------------------------------------------------- |
| P-0662 | 4.41a | Ping answers, Bluetooth works, web page not reachable. Address by DHCP.           |
| P-0664 | 4.40  | Gateway gone from the dashboard, ping answers, page not reachable. UF2, no erase. |

A ping does not show that the firmware runs: the network chip answers by itself.

## Test matrix

All on DK5EN-90, flashed over USB without erase unless stated.

| #   | Start state                                 | Step                                    | Settings | Ping | Page | Gateway | Result                                           |
| --- | ------------------------------------------- | --------------------------------------- | -------- | ---- | ---- | ------- | ------------------------------------------------ |
| 1   | fork build, long history                    | official 4.41a                          | kept     | yes  | yes  | yes     | OK                                               |
| 2   | official 4.41a                              | official 4.42a                          | kept     | yes  | yes  | yes     | OK                                               |
| 3   | official 4.42a                              | page in headless Chrome, 3 runs         | -        | yes  | yes  | yes     | full page; 1 of 3 files refused, retried, loaded |
| 4   | official 4.42a                              | page in headless Firefox, 3 runs        | -        | yes  | yes  | yes     | full page                                        |
| 5   | official 4.42a                              | 3 files in parallel with curl, 8 rounds | -        | yes  | part | yes     | 1 of 3 refused every round (known limit)         |
| 6   | official 4.42a                              | 47 page loads during 11 transmissions   | -        | yes  | yes  | yes     | all answered, no stall                           |
| 7   | fork build, gateway off, web on             | 5 restarts                              | kept     | yes  | yes  | off     | 1 of 5: link late, address and page after 45 s   |
| 8   | official 4.42a                              | full wipe (`--cleanflash`)              | factory  | no   | no   | off     | expected: Ethernet is not started                |
| 9   | wiped 4.42a                                 | fresh setup, no restart                 | set      | no   | no   | no      | Ethernet stays off until a restart               |
| 10  | wiped 4.42a, fresh setup                    | restart                                 | kept     | yes  | yes  | yes     | OK                                               |
| 11  | formatted storage, 4.35g (Oct 2025), web on | page on 4.35g                           | -        | yes  | yes  | off     | OK                                               |
| 12  | 4.35g configured                            | official 4.42a directly                 | factory  | no   | no   | off     | settings reset (old file layout); 1 save lost    |
| 13  | formatted storage, 4.35v (Sep 2026), web on | first 4.40a (move to the named store)   | kept     | yes  | yes  | off     | save fails in this boot; change lost             |
| 14  | first 4.40a, after a restart                | last 4.40, gateway on                   | kept     | yes  | yes  | yes     | OK                                               |
| 15  | last 4.40, gateway and web on               | official 4.42a directly                 | kept     | yes  | yes  | yes     | OK; a changed setting survives a restart         |

Not tested yet: 4.41a to 4.42a on clean-history storage; gateway with a silent server; fixed IP
on 4.42a in this round (tested the day before: OK); a node on HAMNET; page A/B on 4.41a in Chrome.

## Answers to the first questions

- Fixed IP lost? No. Fixed IP needs address, mask and gateway; the rule is the same in 4.40a,
  4.41a and 4.42a, and the values were kept in the update.
- Hardware assignment changed? No. Same Ethernet library and pins in 4.41a and 4.42a.
- Flash changes that wipe settings? Not from 4.40a or 4.41a. Only a settings file from before
  August 2026 (old layout) is reset, as in test 12.
- Security fixes that block access? No. The web login exists since 4.41a and only applies with a
  web password set.
- MTU? Unchanged since 4.41a (default 1280, up to 1500).
- More sockets? No. Same four users of the chip's four sockets as in 4.41a.
- Code removed that is needed? The automatic HAMNET choice for DHCP nodes (see lead 1) and a CPU
  power mode call (lead 5).

## Findings

1. **Server choice on DHCP with a 44.x address.** The first 4.40a used the HAMNET server when the
   own address was 44.x. Since 15 October 2026 a node that never stored a network mode uses the
   Internet server on DHCP; only fixed-IP nodes kept the old rule. Such a gateway has an address,
   answers ping and never reaches its server. Also in 4.41a.
2. **Settings save can fail.** The firmware writes a temporary file and renames it. On freshly
   formatted storage the rename failed in the first boot (4.40a, 4.42a), the save was reported as
   lost, and a changed setting was gone after the restart. After one restart saving worked again.
   Suspected cause: a fault in the file system library when a directory block has to grow.
3. **Switching web server or gateway on does not start Ethernet** on a node where it was off at
   boot. A restart is needed. Same in 4.41a.
4. **The full wipe keeps unknown files** from older firmware.
5. **Only two browser connections** are free with gateway, web and AppLink on. Browsers retry, so
   the page still loads. Same in 4.41a.
6. **`--dfu` did not enter the bootloader drive** on the bench RAK with the official 4.42a.

## Leads, most likely first

| #   | Lead                                                        | Fits                   | How to confirm                                         |
| --- | ----------------------------------------------------------- | ---------------------- | ------------------------------------------------------ |
| 1   | DHCP + 44.x + mode never set: Internet server is used       | P-0664                 | `--info` line NET MODE; `--setnet auto` brings it back |
| 2   | Web server switch is off, gateway on                        | P-0662                 | app screenshot or `--info`                             |
| 3   | Settings save failed in the update boot                     | either, unproven       | boot log lines `flash.save`, `flash.fail`              |
| 4   | Server does not answer: new port every 3 to 30 minutes      | P-0664, unproven       | 45 minute bench run with a silent server               |
| 5   | CPU power mode call removed in December                     | unproven               | A/B build                                              |
| 6   | Firmware age limit with a wrong future date (GPS, RTC, NTP) | LoRa silence, unproven | `--info` after the fault                               |
| 7   | Firmware hangs (no watchdog on the RAK)                     | ping yes, rest no      | no answer on USB console before a restart              |

## How reporters can help

Before any restart, over USB (115200 baud, DTR on, log to a file), one command at a time:

- `--info`: switches, address, NET MODE, server state.
- `--ethstat`: link and address history.
- `--dumpsettings`: stored settings and the list of files (passwords are masked; check before
  sending).
- Then one restart with the log running for three minutes. Lines with `flash.`, `eth.`, `gw.` and
  `sys.` matter.
- Also: DHCP or fixed address, Internet or HAMNET, which server, previous version with its build
  date, other modules on the base board, browser and its exact message.

## Workarounds

- Page missing, ping works: `--webserver on` (app or USB), then restart. Use `http://`, not
  `https://`. Close other tabs that show the node.
- Gateway on HAMNET not on the dashboard: `--setnet auto` (or `--setnet hamnet`), node restarts.
- After any first boot of a new version: restart once before changing settings, then check with
  `--info` that a change is still there after another restart.
- Settings look wrong: restart once more; if still wrong, set them again and send the log.
- Going back to the previous version is possible with the old UF2 file.
- AppLink not used: `--applink off` frees one connection for the browser.

## Prevention

- Update tests on hardware from every version still in the field, on storage with a clean history,
  not only on a bench node with months of test builds. The helpers for that exist now.
- A host test of the file system library with the firmware's save sequence.
- A failed save must be visible to the user, and the first boot after an update should report
  "settings kept, N fields" in `--info`.
- A test for every server choice: mode, own address, DHCP or fixed, per platform.
- A hardware watchdog on the RAK, so that a hang ends in a restart.
- Keep official release files for older versions downloadable, so that update paths can be tested.
- A short "after the update" check in the manual: page, gateway, one setting change.

## Update, 2027-01-02 13:40

More tests:

| #   | Start state                                              | Step                           | Result                                                             |
| --- | -------------------------------------------------------- | ------------------------------ | ------------------------------------------------------------------ |
| 16  | clean-history node on official 4.41a, gateway and web on | official 4.42a (P-0662's step) | OK: settings, address, gateway, page; no save problem, 3 restarts  |
| 17  | official 4.42a, fixed IP, server never answers           | 46 minutes                     | page 95 of 95, ping always, 4 port changes, no hang, LoRa receives |
| 18  | file system library on the Mac, RAK geometry             | the firmware's save sequence   | save fault reproduced, see below                                   |

The save fault, reproduced without hardware (LittleFS 1.6, 128-byte blocks, 224 blocks):

- Trigger: a new file is created through "write temporary file, rename", and the directory has to
  grow for the new name. The rename then reports "no space" although it worked.
- Until the next restart every settings save is lost. Each lost save leaves a hidden temporary
  file of the size of the settings store (about 18 blocks).
- 8 lost saves fill the storage to 208 of 224 blocks, 11 fill it completely.
- After the restart the leftovers go away one per save. For a while the settings file holds two
  records in a row (4074 instead of 2037 bytes).
- 4.42a creates one new file in its first boot (`/alt_mig`). Whether that boot hits the trigger
  depends on the fill of the last directory block: 8 of 41 layouts in the simulation.
- Not shown: that this leads to "page gone, gateway gone". The two clean-history nodes on the
  bench did not hit the trigger in their 4.42a update.

Lead 4 (silent server, port change) is closed by test 17. Lead 3 is now the main open lead. A
hardware run that shifts the directory fill until the first 4.42a boot hits the trigger is in
progress.

Extra workaround from this: after the first start of a new version, restart the node once more
before changing any setting. Extra item for reporters: the first 200 lines of the USB log after a
restart; lines `flash.save why=rename` or `flash.fail` show this fault.

## Update, 2027-01-02 14:15

| #   | Start state                                                      | Step                         | Result                                                                                    |
| --- | ---------------------------------------------------------------- | ---------------------------- | ----------------------------------------------------------------------------------------- |
| 19  | clean-history 4.41a state, one extra small file in the directory | first boot of official 4.42a | trigger hit on real firmware: `flash.save why=rename`, then `rename_false` for `/alt_mig` |
| 20  | same boot                                                        | two setting changes          | both stored; no lost save in this layout                                                  |

So the trigger is reached by the 4.42a update with a directory that differs by one small file,
but in this layout the later saves still worked. Lost saves need a further layout condition that
the simulation shows and this run did not meet. The fault stays real and unproven as the cause of
the two reports.

Bench node DK5EN-90 is restored (fork build, settings identical to the baseline).
