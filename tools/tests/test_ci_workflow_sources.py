"""BAU-01: what .github/workflows/meshcom-ci.yml executes during a release job.

The job holds write permission next to the finished images, so no script may be fetched from a
ref that can move. The UF2 conversion runs the uf2conv.py of the installed nRF52 framework.
"""

import os
import re
import subprocess
from pathlib import Path

import pytest
import yaml

WORKFLOW = Path(__file__).resolve().parents[2] / ".github/workflows/meshcom-ci.yml"
SCRIPT_SUFFIXES = (".py", ".sh", ".bash", ".ps1", ".pl", ".rb", ".js")
CONV_REL = ".platformio/packages/framework-arduinoadafruitnrf52/tools/uf2conv/uf2conv.py"

PINNED = re.compile(r"/[0-9a-f]{40}/")  # a full commit id as a path segment
URL = re.compile(r"""https?://[^\s"'<>|;&)]+""")
PIPED = re.compile(r"\|\s*(sudo\s+)?(sh|bash|zsh|python3?|perl|node)\b")


def _steps():
    doc = yaml.safe_load(WORKFLOW.read_text())
    return [s for job in doc["jobs"].values() for s in job["steps"]]


def _runs():
    return [s["run"] for s in _steps() if "run" in s]


def unpinned_script_downloads(run: str) -> list:
    """URLs a run block downloads and can execute that are not pinned to a commit."""
    found = []
    for line in run.replace("\\\n", " ").splitlines():
        if line.lstrip().startswith("#") or not re.search(r"\b(wget|curl)\b", line):
            continue
        for url in URL.findall(line):
            path = url.split("?")[0]
            executable = path.endswith(SCRIPT_SUFFIXES) or PIPED.search(line)
            if executable and not PINNED.search(path):
                found.append(url)
    return found


@pytest.mark.parametrize(
    "run,count",
    [
        ("wget https://raw.githubusercontent.com/o/r/refs/heads/main/a.py", 1),
        ("curl -sL https://example.org/install | bash", 1),
        ("x && curl -O https://github.com/o/r/raw/v1/tool.sh", 1),  # a tag can move too
        ("wget https://raw.githubusercontent.com/o/r/" + "a" * 40 + "/a.py", 0),
        ("wget https://raw.githubusercontent.com/o/r/main/board.json", 0),
        ("# wget https://raw.githubusercontent.com/o/r/main/a.py", 0),
    ],
)
def test_detector(run, count):
    assert len(unpinned_script_downloads(run)) == count


def test_no_script_download_from_a_movable_ref():
    runs = _runs()
    assert runs, "no run steps parsed"
    assert [u for run in runs for u in unpinned_script_downloads(run)] == []


def _released_uf2():
    action = [s for s in _steps() if str(s.get("uses", "")).startswith("ncipollo/release-action")]
    paths = [p.strip() for p in action[0]["with"]["artifacts"].split(",")]
    return sorted(p for p in paths if p.endswith(".uf2"))


def _run_uf2_steps(tmp_path: Path):
    """Execute the workflow's own UF2 step(s) in tmp_path, with HOME there and no network."""
    bindir = tmp_path / "bin"
    bindir.mkdir()
    for name in ("wget", "curl"):
        fake = bindir / name
        fake.write_text("#!/bin/sh\necho 'no network in tests' >&2\nexit 97\n")
        fake.chmod(0o755)
    env = {"HOME": str(tmp_path), "PATH": f"{bindir}{os.pathsep}{os.environ['PATH']}"}
    runs = [r for r in _runs() if "uf2conv" in r]
    assert runs, "no UF2 conversion step"
    results = []
    for run in runs:
        results.append(
            subprocess.run(
                ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", run],
                cwd=tmp_path,
                env=env,
                capture_output=True,
                text=True,
            )
        )
    return results


def test_uf2_step_fails_loudly_without_the_framework_script(tmp_path):
    for res in _run_uf2_steps(tmp_path):
        assert res.returncode != 0
        assert f"::error::uf2conv.py missing: {tmp_path}/{CONV_REL}" in res.stdout


def test_uf2_step_builds_every_released_uf2_with_the_framework_script(tmp_path):
    conv = tmp_path / CONV_REL
    conv.parent.mkdir(parents=True)
    conv.write_text(
        "import sys\n"
        "args = sys.argv[1:]\n"
        "open(args[args.index('-o') + 1], 'w').write(' '.join(args))\n"
    )
    wanted = _released_uf2()
    assert wanted, "release has no .uf2 artifact"
    for rel in wanted:
        (tmp_path / rel).parent.mkdir(parents=True)
    for res in _run_uf2_steps(tmp_path):
        assert res.returncode == 0, res.stdout + res.stderr
    for rel in wanted:
        args = (tmp_path / rel).read_text().split()
        assert f"{Path(rel).parent}/firmware.hex" in args
        assert "-c" in args and args[args.index("-f") + 1] == "0xADA52840"
