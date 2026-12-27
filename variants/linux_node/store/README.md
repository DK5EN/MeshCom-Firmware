# store: the saved settings of one node

MeshCom keeps everything it saves in `Preferences` (NVS on the board). At the pin the headless firmware
uses no file system at all: SPIFFS and SD appear only for the T-Deck boards. So this part is `Preferences.h`
and the one `nvs.h` call, nothing else.

## Where the settings are
`<node folder>/nvs/<namespace>.txt`, one text file per namespace (`Credentials.txt`, `Counters.txt`,
`RmNodes.txt`, `meshcom_time.txt` ...), mode 600. One line per key, keys sorted, so the same settings give the
same file:

    <type> <key> <value>
    end <number of keys>

Types: `i8 u8 u16 i32 u32 flt dbl str blob`, the ones that this node's firmware files use. Integers are
decimal, `flt` and `dbl` are written with enough digits to come back bit for bit (a NaN: as a NaN), `blob` is
hex. In a `str` the value is the rest of the line as it is (UTF-8, spaces at the ends count); only `\\`, `\n`,
`\r` and `\xHH` (other control bytes) are escaped. On the board a saved string ends at its
first NUL byte: `putString` stores up to it here too, and a file with a NUL byte in a line or `\x00` in a
`str` is refused.
A person or LHPC can read and write these files while the node is stopped.

## Safe against a power cut
- A namespace reaches the disk at `end()`, whole: new file `<namespace>.txt.tmp`, sync, rename over the old
  file, sync of the folder. After a cut the folder holds the old file or the new one, complete. All puts
  between a `begin()` and its `end()` arrive together or not at all: while an object has the namespace open
  to write, the `end()` of another object saves nothing; the last writer's `end()` saves.
- A new node makes the folder `nvs` at its first start. Every start syncs the node folder before it reads a
  setting, so the new folder is on the disk too; when that fails the node does not start.
- Nothing is written when nothing changed (a put of the value that is already there changes nothing).
- A leftover `<namespace>.txt.tmp` of a cut save is removed at the next start, after every file was read.
  Other `.tmp` files in the folder stay.
- All files are read and checked at the first use. A file that does not read as written (cut off, unknown
  type, value that does not fit, key twice, wrong count in the end line) stops the node with exit code 78
  and a message that names file and line; nothing is overwritten. A settings folder that cannot be listed
  (a failing disk) stops it in the same way. Starting with factory settings instead would put a node
  without its callsign on the air and destroy the rest of the file at the next save.
- A failed save (disk full) is logged; the values stay in memory and the next `end()` that saves tries again.

## Like the board, and where not
- Like NVS: namespace and key names have 1 to 15 characters; a read-only `begin()` of a namespace that does
  not exist fails; a namespace opened read-write exists from then on, also empty; every put returns the
  bytes stored (0 = refused, or an empty string or blob, which is stored); a get of a missing key or of
  another type returns the default; namespaces are shared by every `Preferences` object of the process.
- Stricter than NVS: a namespace name is a file name (letters, digits, `_`, `-`), a key has no space or
  control character. The firmware's names all fit.
- Different: on the board each put is committed at once, here at `end()`. At the pin every `begin()` in the
  files the node is built from has its `end()` in the same function, so nothing stays open;
  `checks/prefs_pairs.py`, a line scan of those files, looks at that in every check run. No size limit:
  the disk is the limit (see STUBS.md for the storage figures).
- The node stands still during a save: no other task runs, simulated time does not move. Measured on this
  PC (btrfs on RAID 1): 0.1 to 0.3 s per save. The firmware saves on settings changes and counters, not per
  message.
- Two nodes on one folder are not handled here: the folder's lock belongs to the core.

## Proof
`tools/check quick` runs all three:
- `test/test_softnode_store` (one program of `pio test -e native_softnode`, 15 checks, under a minute): the
  store without the firmware. Restart, removed and cleared keys stay gone, same values write nothing, cut
  before the save, 100 rounds of `kill -9` and 20 of SIGTERM during saves (the file always reads and holds
  one generation, never an older one), refused files, a failed save, a full disk, the interface cases
  before and after a restart, the same on a folder in memory. With the temporary folder in memory the
  kill rounds end as "skipped": set TMPDIR to a folder on a disk.
- `checks/store.py` (5 checks, about 30 s): the same inside the built node. The firmware's `--setcall`
  reaches `Credentials.txt` and survives a hard stop, an edited file is used, a file with a few keys is
  used, a second folder has its own settings, a damaged file stops the node at the firmware's first read of
  its settings and stays untouched. The firmware prints its answer before it saves: a cut between the two
  keeps the old settings, complete.
- `checks/prefs_pairs.py` (about 4 s): a line scan of the sources the node is built from finds no `begin()`
  without its `end()` in the same function. It is no parser; its first lines say what it does not see.

A kill is not a pulled plug: that the file itself is synced before the rename shows only on a PC that
loses power.
