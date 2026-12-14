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

import os
import shutil
import subprocess
import sys
from typing import Sequence

from ..core.config import definitions
from ..core.environment import wslenv
from ..core.platform import WINDOWS

ARGUMENT = "WSL"

_ALLOWED_SCRIPTS = frozenset(("build.py", "build_all.py", "test_all.py"))

# Inside WSL, the target script runs as on a native Linux machine and reads SetupEnvironment.py there.
# -B: no __pycache__ in the Windows checkout
COMMAND = 'echo "Running $0 in WSL: $WSL_DISTRO_NAME"; exec python3 -B "$OPENTWIN_DEV_ROOT/Scripts/Python/$0" "$@"'

# Shell arguments identical to Visual Studio.
SHELL = ["bash", "-l", "-c"]


def run_in_wsl(script: str, argv: Sequence[str]) -> int:
    if not WINDOWS:
        raise SystemExit(f"{ARGUMENT} only applies on Windows, on Linux run without it")
    if script not in _ALLOWED_SCRIPTS:
        raise SystemExit(f"Unsupported WSL script: {script}")
    wsl = shutil.which("wsl")
    if not wsl:
        raise SystemExit("WSL is not installed")

    env = dict(os.environ)
    env["WSLENV"] = wslenv(env, definitions.REQUIRED)

    sys.stdout.flush()
    return subprocess.run([wsl, "--exec", *SHELL, COMMAND, script, *argv], env=env).returncode


def build_in_wsl(argv: Sequence[str]) -> int:
    return run_in_wsl("build.py", argv)
