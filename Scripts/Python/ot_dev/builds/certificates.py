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
import tempfile
from pathlib import Path
from typing import Mapping, Sequence

from ..core.platform import EXE, WINDOWS, native_path

SOURCE = ("Certificates", "CreateLocalCertificates")
GENERATED = ("Certificates", "Generated")

CERTIFICATES = ("ca.pem", "ca-key.pem", "server.pem", "server-key.pem", "certificateKeyFile.pem")
KEY_FILE = "certificateKeyFile.pem"
PRIVATE_FILES = frozenset(("ca-key.pem", "server-key.pem", KEY_FILE))

TOOLS = ("cfssl", "cfssljson")
OPENSSL_CONFIG = "openssl.cnf"
CERT_KEY_BITS = "4096"
CERT_DAYS = "3650"

KEY_HEADER = "OTEncryptionKey.h"
KEY_BITS = "2048"
KEY_GENERATOR = "KeyGenerator" + EXE
KEY_LIBRARIES = (("OT_SYSTEM_ROOT", "OTSystem.dll"), ("OT_CORE_ROOT", "OTCore.dll"))


def _gencert(tools: Mapping[str, Path], work: Path, arguments: Sequence[str], bare: str) -> bool:
    """cfssl gencert <arguments> | cfssljson -bare <bare>"""
    cfssl = subprocess.run([str(tools["cfssl"]), "gencert", *arguments], cwd=work, stdout=subprocess.PIPE)
    if cfssl.returncode:
        return False
    return subprocess.run([str(tools["cfssljson"]), "-bare", bare], cwd=work, input=cfssl.stdout).returncode == 0


def _thirdparty_openssl(env: Mapping[str, str]) -> Path | None:
    root = env.get("OPENSSL_ROOT")
    if not root:
        return None
    bundled = Path(native_path(root)) / "bin" / ("openssl" + EXE)
    return bundled if bundled.is_file() and os.access(bundled, os.X_OK) else None


def _write_file_strict(destination: Path, data: bytes, private: bool) -> None:
    if WINDOWS:
        destination.write_bytes(data)
        return
    mode = 0o600 if private else 0o644
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    if hasattr(os, "O_NOFOLLOW"):
        flags |= os.O_NOFOLLOW
    fd = os.open(destination, flags, mode)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
    except BaseException:
        destination.unlink(missing_ok=True)
        raise


def _create_with_openssl(openssl: Path, config: Path, work: Path) -> bool:
    # Isolate OpenSSL from host OPENSSL_CONF / OPENSSL_MODULES / user environment.
    isolated_env = {"OPENSSL_CONF": str(config), "LC_ALL": "C"}

    def run(*args: str) -> bool:
        return subprocess.run([str(openssl), *args], cwd=work, env=isolated_env).returncode == 0

    # rustls 0.19 (open_twin) reads PKCS#1 keys via pemfile::rsa_private_keys, so use -traditional.
    return (
        run("genrsa", "-traditional", "-out", "ca-key.pem", CERT_KEY_BITS)
        and run("req", "-new", "-x509", "-key", "ca-key.pem", "-out", "ca.pem",
                "-days", CERT_DAYS, "-sha256", "-config", str(config),
                "-section", "ca_req", "-extensions", "ca_ext")
        and run("genrsa", "-traditional", "-out", "server-key.pem", CERT_KEY_BITS)
        and run("req", "-new", "-key", "server-key.pem", "-out", "server.csr",
                "-sha256", "-config", str(config))
        and run("x509", "-req", "-in", "server.csr", "-CA", "ca.pem",
                "-CAkey", "ca-key.pem", "-CAcreateserial", "-out", "server.pem",
                "-days", CERT_DAYS, "-sha256", "-extfile", str(config), "-extensions", "server_ext")
        and run("verify", "-no-CApath", "-no-CAstore", "-CAfile", "ca.pem", "server.pem")
    )


def create_local_certificates(env: Mapping[str, str]) -> int:
    dev = Path(env["OPENTWIN_DEV_ROOT"])
    source = dev.joinpath(*SOURCE)
    generated = dev.joinpath(*GENERATED)
    if generated.is_symlink() or not generated.is_dir():
        print(f"{generated} is missing or invalid. It is tracked in git, restore it with: "
              "git checkout -- Certificates/Generated", file=sys.stderr, flush=True)
        return 1
    if all((generated / name).is_file() for name in CERTIFICATES):
        return 0

    if WINDOWS:
        tools = {name: Path(env.get("CERT_CREATE_TOOLS", "")) / (name + EXE) for name in TOOLS}
        missing = [str(tool) for tool in tools.values() if not tool.is_file()]
        if missing:
            print("Certificate tools not found: " + ", ".join(missing), file=sys.stderr, flush=True)
            return 1
    else:
        openssl = _thirdparty_openssl(env)
        if not openssl:
            expected = Path(native_path(env.get("OPENSSL_ROOT", "<OPENSSL_ROOT>"))) / "bin" / "openssl"
            print(f"ThirdParty OpenSSL binary not found or not executable: {expected}",
                  file=sys.stderr, flush=True)
            return 1
        openssl_config = source / OPENSSL_CONFIG
        if not openssl_config.is_file():
            print(f"OpenSSL config not found: {openssl_config}", file=sys.stderr, flush=True)
            return 1

    with tempfile.TemporaryDirectory(prefix="ot_certificates_") as folder:
        work = Path(folder)
        if WINDOWS:
            created = (_gencert(tools, work, ["-initca", str(source / "ca-csr.json")], "ca")
                       and _gencert(tools, work, ["-ca=ca.pem", "-ca-key=ca-key.pem",
                                                  f"-config={source / 'ca-config.json'}", "-profile=server",
                                                  str(source / "server-csr.json")], "server"))
        else:
            created = _create_with_openssl(openssl, openssl_config, work)

        absent = [name for name in CERTIFICATES if name != KEY_FILE and not (work / name).is_file()]
        if not created or absent:
            tool_label = "cfssl" if WINDOWS else "openssl"
            print(f"Certificate generation failed, see the {tool_label} output above.", file=sys.stderr, flush=True)
            return 1

        combined = (work / "server.pem").read_bytes() + (work / "server-key.pem").read_bytes()
        _write_file_strict(work / KEY_FILE, combined, private=True)

        for name in CERTIFICATES:
            (generated / name).unlink(missing_ok=True)
        try:
            for name in CERTIFICATES:
                _write_file_strict(generated / name, (work / name).read_bytes(), private=(name in PRIVATE_FILES))
        except OSError as exc:
            for name in CERTIFICATES:
                (generated / name).unlink(missing_ok=True)
            print(f"Failed to install certificates into {generated}: {exc}", file=sys.stderr, flush=True)
            return 1

    print("SUCCESS: The certificates have been created successfully.", flush=True)
    return 0


def create_encryption_key(env: Mapping[str, str], key_generator: Path) -> int:
    header = Path(env["OT_ENCRYPTIONKEY_ROOT"]) / KEY_HEADER
    if header.exists():
        return 0

    print(f'Updating header file "{header}"', flush=True)
    output = key_generator / env["OT_CDLLR"]
    if WINDOWS:
        for root, name in KEY_LIBRARIES:
            (output / name).unlink(missing_ok=True)
            source = Path(env[root]) / env["OT_CDLLR"] / name
            if source.is_file():
                shutil.copy2(source, output)
    return subprocess.run([str(output / KEY_GENERATOR), KEY_BITS, str(header)], env=env).returncode
