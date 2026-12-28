# SPDX-License-Identifier: MIT
"""PlatformIO post-script: a USB upload that writes a Safeboot image has a current one.

The Safeboot images are build output and not in git. Before "upload" this builds the one the env's upload_command names,
if it is missing or its sources changed (tools/safeboot_inputs.py). Builds without an upload, and envs that write no
Safeboot (nRF52, host tests), are not touched.
"""

Import("env")  # noqa: F821  (SCons builtin)

import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(env.subst("$PROJECT_DIR")) / "tools"))  # noqa: F821
import safeboot_inputs as sbi  # noqa: E402

_wanted = sbi.image_of(env.GetProjectOption("upload_command", ""))  # noqa: F821


def _ensure(source, target, env):
    sb_env, image = _wanted
    project = Path(env.subst("$PROJECT_DIR"))
    build_dir = Path(env.subst("$PROJECT_BUILD_DIR"))
    if sbi.is_current(project, build_dir, sb_env, image):
        return
    print(f"ensure_safeboot: {image} is missing or older than its sources, building {sb_env}")
    digest = sbi.input_hash(project, sb_env)
    # A process of its own: the Tasmota platform changes the CA settings of its process (tools/build_envs.py).
    cmd = [env.get("PYTHONEXE", sys.executable), "-m", "platformio", "run", "-e", sb_env]
    if subprocess.run(cmd, cwd=project, check=False).returncode != 0:
        raise SystemExit(f"ensure_safeboot: building {sb_env} failed, nothing was flashed")
    path = build_dir / sb_env / image
    if not path.is_file():
        raise SystemExit(f"ensure_safeboot: {path} is still missing, nothing was flashed")
    (path.parent / sbi.STAMP).write_text(digest + "\n")  # pio skips safeboot.py when the image did not change


if _wanted:
    env.AddPreAction("upload", _ensure)  # noqa: F821
