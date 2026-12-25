# Command unification: RM1 grammar as the canonical layer over the `--` console

Status 2026-12-25: concept, open point CMD-UNIFY in `docs/BACKLOG.md`, parked. The command table it asked for on the
console side exists (`src/commands/cmd_table.h`, one row per command name). The RM1 side is unchanged: RM1 has its own
list (`RM_COMMAND_LIST`, `src/rm_commands.h`, 28 commands) and still runs console strings and reads the state back
(`runConsole()` in `src/rm_runtime.cpp`). There is no `--cmd` entry.

## Goal

- Every `--` string keeps working, with the same effect and the same output.
- RM1 is the canonical grammar: lower-case noun, `noun on|off`, a bare read/write verb reads, replies are
  `ok key=value ...` or `err <token>`.
- One executor per logical command. RM1 and the console call the same setter, which validates once and returns a
  result.
- One registry: every verb, its shape, the surfaces it is allowed on and its frozen legacy spellings. The RM1
  allowlist stays a positive, explicit subset; no verb becomes remotely reachable unless the operator adds it.
- One console entry `--cmd <verb> [args]` that runs the RM1 executor locally without HMAC, so that every verb can be
  tested without a radio.

## Decided (default answers to the five open questions)

| Question                        | Answer                                                                                        |
| ------------------------------- | --------------------------------------------------------------------------------------------- |
| Name of the console entry       | `--cmd <verb>`; bare verbs would collide with `--pos`, `--mh`, `--mbox` and `--maxhop`        |
| Console validation              | tighten to the RM1 rules (name/text characters, altitude range, no set position while GPS on) |
| Lowest transmit power           | settled since: no board takes less than 1 dBm                                                 |
| How much of the console to move | only the commands behind an RM1 verb                                                          |
| More RM1 write commands         | no; every added one is a security decision                                                    |

## Where RM1 and the console differ

Found 2026-10-12, not rechecked one by one. Recheck a row before working on it.

| Topic               | RM1                                                 | `--` console                                              |
| ------------------- | --------------------------------------------------- | --------------------------------------------------------- |
| name, APRS text     | strict character set, `err text`                    | normalises and truncates                                  |
| position            | one write `pos lat lon alt`, `err gps` while GPS on | three commands `--setlat/--setlon/--setalt`, no GPS check |
| LED                 | `led on\|off\|flash`, runtime override              | `--board led`, stored                                     |
| charge LED          | `chgled auto\|on\|off`, runtime only                | `--charge led on\|off`, stored                            |
| max hops            | read only                                           | `--maxhop <n>` writes                                     |
| heard list, mailbox | paged, `key=value`                                  | `--mh`, `--mbox` dump lines that clients parse            |
| reads               | `status`, `radio`, `sens`, `txq`                    | no console twin with the same content                     |
| result              | `ok` / `err <token>`                                | free text, `[TAG];...` or nothing                         |

## Steps

1. Grow the RM1 list into the registry, move the RM1 executor (`rm_runtime.cpp`, `rm_exec_read.cpp`,
   `rm_exec_write.cpp`) behind one transport-free call and add `--cmd`. No behaviour change for any `--` string.
2. Setters per family that return a result; RM1 stops using `runConsole()` and the read-back.
3. Apply the decisions above, each with a test that fails before; let `tools/remote_cmd.py` and the web page read
   shapes and ranges from the registry.
4. Generate the command help and reference from the registry and compare on the bench: the same verb over `--cmd`
   and over LoRa returns the same text.

## Ways into the parser

| Way in                                  | What limits it                                         |
| --------------------------------------- | ------------------------------------------------------ |
| USB serial                              | nothing beyond the `--` prefix                         |
| Net console TCP 2323 (ESP32)            | HMAC login when `node_passwd` is set                   |
| Bluetooth phone text frame `0xA0`       | BLE PIN when `bt_code` is set                          |
| Web page, `manualcommand` and settings  | web password when `node_webpwd` is set                 |
| Web and T-Deck buttons, hardware button | fixed command strings                                  |
| Local send with a leading `--` or `-`   | run as a command                                       |
| LoRa `{MCP}`                            | keyed switch, builds only `--setout`                   |
| LoRa / server `RM1` message             | `--remotemgmt`, password, HMAC, counter, allowlist     |
| Timers inside the firmware              | fixed commands (`--pos`, `--wx`, `--display off`, ...) |

Extern-UDP can ask for a register, which runs a fixed command from a table (`src/extudp_functions.cpp`). Text from
Extern-UDP or KISS is not run as a command.

## Names that others depend on

Renaming one of these breaks something outside this repository:

- the phone app: `--info`, the connect requests (`--seset`, `--wifiset`, `--nodeset`, `--wx`, `--pos`, `--aprsset`,
  `--io`, `--tel`, `--analogset`, `--conffin`), `--getset`, `--settz`, `--mh`;
- store-node clients: `--store*`, `--mbox`;
- Extern-UDP and KISS clients: `--extudp`, `--extudpip`, `--kiss`, `--aprsmc`, `--passwd`;
- remote management clients: all RM1 names, `--remotemgmt`;
- web API users: the `setparam` keys and the update functions.

The bench and INSTRUMENT commands are used only by tools in this repository.
