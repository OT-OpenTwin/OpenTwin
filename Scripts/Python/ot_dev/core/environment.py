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
import re
from pathlib import Path
from typing import Iterable, Mapping

from .config import definitions
from .expansion import expand, load_module
from .platform import REQUIRED as PLATFORM_REQUIRED, WINDOWS, native_path

WINDOWS_PATH = re.compile(r"^[A-Za-z]:[\\/][^;]*$")


def require(names: Iterable[str]) -> None:
    missing = [name for name in names if not os.environ.get(name)]
    if missing:
        raise SystemExit("Please specify the following environment variables: " + ", ".join(missing))


def check_required() -> None:
    require(list(definitions.REQUIRED) + PLATFORM_REQUIRED)


def _thirdparty(env: dict[str, str], third: Path) -> None:
    load_module("ot_thirdparty_env", third / definitions.THIRDPARTY_MODULE).apply(env)


def _projects(env: dict[str, str], dev: Path) -> None:
    platform_relative = definitions.RELATIVE_WINDOWS if WINDOWS else definitions.RELATIVE_LINUX
    env.update({name: native_path(value) for name, value in {**definitions.RELATIVE, **platform_relative}.items()})
    for group, folder in definitions.GROUPS:
        for name, project in group.items():
            env[name] = str(dev / folder / project)


def _dev_paths(env: dict[str, str], dev: Path) -> None:
    for name, relative in definitions.DEV_PATHS.items():
        env[name] = str(dev / native_path(relative))


def _certificates(env: dict[str, str], dev: Path) -> None:
    root = Path(env.get(definitions.CERTIFICATES_OVERRIDE) or dev / native_path(definitions.CERTIFICATES_ROOT))
    for name, filename in definitions.CERTIFICATES.items():
        env[name] = str(root / filename)


def _composites(env: dict[str, str]) -> None:
    for name, template in definitions.COMPOSITES.items():
        env[name] = native_path(expand(env, template))


def _service_args(env: dict[str, str], dev: Path) -> None:
    module = load_module("ot_service_args", dev.joinpath(*definitions.SERVICE_ARGS_MODULE))
    for name, template in module.DEFAULTS.items():
        if name not in env:
            env[name] = expand(env, template)


def _path(env: dict[str, str]) -> None:
    for entry in definitions.PATH_PREPEND:
        env["PATH"] = expand(env, f"{native_path(entry)}{os.pathsep}%PATH%")


def wslenv(env: Mapping[str, str], names: Iterable[str]) -> str:
    """WSLENV for wsl.exe: passes the named variables on to Linux, /p converts a path to /mnt/<drive>/..."""
    entries = [f"{name}/p" if WINDOWS_PATH.match(env[name]) else name for name in names]
    return ":".join(filter(None, [env.get("WSLENV"), *entries]))


def _set_wslenv(env: dict[str, str]) -> None:
    env["WSLENV"] = wslenv(env, [*definitions.REQUIRED, "OT_CMAKE_DIR"])


def _thirdparty_rpaths(env: dict[str, str], third: Path) -> None:
    root = third.resolve()
    for suffix, target in (("_LIBPATHD", "OT_THIRDPARTY_RPATHD"), ("_LIBPATHR", "OT_THIRDPARTY_RPATHR")):
        dirs: list[str] = []
        seen: set[str] = set()
        for key, val in env.items():
            if not val or not key.endswith((suffix, "_LIBPATH")):
                continue
            for part in val.split(";"):
                if not part:
                    continue
                p = native_path(part)
                if p in seen:
                    continue
                path = Path(p)
                if path.is_dir() and path.resolve().is_relative_to(root) and any(path.glob("*.so*")):
                    seen.add(p)
                    dirs.append(p)
        env[target] = ";".join(dirs)


def build_env(base: str | Path | None = None) -> dict[str, str]:
    check_required()
    env = os.environ.copy()
    dev = Path(base or env["OPENTWIN_DEV_ROOT"])
    third = Path(env["OPENTWIN_THIRDPARTY_ROOT"])

    _thirdparty(env, third)
    if not WINDOWS:
        _thirdparty_rpaths(env, third)
    _projects(env, dev)
    _dev_paths(env, dev)
    _certificates(env, dev)
    _composites(env)
    _service_args(env, dev)
    _path(env)

    env[definitions.READY_FLAG] = "1"
    if WINDOWS:
        _set_wslenv(env)
    print("OpenTwin Developer environment was set up successfully.")
    return env


def build_cmake_env() -> dict[str, str]:
    check_required()
    env = {name: os.environ[name] for name in definitions.REQUIRED}
    dev = Path(env["OPENTWIN_DEV_ROOT"])
    third = Path(env["OPENTWIN_THIRDPARTY_ROOT"])

    _thirdparty(env, third)
    if not WINDOWS:
        _thirdparty_rpaths(env, third)
    _projects(env, dev)
    _dev_paths(env, dev)
    _certificates(env, dev)
    _composites(env)
    _service_args(env, dev)
    env[definitions.READY_FLAG] = "1"
    return env
