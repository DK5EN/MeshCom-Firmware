#!/usr/bin/env python3
"""Build PlatformIO environments with the Tasmota (safeboot) envs in their own, last pio call.

Why: the Tasmota platform-espressif32 fork (esp32-safeboot, esp32-S3-safeboot) runs
`_setup_certifi_env` (builder/penv_setup.py) inside the `pio run` process while it configures
its packages. That overwrites SSL_CERT_FILE, REQUESTS_CA_BUNDLE, CURL_CA_BUNDLE and
GIT_SSL_CAINFO in os.environ with PlatformIO's certifi bundle, for the rest of the process.
Behind a TLS-intercepting proxy every later registry call in that process then fails with
UnknownCA, which pio shows as an `HTTPClientError:` with an empty message. A plain `pio run`
builds the safeboot envs first (default_envs), so all application envs after them are hit.

This wrapper builds the application envs in one `pio run`, then the Tasmota envs in a second,
separate one: the CA override can no longer reach another env. CI (`pio run` in
.github/workflows/meshcom-ci.yml) is not behind the proxy and stays as it is. The application
images do not depend on the safeboot output (it is only used at upload time), so the order is
free. Every pio call goes through tools/piolock.sh.

Usage:
  tools/build_envs.py                    # every env in default_envs
  tools/build_envs.py -e ENV [-e ENV]    # the given envs only
  tools/build_envs.py --dry-run          # print the pio calls, run nothing
  tools/build_envs.py -- -t clean        # anything after -- goes to each pio call

Python 3 standard library only.
"""

from __future__ import annotations

import argparse
import configparser
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TASMOTA_PLATFORM_MARK = "tasmota/platform-espressif32"


def read_ini(path: Path) -> configparser.ConfigParser:
    cp = configparser.ConfigParser(
        interpolation=None, inline_comment_prefixes=(";",), strict=False
    )
    cp.read(path, encoding="utf-8")
    return cp


def _lines(value: str) -> list[str]:
    out = []
    for raw in value.replace(",", "\n").splitlines():
        item = raw.split(";", 1)[0].strip()
        if item:
            out.append(item)
    return out


def default_envs(cp: configparser.ConfigParser) -> list[str]:
    return _lines(cp.get("platformio", "default_envs", fallback=""))


def tasmota_envs(cp: configparser.ConfigParser) -> set[str]:
    """Envs whose own `platform` is the Tasmota fork (the safeboot envs)."""
    found = set()
    for section in cp.sections():
        if section.startswith("env:") and TASMOTA_PLATFORM_MARK in cp.get(
            section, "platform", fallback=""
        ):
            found.add(section[len("env:"):])
    return found


def plan(envs: list[str], tasmota: set[str], extra: list[str]) -> list[list[str]]:
    """pio calls in order: application envs first, Tasmota envs last and on their own."""
    app = [e for e in envs if e not in tasmota]
    tas = [e for e in envs if e in tasmota]
    calls = []
    for group in (app, tas):
        if group:
            cmd = ["pio", "run"]
            for e in group:
                cmd += ["-e", e]
            calls.append(cmd + extra)
    return calls


def main(argv: list[str] | None = None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    extra: list[str] = []
    if "--" in argv:
        i = argv.index("--")
        argv, extra = argv[:i], argv[i + 1:]
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-e", "--environment", action="append", default=[])
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args(argv)

    cp = read_ini(REPO / "platformio.ini")
    envs = args.environment or default_envs(cp)
    if not envs:
        print("build_envs: no envs (default_envs is empty, no -e given)", file=sys.stderr)
        return 2
    calls = plan(envs, tasmota_envs(cp), extra)
    rc = 0
    for cmd in calls:
        print("build_envs: " + " ".join(cmd), flush=True)
        if args.dry_run:
            continue
        # Each group runs even when the one before failed, like `pio run` over several envs.
        res = subprocess.run([str(REPO / "tools" / "piolock.sh"), *cmd], cwd=REPO, check=False)
        if res.returncode != 0:
            print(f"build_envs: exit {res.returncode}: {' '.join(cmd)}", file=sys.stderr)
            rc = rc or res.returncode
    return rc


if __name__ == "__main__":
    sys.exit(main())
