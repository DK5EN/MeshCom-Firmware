#!/usr/bin/env python3
"""Command golden rig (CMD-TABLE-01): runs the real commandAction() of the firmware on the Mac and compares what every
command does with the recorded transcripts in golden/.

    python3 test/cmd_golden/rig.py check                    # all profiles; exit 1 on any difference
    python3 test/cmd_golden/rig.py check -p rak4631 -k beep # one board, only cases that contain "beep"
    python3 test/cmd_golden/rig.py build                    # compile and link only
    python3 test/cmd_golden/rig.py cover                    # line coverage of the command code (reference board)
    python3 test/cmd_golden/rig.py asan                     # the corpus under ASan and UBSan
    python3 test/cmd_golden/rig.py record                   # write golden/ -- never to make a refactoring pass
    python3 test/cmd_golden/rig.py stubs                    # regenerate inc/ after a command calls something new

--root DIR takes src/ and variants/ from another tree (an older commit, a mutant); rig, corpus and golden stay the ones
here. --build DIR gives a second run its own object files. Needs clang and the libraries in .pio/libdeps; it does not
start pio, so it can run next to a pio build.
"""

from __future__ import annotations

import argparse
import concurrent.futures as cf
import difflib
import os
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
REFERENCE = "heltec"

# firmware modules compiled for real; everything else the commands call is a logging stub
REAL = (
    "aprs_is_format charset_filter radio_units regex_functions Regexp tz_rule settings_sanitize gw_servers country_profile "
    "lowpower_profile msgstore mc_board_id gpio_control blocked_calls gw_link_status pin_board"
).split()

_ESP32 = ["-DESP32=1", "-DARDUINO_ARCH_ESP32=1", "-DENABLE_LTR390", "-DENABLE_WIND"]


@dataclass(frozen=True)
class Profile:
    variant: str
    defines: list[str] = field(default_factory=list)
    u8g2: int = 1
    base: str = REFERENCE  # the profile its golden is stored against


_HELTEC = [*_ESP32, "-DCONFIG_IDF_TARGET_ESP32S3=1", '-DBOARD_HELTEC_V3="heltec_v3"']
_RAK = ["-DNRF52_SERIES=1", "-DNRF52840_XXAA=1", '-DBOARD_RAK4630="RAK4630"', "-DDISABLE_NET_CONSOLE",
        "-DHAS_NRF_ETH=1", "-Isrc/nrf52"]
_TDECK = [*_ESP32, "-DCONFIG_IDF_TARGET_ESP32S3=1", "-DBOARD_HAS_PSRAM=1", "-DLV_CONF_INCLUDE_SIMPLE",
          '-DBOARD_T_DECK_PLUS="tdeck-plus"', "-Ilib/lvgl", "-DLV_USE_ASSERT_NULL=0"]
PROFILES = {
    "heltec": Profile("heltec_wifi_lora_32_V3", _HELTEC),
    "tbeam": Profile("ttgo_tbeam", [*_ESP32, "-DCONFIG_IDF_TARGET_ESP32=1", '-DBOARD_TBEAM="tbeam"']),
    "rak4631": Profile("wiscore_rak4631", _RAK),
    "tdeck": Profile("t_deck_plus", _TDECK, u8g2=0),
    "connect_pro": Profile("LilyGo_T_Connect_Pro", [  # Ethernet, relay, TFT
        *_ESP32, "-DCONFIG_IDF_TARGET_ESP32S3=1", "-DBOARD_HAS_PSRAM=1", '-DBOARD_T_CONNECT_PRO="connect"'], u8g2=0),
    "paper": Profile("wireless-paper", [  # e-paper
        *_ESP32, "-DCONFIG_IDF_TARGET_ESP32S3=1", '-DBOARD_WIRELESS_PAPER="paper"'], u8g2=0),
    "t114": Profile("heltec_t114", [  # nRF52 without Ethernet, TFT
        "-DNRF52_SERIES=1", "-DNRF52840_XXAA=1", '-DBOARD_RAK4630="RAK4630"', '-DBOARD_HELTEC_T114="T114"',
        "-DDISABLE_NET_CONSOLE", "-DHAS_NRF_ETH=0", "-Isrc/nrf52"], u8g2=0, base="rak4631"),
    "heltec_instr": Profile("heltec_wifi_lora_32_V3", [*_HELTEC, "-DINSTRUMENT_ENABLED=1"]),
    "rak4631_instr": Profile("wiscore_rak4631", [*_RAK, "-DINSTRUMENT_ENABLED=1"], base="rak4631"),
    "tdeck_instr": Profile("t_deck_plus", [*_TDECK, "-DINSTRUMENT_ENABLED=1"], u8g2=0, base="tdeck"),
}
RUNS = ("console A", "console B", "phone A", "phone B")


