#!/usr/bin/env python3
"""APP-SENS-01: what a real node tells the phone about its sensors, over BLE and over AppLink.

Reads the registers SE, S1 and W as the app does, switches sensors on that are not fitted (they must show up as
failed, VBAD), reads again, and puts the switches back. Writes one JSON line per state for the replay in the app
(Meshcom-MobileApp, src/test/app-sens). Sends nothing over LoRa.

  app_sens_capture.py --node DK5EN-92=dk5en-92.local --out FILE [--ble]
"""

from __future__ import annotations

import argparse
import json
import sys
import time

from mc5_app_bench import App, connect

# command name -> key of its switch in SE / S1, bits of VOK / VBAD that must turn bad (src/sens_valid.h)
SWITCHES = {"bmp": ("SE", "BMP"), "uv": ("S1", "UV"), "ina226": ("S1", "INA226")}
REGISTERS = ("SE", "S1", "W")


class Tap:
    """Sits between the link and App, keeps every JSON register of the node."""

    def __init__(self, link) -> None:
        self.link, self.seen = link, {}

    def recv(self, timeout: float):
        got = self.link.recv(timeout)
        if got and got[0] == "binary" and got[1][:1] == b"\x44":
            body = got[1]
            text = body[body.find(b"{") : body.rfind(b"}") + 1].decode("utf-8", "replace")
            try:
                typ = json.loads(text).get("TYP")
            except ValueError:
                print(f"broken JSON: {text[:80]}", file=sys.stderr)
            else:
                self.seen[typ] = (time.time(), text)
        return got

    def __getattr__(self, name: str):
        return getattr(self.link, name)


def read(app: App, tap: Tap) -> dict[str, str]:
    t0 = time.time()
    for _ in range(3):
        for cmd in ("--seset", "--wx"):
            app.cmd(cmd)
            time.sleep(1.5)
        if all(tap.seen.get(r, (0, ""))[0] >= t0 for r in REGISTERS):
            return {r: tap.seen[r][1] for r in REGISTERS}
    raise SystemExit(
        f"{app.call}: no answer for {[r for r in REGISTERS if tap.seen.get(r, (0, ''))[0] < t0]}"
    )


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("--node", required=True, help="CALL=HOST")
    ap.add_argument("--out", required=True)
    ap.add_argument("--ble", action="store_true")
    a = ap.parse_args()
    call, host = a.node.split("=")
    app = connect(call, host, a.ble)
    tap = Tap(app.ws)
    app.ws = tap
    way = "ble" if a.ble else "applink"
    time.sleep(4)
    before = read(app, tap)
    regs = {r: json.loads(t) for r, t in before.items()}
    # --bmp on switches a BME280 off: only where none of the two is on
    skip = {"bmp"} if regs["SE"].get("BME") else set()
    todo = [
        c for c, (reg, key) in SWITCHES.items() if c not in skip and regs[reg].get(key) is False
    ]
    rows = [("before", before)]
    try:
        for c in todo:
            app.cmd(f"--{c} on")
            time.sleep(2)
        time.sleep(5)
        rows.append(("switched-on-not-fitted", read(app, tap)))
    finally:
        for c in todo:
            app.cmd(f"--{c} off")
            time.sleep(2)
    after = read(app, tap)
    rows.append(("after", after))
    with open(a.out, "a") as f:
        for name, r in rows:
            f.write(
                json.dumps({"id": f"{call}-{way}-{name}", "msgs": [r[k] for k in REGISTERS]}) + "\n"
            )
            w = json.loads(r["W"])
            print(f"{call} {way} {name}: VOK={w.get('VOK')} VBAD={w.get('VBAD')}")
    back = {r: json.loads(t) for r, t in after.items()}
    # every switch of the node must be as before, not only the ones used here
    wrong = [
        k
        for r in ("SE", "S1")
        for k, v in regs[r].items()
        if isinstance(v, bool) and k[-1] != "F" and back[r].get(k) != v
    ]
    print(
        f"{call} {way}: switched {todo}, " + (f"NOT RESTORED {wrong}" if wrong else "all restored")
    )
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
