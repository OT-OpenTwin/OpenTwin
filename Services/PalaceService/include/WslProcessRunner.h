// @otlicense
// File: WslProcessRunner.h
// 
// License:
// Copyright 2026 by OpenTwin
//  
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//  
//     http://www.apache.org/licenses/LICENSE-2.0
//  
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
// @otlicense-end

#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

//! @brief Result of a Linux command executed inside WSL2.
struct ProcessResult {
	int exitCode = -1;
	std::string stdOut;
	std::string stdErr;
	bool success = false;
	bool cancelled = false;
	double durationMs = 0.0;
};

//! @brief Result of resolving a WSL2 distribution and AWS Palace executable.
struct ResolvedPalaceEnvironment {
	std::wstring distro;
	std::string palaceBinaryPath;
	bool found = false;
	std::string diagnosticMessage;
};

//! @brief Manages execution of Linux commands and AWS Palace via wsl.exe on Windows.
//!
//! Features:
//! - Parallel reader threads for stdout and stderr (prevents pipe buffer deadlocks)
//! - High-resolution steady_clock timing (durationMs)
//! - Cooperative & immediate cancellation (requestCancel) via Win32 Event + Job Object
//! - Detached stdin (NUL) so headless background services never block
//! - Universal WSL2 distribution & Palace binary auto-detection (no hardcoded paths)
class WslProcessRunner {
public:
	explicit WslProcessRunner(std::wstring distro = L"");
	~WslProcessRunner();

	WslProcessRunner(const WslProcessRunner&) = delete;
	WslProcessRunner& operator=(const WslProcessRunner&) = delete;
	WslProcessRunner(WslProcessRunner&& other) noexcept;
	WslProcessRunner& operator=(WslProcessRunner&& other) noexcept;

	void setDistro(std::wstring distro);
	const std::wstring& distro() const noexcept { return m_distro; }

	//! @brief Checks whether the configured WSL2 distribution responds (`uname -s`).
	bool isWslAvailable();

	//! @brief Lists installed WSL2 distributions via `wsl.exe -l -q` (default distro first).
	static std::vector<std::wstring> listInstalledDistros();

	//! @brief Resolves the AWS Palace binary inside a specific WSL2 distribution.
	//!
	//! When `requestedBinary` is empty or "auto" (case-insensitive), checks:
	//! 1. Windows env var `OT_PALACE_BIN`
	//! 2. Linux env var `$PALACE_BIN`
	//! 3. `command -v palace` (PATH)
	//! 4. `$HOME/palace_install/bin/palace`
	//! 5. `/opt/palace/bin/palace`
	static std::string resolvePalaceBinaryInDistro(const std::wstring& distro, const std::string& requestedBinary = "auto");

	//! @brief Resolves both WSL2 distribution and AWS Palace binary universally.
	//!
	//! When `requestedDistro` is empty or "Auto" (case-insensitive), checks Windows env var
	//! `OT_PALACE_WSL_DISTRO` first, then probes installed WSL distributions in order.
	static ResolvedPalaceEnvironment resolvePalaceEnvironment(
		const std::string& requestedDistro = "Auto",
		const std::string& requestedBinary = "auto"
	);

	//! @brief Executes a command inside the WSL distribution and streams stdout/stderr live.
	ProcessResult runWslCommand(
		const std::wstring& linuxCommand,
		std::function<void(const std::string&)> onStdOut = nullptr,
		std::function<void(const std::string&)> onStdErr = nullptr,
		const std::wstring& linuxCancelCommand = L""
	);

	//! @brief Signals the currently running command to cancel cleanly.
	void requestCancel();

	//! @brief Resets the cancellation state for subsequent runs.
	void resetCancel();

	bool isCancelRequested() const noexcept {
		return m_cancelRequested.load(std::memory_order_acquire);
	}

private:
	void closeCancelEvent();
	void ensureCancelEvent();

	std::wstring m_distro;
	std::atomic<bool> m_cancelRequested{ false };
	void* m_cancelEvent = nullptr; // Win32 HANDLE kept opaque in header
	mutable std::mutex m_stateMutex;
};
