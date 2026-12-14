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

import csv
import os
import signal
import subprocess
import time
from pathlib import Path
from typing import Callable

WINDOWS = os.name == "nt"

_PROCESS_STEMS = ("open_twin", "PythonExecution", "uiFrontend", "httpd")
_AWAITED_STEM = "httpd"

PROCESSES = tuple(f"{name}.exe" for name in _PROCESS_STEMS) if WINDOWS else _PROCESS_STEMS
AWAITED = f"{_AWAITED_STEM}.exe" if WINDOWS else _AWAITED_STEM

_KILLED = 0
_NOT_FOUND = 128

_TERM_GRACE_SECONDS = 1.0
_POLL_INTERVAL_SECONDS = 0.05


def _pids_windows(name: str) -> list[str]:
    result = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {name}", "/NH", "/FO", "CSV"],
                            capture_output=True, text=True, errors="replace")
    return [row[1] for row in csv.reader((result.stdout or "").splitlines())
            if len(row) > 1 and row[0].lower() == name.lower()]


def _proc_is_zombie(proc_dir: Path) -> bool:
    try:
        for line in (proc_dir / "status").read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("State:"):
                return line.split(":", 1)[1].lstrip().startswith("Z")
    except OSError:
        return True
    return False


def _proc_name(proc_dir: Path) -> str | None:
    try:
        target = os.readlink(proc_dir / "exe").removesuffix(" (deleted)")
        return os.path.basename(target)
    except OSError:
        pass
    try:
        return (proc_dir / "comm").read_text(encoding="utf-8", errors="replace").strip()
    except OSError:
        return None


def _pids_linux(name: str) -> list[str]:
    proc_root = Path("/proc")
    if not proc_root.is_dir():
        raise SystemExit("shutdown requires /proc on POSIX systems")

    uid = os.getuid()
    self_pid = str(os.getpid())
    matches: list[str] = []

    for entry in proc_root.iterdir():
        pid = entry.name
        if not pid.isdigit() or pid == self_pid:
            continue
        try:
            if entry.stat().st_uid != uid:
                continue
        except OSError:
            continue
        if _proc_name(entry) == name and not _proc_is_zombie(entry):
            matches.append(pid)

    return sorted(matches, key=int)


def _pids(name: str) -> list[str]:
    return _pids_windows(name) if WINDOWS else _pids_linux(name)


def _stop_windows(name: str) -> tuple[str, list[str]]:
    pids = _pids_windows(name)
    code = subprocess.run(["taskkill", "/IM", name, "/F"],
                          stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode
    return {_KILLED: "stopped", _NOT_FOUND: "not running"}.get(code, f"taskkill returned {code}"), pids


def _pid_alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return not _proc_is_zombie(Path("/proc") / str(pid))


def _stop_linux(name: str) -> tuple[str, list[str]]:
    pids = _pids_linux(name)
    if not pids:
        return "not running", []

    targets = [int(pid) for pid in pids]
    denied: list[str] = []

    for pid in targets:
        try:
            os.kill(pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        except PermissionError:
            denied.append(str(pid))

    deadline = time.monotonic() + _TERM_GRACE_SECONDS
    while time.monotonic() < deadline and any(_pid_alive(pid) for pid in targets):
        time.sleep(_POLL_INTERVAL_SECONDS)

    for pid in targets:
        if _pid_alive(pid):
            try:
                os.kill(pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            except PermissionError:
                if str(pid) not in denied:
                    denied.append(str(pid))

    if denied:
        return f"permission denied ({' '.join(denied)})", pids
    return "stopped", pids


def _stop(name: str) -> tuple[str, list[str]]:
    return _stop_windows(name) if WINDOWS else _stop_linux(name)


def _await(report: Callable[[str], None]) -> None:
    remaining = _pids(AWAITED)
    if remaining:
        report(f"waiting for {AWAITED} to exit (pid {' '.join(remaining)})")
        while _pids(AWAITED):
            time.sleep(1)


def shutdown_all() -> int:
    print("Shutting down OpenTwin", flush=True)
    for name in PROCESSES:
        state, pids = _stop(name)
        detail = f"pid {' '.join(pids)}" if pids else ""
        print(f"  {name:24}{state:14}{detail}".rstrip(), flush=True)

    _await(lambda line: print(f"  {line}", flush=True))

    print("---", flush=True)
    print("SUCCESS", flush=True)
    return 0


def stop_processes(report: Callable[[str], None]) -> list[str]:
    """shutdown_all without the report; returns only what was actually running."""
    stopped = []
    for name in PROCESSES:
        state, pids = _stop(name)
        if state == "stopped":
            stopped.append(f"{name} (pid {' '.join(pids)})" if pids else name)
        elif state != "not running":
            stopped.append(f"{name}: {state}")
    _await(report)
    return stopped
