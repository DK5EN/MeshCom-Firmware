#!/usr/bin/env python3
"""size.py: count the lines of this folder's own code and fail over a ceiling.

  variants/linux_node/tools/size.py

Counted are the lines of every .h, .cpp, .py and .ini file below variants/linux_node and of tools/check,
without checks/ and meshes/. Every such file belongs to exactly one row; a file in no row fails the count,
so a new folder cannot grow unseen. A row that passes its ceiling is not answered by a higher number
here: stop, look for the simpler way, report.
"""
import sys
from pathlib import Path

FOLDER = Path(__file__).resolve().parents[1]
COUNTED = (".h", ".cpp", ".py", ".ini")
LEFT_OUT = ("checks", "meshes")
# row: (ceiling or None, the paths it holds, relative to variants/linux_node)
ROWS = {
    # 1855 and the node layer's 3600 since the page settings an online node stores at its start (13
    # lines) did not fit 1850 and 3500; 1858 since a serial port that cannot be opened is named (1 line)
    # and the hardware address is written checked and synced (2 lines). The net part's 825 and the node
    # layer's 3623 since the node drops what it sent to itself (26 lines did not fit 800 and 3600). The core's 1924
    # since a GPS device that comes late or comes back is opened (26 lines), its line follows the speed MeshCom
    # asks for, and a feed that starts after MeshCom's search is looked for again (40 lines); the net part's 831
    # since UDP can have an address of its own (6 lines); the node layer's 3695 for all. All are limits, not targets.
    "core": (1924, ("core/", "configuration.h")),
    "net": (831, ("net/",)),
    "store": (550, ("store/",)),
    "radio": (205, ("radio/",)),
    # 260 since the unit checks of air, store and net name their files and flags in native_softnode: no
    # product code. It does not rise again without cutting first.
    "build": (260, ("platformio.ini", "build.py")),
    "air and cable": (1350, ("air/",)),
    # 320 since the runner takes away no folder it did not make, ends its programs at SIGTERM and never
    # waits for the end of a line.
    "runner": (320, ("tools/run_mesh.py",)),
    "fetch helper": (40, ("tools/fetch_pin.py",)),
    "check tools": (None, ("tools/check", "tools/size.py")),
}
NODE_LAYER = (3695, ("core", "net", "store", "radio", "build"))


def count(folder):
    """Lines per row, and the counted files that belong to no row."""
    lines = dict.fromkeys(ROWS, 0)
    homeless = []
    for path in sorted(folder.rglob("*")):
        name = path.relative_to(folder).as_posix()
        counted = path.suffix in COUNTED or name == "tools/check"
        if not counted or not path.is_file() or set(name.split("/")) & set(LEFT_OUT):
            continue
        rows = [row for row, (_, paths) in ROWS.items() if name.startswith(paths)]
        if len(rows) != 1:
            homeless.append(name)
            continue
        with open(path, encoding="utf-8", errors="replace") as text:
            lines[rows[0]] += sum(1 for _ in text)
    return lines, homeless


def faults(lines, homeless):
    found = [f"{name}: belongs to no row of size.py" for name in homeless]
    found += [f"{row}: {lines[row]} lines, ceiling {ceiling}"
              for row, (ceiling, _) in ROWS.items() if ceiling is not None and lines[row] > ceiling]
    node_layer = sum(lines[row] for row in NODE_LAYER[1])
    if node_layer > NODE_LAYER[0]:
        found.append(f"node layer: {node_layer} lines, ceiling {NODE_LAYER[0]}")
    return found


def main():
    lines, homeless = count(FOLDER)
    for row, (ceiling, _) in ROWS.items():
        print(f"{row:14} {lines[row]:5}  {'ceiling ' + str(ceiling) if ceiling else 'no ceiling of its own'}")
    print(f"{'node layer':14} {sum(lines[row] for row in NODE_LAYER[1]):5}  ceiling {NODE_LAYER[0]}")
    found = faults(lines, homeless)
    for fault in found:
        print("OVER " + fault)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