def run(cmd: list[str], **kw) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def libdep(name: str) -> str:
    hits = sorted((REPO / ".pio/libdeps").glob(f"*/{name}/src"))
    if not hits:
        sys.exit(f"{name} not found in .pio/libdeps: build one board first (pio run -e heltec_wifi_lora_32_V3)")
    return str(hits[0])


class Rig:
    def __init__(self, name: str, root: Path, build: Path, mode: str = "") -> None:
        self.name, self.p, self.root, self.mode = name, PROFILES[name], root, mode
        self.dir = build / (name + mode)
        self.dir.mkdir(parents=True, exist_ok=True)
        extra = {"": ["-O1"], "-cover": ["-fprofile-instr-generate", "-fcoverage-mapping", "-DRIG_COVERAGE=1"],
                 "-asan": ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize=alignment"]}[mode]
        self.link_flags = [f for f in extra if f.startswith("-f")]
        defs = [d.replace("-I", f"-I{root}/", 1) if d.startswith("-I") else d for d in self.p.defines]
        self.flags = [
            "-include", str(HERE / "stubs/rig_prelude.h"), f"-I{HERE}", f"-DRIG_HAS_U8G2={self.p.u8g2}", "-std=gnu++17",
            "-funsigned-char", "-DNATIVE_BUILD=1", "-DUNIT_TEST=1", "-DMC5_ENABLED=1",  # as tools/mc_build_defines.py
            f'-DRIG_SRC_DEBUGCONF="{root}/src/debugconf.h"', f'-DRIG_SRC_PRINTFDEB="{root}/src/printfdeb_functions.h"', *defs, f"-I{HERE}/stubs",
            f"-I{REPO}/test/support/sensor_stubs", f"-I{root}/variants/{self.p.variant}", f"-I{REPO}/test/support",
            # a command that prints uninitialised stack (CT-3) must at least print the same every time
            "-ftrivial-auto-var-init=zero",
            f"-I{root}/src", f"-I{libdep('ArduinoJson')}", f"-I{libdep('TinyGPSPlus')}",
        ]
        self.extra = extra

    def command_sources(self) -> list[Path]:
        return [self.root / "src/command_functions.cpp", *sorted((self.root / "src/commands").glob("**/*.cpp"))]

    def compile(self, src: Path, obj: str, more: list[str] | None = None) -> Path:
        out = self.dir / f"{obj}.o"
        cmd = ["clang++", *self.flags, *self.extra, *(more or []), "-w", "-MMD", "-c", str(src), "-o", str(out)]
        stamp, dep = out.with_suffix(".cmd"), out.with_suffix(".d")
        if out.exists() and dep.exists() and stamp.exists() and stamp.read_text() == " ".join(cmd):
            files = dep.read_text().replace("\\\n", " ").split(": ", 1)[1].split()
            t = out.stat().st_mtime
            if all(os.path.exists(f) and os.stat(f).st_mtime < t for f in files):
                return out
        r = run(cmd)
        if r.returncode:
            raise RuntimeError(f"{self.name}: {src.name} does not compile\n{r.stderr[:4000]}")
        stamp.write_text(" ".join(cmd))
        return out

    def firmware_objects(self, pool: cf.Executor) -> list[Path]:
        src = [(s, "cmd_" + s.stem) for s in self.command_sources()]
        src += [(self.root / f"src/{m}.cpp", m) for m in REAL]
        return list(pool.map(lambda a: self.compile(*a), src))

    def build(self, pool: cf.Executor) -> Path:
        objs = self.firmware_objects(pool)
        objs.append(self.compile(HERE / "rig_stubs.cpp", "rig_stubs", [f'-DRIG_STUBS_INC="{HERE}/inc/{self.name}.inc"']))
        objs.append(self.compile(HERE / "rig_main.cpp", "rig_main", [f'-DRIG_PROFILE="{self.name}"']))
        exe = self.dir / "rig"
        r = run(["clang++", *self.link_flags, *map(str, objs), "-o", str(exe)])
        if r.returncode:
            raise RuntimeError(f"{self.name}: link failed (a command calls something new? run: rig.py stubs)\n{r.stderr[:3000]}")
        return exe

    def transcript(self, exe: Path, only: str, env: dict[str, str] | None = None) -> str:
        files = [HERE / f"corpus/{n}.txt" for n in ("common", "limits", "generated")]
        if only:
            sel = self.dir / "selected.txt"
            sel.write_text("\n".join(ln for f in files for ln in f.read_text().splitlines() if only in ln) + "\n")
            files = [sel]
        out = self.dir / "transcript.txt"
        r = run([str(exe), str(out), *map(str, files)], env={**os.environ, **(env or {})})
        if r.returncode:
            raise RuntimeError(f"{self.name}: rig exit {r.returncode}\n{r.stderr[:2000]}")
        return out.read_text()

    def stubs(self, pool: cf.Executor) -> str:
        empty = self.dir / "empty.inc"
        empty.write_text("static void rigStateGenerated() {}\n")
        objs = self.firmware_objects(pool)
        objs.append(self.compile(HERE / "rig_stubs.cpp", "rig_hand", [f'-DRIG_STUBS_INC="{empty}"']))
        defined = {ln.split()[-1] for ln in run(["nm", "-gU", *map(str, objs)]).stdout.splitlines() if len(ln.split()) == 3}
        undef = {ln.strip() for ln in run(["nm", "-u", *map(str, objs)]).stdout.splitlines() if ln.strip() and not ln.endswith(":")}
        system = re.compile(r"^(__ZNS?t|__ZNKSt|__ZSt|__ZT[IVS]|__Zd|__Zn|___|dyld)")
        need = self.dir / "need.txt"
        need.write_text("\n".join(sorted(s for s in undef - defined if not system.match(s))))
        extra = [a for f in [*self.command_sources()[1:], *(self.root / f"src/{m}.cpp" for m in REAL)] for a in ("--extra", str(f))]
        r = run(["uv", "run", "--quiet", str(HERE / "gen_stubs.py"), "--undef", str(need), "--out",
                 str(HERE / f"inc/{self.name}.inc"), *extra, "--", *self.flags])
        if r.returncode:
            raise RuntimeError(f"{self.name}: {r.stderr[-2000:]}")
        return r.stdout.splitlines()[0]


# ---------------------------------------------------------------- transcripts

def blocks(text: str) -> dict[str, list[str]]:
    """case line -> text of its four runs"""
    out: dict[str, list[str]] = {}
    for b in re.split(r"(?m)^### ", text)[1:]:
        head, body = b.split("\n", 1)
        out[head] = [body] if body.startswith("as ") else re.split(r"(?m)^(?=(?:console|phone) [AB]:)", body)[1:]
    return out


def store(cur: dict[str, list[str]], base: dict[str, list[str]] | None, base_name: str) -> str:
    """The reference board in full; another board only where it differs from its base."""
    out = []
    for head, runs in cur.items():
        ref = base.get(head) if base else None
        if ref == runs:
            out.append(f"### {head}\nas {base_name}\n")
            continue
        out.append(f"### {head}\n")
        out += [f"{RUNS[i]}: as {base_name}\n" if ref and ref[i] == r else r for i, r in enumerate(runs)]
    return "".join(out)


def load(name: str) -> dict[str, list[str]]:
    f = HERE / f"golden/{name}.txt"
    if not f.exists():
        return {}
    cur = blocks(f.read_text())
    if name == REFERENCE:
        return cur
    base_name = PROFILES[name].base
    base, mark = load(base_name), f"as {base_name}\n"
    for head, runs in cur.items():
        if runs == [mark]:
            cur[head] = base[head]
        else:
            cur[head] = [base[head][i] if r == f"{RUNS[i]}: {mark}" else r for i, r in enumerate(runs)]
    return cur


def compare(name: str, got: dict[str, list[str]], only: str, show: int) -> int:
    want = {h: r for h, r in load(name).items() if only in h}
    heads = list(dict.fromkeys([*want, *got]))
    bad = [h for h in heads if want.get(h) != got.get(h)]
    for h in bad[:show]:
        a, b = "".join(want.get(h, ["(no such case)\n"])), "".join(got.get(h, ["(no such case)\n"]))
        print(f"[{name}] {h}")
        print("\n".join("    " + d[:240] for d in list(difflib.unified_diff(a.splitlines(), b.splitlines(), "recorded", "now", lineterm="", n=1))[:30]))
    return len(bad)


def coverage(rig: Rig, exe: Path) -> None:
    prof = rig.dir / "prof"
    shutil.rmtree(prof, ignore_errors=True)
    prof.mkdir()
    rig.transcript(exe, "", {"LLVM_PROFILE_FILE": f"{prof}/m%16m.profraw"})
    data = rig.dir / "cov.profdata"
    run(["xcrun", "llvm-profdata", "merge", "-sparse", *map(str, prof.glob("*.profraw")), "-o", str(data)], check=True)
    src = [str(s) for s in rig.command_sources()]
    print(run(["xcrun", "llvm-cov", "report", str(exe), f"-instr-profile={data}", *src], check=True).stdout)
    shown = rig.dir / "coverage.txt"
    shown.write_text(run(["xcrun", "llvm-cov", "show", str(exe), f"-instr-profile={data}", *src], check=True).stdout)
    print("per line:", shown)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("action", choices=["check", "build", "record", "cover", "asan", "stubs"])
    ap.add_argument("-p", "--profile", action="append", choices=list(PROFILES))
    ap.add_argument("-k", "--only", default="", help="only cases that contain this text")
    ap.add_argument("--root", type=Path, default=REPO)
    ap.add_argument("--build", type=Path, default=REPO / ".pio/build-cmdrig")
    ap.add_argument("--show", type=int, default=5, help="differences printed per board")
    a = ap.parse_args()
    if a.action == "record" and a.only:
        ap.error("record writes whole files, -k makes no sense")
    names = a.profile or ([REFERENCE] if a.action == "cover" else list(PROFILES))
    mode = {"cover": "-cover", "asan": "-asan"}.get(a.action, "")
    rigs = [Rig(n, a.root.resolve(), a.build.resolve(), mode) for n in names]
    failed = 0
    with cf.ThreadPoolExecutor(os.cpu_count()) as pool, cf.ThreadPoolExecutor(len(rigs)) as outer:
        def work(rig: Rig) -> str | dict[str, list[str]]:
            if a.action == "stubs":
                return rig.stubs(pool)
            exe = rig.build(pool)
            if a.action == "build":
                return "links"
            if a.action == "cover":
                coverage(rig, exe)
                return "done"
            return blocks(rig.transcript(exe, a.only, {"ASAN_OPTIONS": "detect_leaks=0", "UBSAN_OPTIONS": "halt_on_error=1"}))
        unknown: list[set[str]] = []
        futures = {rig.name: outer.submit(work, rig) for rig in rigs}
        for name, f in futures.items():
            try:
                res = f.result()
            except RuntimeError as e:
                print(e)
                failed += 1
                continue
            if isinstance(res, str):
                print(f"{name}: {res}")
                continue
            unknown.append({m for runs in res.values() for m in re.findall(r"(?m)^  not on this board: (.*)$", "".join(runs))})
            broken = [h for h, runs in res.items() if any("  RIG: " in r for r in runs)]
            for h in broken[: a.show]:
                print(f"[{name}] crash or bad setup: {h}\n" + "".join(res[h])[-600:])
            diff = 0
            if a.action == "record":
                base = PROFILES[name].base
                (HERE / "golden").mkdir(exist_ok=True)
                (HERE / f"golden/{name}.txt").write_text(store(res, None if name == REFERENCE else load(base), base))
            elif a.action == "check":
                diff = compare(name, res, a.only, a.show)
            print(f"{name}: {len(res)} cases x 4 runs, {diff} different, {len(broken)} broken")
            failed += bool(broken or diff or not res)
    typo = set.intersection(*unknown) if len(unknown) == len(PROFILES) else set()
    if typo:
        print("corpus sets names that no board has:", ", ".join(sorted(typo)))
    return 1 if failed or typo else 0


if __name__ == "__main__":
    raise SystemExit(main())
