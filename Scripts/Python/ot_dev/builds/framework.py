# License:
# Copyright 2026 by OpenTwin
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import shutil
import subprocess
from pathlib import Path
from typing import Any, Mapping, Sequence, TextIO

from ..core import paths
from ..core.output import build_result, finish
from ..core.platform import USE_SHELL

ROOT = ("Framework", "OpenTwin")
QT_CONF = ("Assets", "qt.conf")
FINGERPRINTS = ["output-lib-open_twin", "output-bin-open_twin"]

CARGO: dict[str, dict[str, Any]] = {
    "debug": {
        "clean": ["cargo", "clean", "-p", "open_twin"],
        "build": ["cargo", "build"],
        "target": "debug",
    },
    "release": {
        "clean": ["cargo", "clean", "--release", "-p", "open_twin"],
        "build": ["cargo", "build", "--release"],
        "target": "release",
    },
}


def _run(command: Sequence[str], cwd: Path, env: Mapping[str, str], out: TextIO) -> int:
    return subprocess.run(command, cwd=cwd, env=env, stdout=out,
                          stderr=subprocess.STDOUT, shell=USE_SHELL).returncode


def _write_fingerprints(root: Path, target: str, out: TextIO) -> None:
    directory = root / "target" / target / ".fingerprint"
    if not directory.is_dir():
        return
    for name in FINGERPRINTS:
        for path in sorted(directory.rglob(name)):
            out.write(path.read_text(encoding="utf-8", errors="replace") + "\n")


def _install_qt_conf(dev: Path, root: Path, target: str) -> None:
    source = dev.joinpath(*QT_CONF)
    destination = root / "target" / target
    if source.is_file() and destination.is_dir():
        shutil.copy2(source, destination / "qt.conf")


def build_framework(env: Mapping[str, str], configs: Sequence[str],
                    rebuild: bool, logs: str | Path) -> int:
    dev = Path(env["OPENTWIN_DEV_ROOT"])
    root = dev.joinpath(*ROOT)
    failed = 0

    print(f"Building Project {root}", flush=True)
    with open(Path(logs) / paths.FRAMEWORK_LOG, "w", encoding="utf-8") as out:
        if not shutil.which("cargo", path=env.get("PATH")):
            message = "cargo not found on PATH"
            print(message, flush=True)
            out.write(message + "\n")
            out.write(build_result(str(root), 1))
            finish(1)
            return 1
        for config in configs:
            spec = CARGO[config]
            print(config.upper(), flush=True)
            out.write(f"Microservices OpenTwin Build {config.upper()}\n")
            out.flush()
            if rebuild:
                _run(spec["clean"], root, env, out)
            code = _run(spec["build"], root, env, out)
            _write_fingerprints(root, spec["target"], out)
            _install_qt_conf(dev, root, spec["target"])
            out.write(build_result(str(root), code))
            failed = failed or code

    finish(failed)
    return failed
