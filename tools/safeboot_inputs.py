"""What a Safeboot image is made of, and what a finished one must contain.

The images are build output (.pio/build/<safeboot env>/) and not in git. A USB upload of an app env writes one next to
the app, so tools/ensure_safeboot.py builds it when it is missing or older than its sources. "Older" is decided by a
hash over the sources, not by time stamps: a checkout changes those, and pio does not touch an unchanged image.

Pure functions, no SCons; tested by tools/tests/test_safeboot_inputs.py.
"""

import hashlib
import re
from pathlib import Path

STAMP = "safeboot.inputs"  # next to the image: input_hash() of the sources it was built from
SEEDS = ("esp32/esp32_flash.h", "esp32/esp32_flash.cpp", "settings_health.cpp", "settings_schema.cpp")  # with src/safeboot/*: build_src_filter
MARKER_WITHIN = 32 * 1024  # the app looks for the marker in its loop task; far behind means a long LoRa pause (TDECK-LAG-01)

_IMAGE = re.compile(r"[/\\](esp32-(?:S3-)?safeboot)[/\\](safeboot(?:-s3)?\.bin)(?=[\s\"']|$)")
_INCLUDE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">]+)[">]', re.M)


def image_of(upload_command: str):
    """(safeboot env, image name) an upload command writes, or None."""
    m = _IMAGE.search(upload_command or "")
    return (m.group(1), m.group(2)) if m else None


def source_files(project: Path) -> list:
    """src/safeboot/*, the seeds and every file of src/ they include, directly or not."""
    src = Path(project).resolve() / "src"
    todo = [p for p in (src / "safeboot").rglob("*") if p.is_file() and not p.name.startswith(".")]
    todo += [src / s for s in SEEDS]
    seen = set()
    while todo:
        f = todo.pop().resolve()
        if f in seen or not f.is_file() or src not in f.parents:
            continue
        seen.add(f)
        if f.suffix in (".h", ".hpp", ".c", ".cpp"):
            for inc in _INCLUDE.findall(f.read_bytes()):
                name = inc.decode("utf-8", "replace")
                todo += [f.parent / name, src / name]
    return sorted(seen)


def ini_section(text: str, name: str) -> str:
    """Raw text of one [section] of platformio.ini, "" when it does not exist."""
    m = re.search(rf"^\[{re.escape(name)}\][^\n]*\n(.*?)(?=^\[|\Z)", text, re.M | re.S)
    return m.group(1) if m else ""


def input_hash(project: Path, env: str) -> str:
    project = Path(project).resolve()
    ini = (project / "platformio.ini").read_text(encoding="utf-8")
    section = ini_section(ini, f"env:{env}")
    if not section:
        raise ValueError(f"platformio.ini has no [env:{env}]")
    h = hashlib.sha256(section.encode())
    files = source_files(project)
    csv = re.search(r"^board_build\.partitions\s*=\s*(\S+)", section, re.M)
    if csv:
        files.append(project / csv.group(1))
    for f in files:
        h.update(f"\0{f.relative_to(project).as_posix()}\0".encode())
        h.update(f.read_bytes())
    return h.hexdigest()


def is_current(project: Path, build_dir: Path, env: str, image: str) -> bool:
    d = Path(build_dir) / env
    stamp = d / STAMP
    return (d / image).is_file() and stamp.is_file() and stamp.read_text().strip() == input_hash(project, env)


def check_marker(project: Path, image: Path) -> None:
    """The image carries the marker of src/safeboot/safeboot_ver.h near its start, else ValueError."""
    head = (Path(project) / "src/safeboot/safeboot_ver.h").read_text(encoding="utf-8")
    m = re.search(r'^#define SAFEBOOT_MARKER "([^"]+)"', head, re.M)
    if not m:
        raise ValueError("safeboot_ver.h defines no SAFEBOOT_MARKER")
    at = Path(image).read_bytes().find(m.group(1).encode())
    if at < 0:
        raise ValueError(f"{image}: marker {m.group(1)} is missing")
    if at > MARKER_WITHIN:
        raise ValueError(f"{image}: marker at byte {at}, must be within the first {MARKER_WITHIN}")
