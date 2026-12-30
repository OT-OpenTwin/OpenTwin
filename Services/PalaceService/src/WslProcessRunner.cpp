// @otlicense
// File: WslProcessRunner.cpp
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

#include "WslProcessRunner.h"
#include "WslPathMapper.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <thread>
#include <utility>
#include <vector>

namespace {

std::string trimAscii(std::string value) {
	while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ' || value.back() == '\t' || value.back() == '\0')) {
		value.pop_back();
	}
	std::size_t start = 0;
	while (start < value.size() && (value[start] == ' ' || value[start] == '\t' || value[start] == '\0')) {
		++start;
	}
	return value.substr(start);
}

std::wstring trimWide(std::wstring value) {
	while (!value.empty() && (value.back() == L'\r' || value.back() == L'\n' || value.back() == L' ' || value.back() == L'\t' || value.back() == L'\0' || value.back() == 0xFEFF)) {
		value.pop_back();
	}
	std::size_t start = 0;
	while (start < value.size() && (value[start] == L' ' || value[start] == L'\t' || value[start] == L'\0' || value[start] == 0xFEFF)) {
		++start;
	}
	return value.substr(start);
}

std::string toLowerAscii(std::string value) {
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
		return static_cast<char>(std::tolower(ch));
	});
	return value;
}

bool isAutoValue(const std::string& value) {
	const std::string lowered = toLowerAscii(trimAscii(value));
	return lowered.empty() || lowered == "auto" || lowered == "default";
}

std::wstring utf8ToWide(const std::string& utf8) {
	if (utf8.empty()) {
		return {};
	}
	const int required = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
	if (required <= 0) {
		return {};
	}
	std::wstring result(static_cast<std::size_t>(required), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), result.data(), required);
	return result;
}

std::string wideToUtf8(const std::wstring& wide) {
	if (wide.empty()) {
		return {};
	}
	const int required = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
	if (required <= 0) {
		return {};
	}
	std::string result(static_cast<std::size_t>(required), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), result.data(), required, nullptr, nullptr);
	return result;
}

std::string getWinEnvVar(const wchar_t* name) {
	const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
	if (size == 0) {
		return {};
	}
	std::wstring buffer(size, L'\0');
	const DWORD written = GetEnvironmentVariableW(name, buffer.data(), size);
	if (written == 0) {
		return {};
	}
	buffer.resize(written);
	return trimAscii(wideToUtf8(buffer));
}

void readPipeLoop(
	HANDLE hReadPipe,
	std::string& sink,
	const std::function<void(const std::string&)>& callback
) {
	char buffer[4096];
	DWORD bytesRead = 0;
	while (ReadFile(hReadPipe, buffer, sizeof(buffer), &bytesRead, nullptr) && bytesRead > 0) {
		std::string chunk(buffer, bytesRead);
		sink += chunk;
		if (callback) {
			callback(chunk);
		}
	}
}

void runQuickCancelCleanup(const std::wstring& distro, const std::wstring& linuxCancelCommand) {
	if (linuxCancelCommand.empty()) {
		return;
	}

	std::wstring cmdLine = distro.empty()
		? (L"wsl.exe -- " + linuxCancelCommand)
		: (L"wsl.exe -d " + distro + L" -- " + linuxCancelCommand);

	std::vector<wchar_t> buf(cmdLine.begin(), cmdLine.end());
	buf.push_back(L'\0');

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
		WaitForSingleObject(pi.hProcess, 3000);
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
	}
}

std::string captureRawProcessStdOut(const std::wstring& commandLine, int& outExitCode) {
	outExitCode = -1;

	SECURITY_ATTRIBUTES sa{};
	sa.nLength = sizeof(SECURITY_ATTRIBUTES);
	sa.bInheritHandle = TRUE;

	HANDLE hRead = nullptr;
	HANDLE hWrite = nullptr;
	if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
		return {};
	}
	SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

	HANDLE hNullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	si.hStdOutput = hWrite;
	si.hStdError = hWrite;
	si.hStdInput = (hNullInput != INVALID_HANDLE_VALUE) ? hNullInput : GetStdHandle(STD_INPUT_HANDLE);
	si.dwFlags |= STARTF_USESTDHANDLES;

	PROCESS_INFORMATION pi{};
	std::vector<wchar_t> cmdBuffer(commandLine.begin(), commandLine.end());
	cmdBuffer.push_back(L'\0');

	const BOOL ok = CreateProcessW(nullptr, cmdBuffer.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
	CloseHandle(hWrite);
	if (hNullInput != INVALID_HANDLE_VALUE) {
		CloseHandle(hNullInput);
	}
	if (!ok) {
		CloseHandle(hRead);
		return {};
	}

	std::string raw;
	readPipeLoop(hRead, raw, nullptr);
	WaitForSingleObject(pi.hProcess, 5000);

	DWORD code = 1;
	if (GetExitCodeProcess(pi.hProcess, &code)) {
		outExitCode = static_cast<int>(code);
	}

	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	CloseHandle(hRead);
	return raw;
}

bool isIgnoredSystemDistro(const std::wstring& distro) {
	const std::string lower = toLowerAscii(wideToUtf8(distro));
	return lower.rfind("docker-desktop", 0) == 0;
}

} // namespace

WslProcessRunner::WslProcessRunner(std::wstring distro)
	: m_distro(std::move(distro)) {
	ensureCancelEvent();
}

WslProcessRunner::~WslProcessRunner() {
	closeCancelEvent();
}

WslProcessRunner::WslProcessRunner(WslProcessRunner&& other) noexcept
	: m_distro(std::move(other.m_distro)),
	  m_cancelRequested(other.m_cancelRequested.load(std::memory_order_acquire)),
	  m_cancelEvent(other.m_cancelEvent) {
	other.m_cancelEvent = nullptr;
	other.m_cancelRequested.store(false, std::memory_order_release);
}

WslProcessRunner& WslProcessRunner::operator=(WslProcessRunner&& other) noexcept {
	if (this != &other) {
		std::lock_guard<std::mutex> lock(m_stateMutex);
		closeCancelEvent();
		m_distro = std::move(other.m_distro);
		m_cancelRequested.store(other.m_cancelRequested.load(std::memory_order_acquire), std::memory_order_release);
		m_cancelEvent = other.m_cancelEvent;
		other.m_cancelEvent = nullptr;
		other.m_cancelRequested.store(false, std::memory_order_release);
	}
	return *this;
}

void WslProcessRunner::setDistro(std::wstring distro) {
	std::lock_guard<std::mutex> lock(m_stateMutex);
	m_distro = std::move(distro);
}

void WslProcessRunner::ensureCancelEvent() {
	if (m_cancelEvent == nullptr) {
		m_cancelEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	}
}

void WslProcessRunner::closeCancelEvent() {
	if (m_cancelEvent != nullptr) {
		CloseHandle(static_cast<HANDLE>(m_cancelEvent));
		m_cancelEvent = nullptr;
	}
}

void WslProcessRunner::requestCancel() {
	m_cancelRequested.store(true, std::memory_order_release);
	std::lock_guard<std::mutex> lock(m_stateMutex);
	if (m_cancelEvent != nullptr) {
		SetEvent(static_cast<HANDLE>(m_cancelEvent));
	}
}

void WslProcessRunner::resetCancel() {
	m_cancelRequested.store(false, std::memory_order_release);
	std::lock_guard<std::mutex> lock(m_stateMutex);
	if (m_cancelEvent != nullptr) {
		ResetEvent(static_cast<HANDLE>(m_cancelEvent));
	}
}

bool WslProcessRunner::isWslAvailable() {
	const auto res = runWslCommand(L"uname -s");
	return res.success && res.exitCode == 0;
}

std::vector<std::wstring> WslProcessRunner::listInstalledDistros() {
	int exitCode = -1;
	const std::string raw = captureRawProcessStdOut(L"wsl.exe -l -q", exitCode);
	if (exitCode != 0 || raw.empty()) {
		return {};
	}

	// wsl.exe -l -q emits UTF-16LE on Windows (alternating null bytes). Handle both UTF-16LE and UTF-8.
	std::wstring decoded;
	const bool looksUtf16Le = (raw.size() >= 2 && (raw[1] == '\0' || (static_cast<unsigned char>(raw[0]) == 0xFF && static_cast<unsigned char>(raw[1]) == 0xFE)));
	if (looksUtf16Le) {
		const std::size_t count = raw.size() / 2;
		decoded.resize(count);
		for (std::size_t i = 0; i < count; ++i) {
			const unsigned char lo = static_cast<unsigned char>(raw[2 * i]);
			const unsigned char hi = static_cast<unsigned char>(raw[2 * i + 1]);
			decoded[i] = static_cast<wchar_t>(lo | (hi << 8));
		}
	} else {
		decoded = utf8ToWide(raw);
	}

	std::vector<std::wstring> distros;
	std::size_t pos = 0;
	while (pos < decoded.size()) {
		const std::size_t nl = decoded.find(L'\n', pos);
		const std::wstring line = (nl == std::wstring::npos) ? decoded.substr(pos) : decoded.substr(pos, nl - pos);
		const std::wstring cleaned = trimWide(line);
		if (!cleaned.empty()) {
			distros.push_back(cleaned);
		}
		if (nl == std::wstring::npos) {
			break;
		}
		pos = nl + 1;
	}
	return distros;
}

std::string WslProcessRunner::resolvePalaceBinaryInDistro(const std::wstring& distro, const std::string& requestedBinary) {
	WslProcessRunner probeRunner(distro);
	if (!probeRunner.isWslAvailable()) {
		return {};
	}

	std::string effectiveRequest = trimAscii(requestedBinary);
	if (isAutoValue(effectiveRequest)) {
		const std::string envOverride = getWinEnvVar(L"OT_PALACE_BIN");
		if (!envOverride.empty() && !isAutoValue(envOverride)) {
			effectiveRequest = envOverride;
		}
	}

	std::string bashScript;
	if (!isAutoValue(effectiveRequest)) {
		// Expand leading '~/' or '$HOME' safely while still checking executable permission.
		if (effectiveRequest == "~" || effectiveRequest.rfind("~/", 0) == 0) {
			const std::string suffix = effectiveRequest.substr(1);
			bashScript = "p=\"$HOME\"" + WslPathMapper::quotePosixShellArg(suffix) + "; [ -x \"$p\" ] && printf '%s' \"$p\"";
		} else if (effectiveRequest.rfind("$HOME/", 0) == 0) {
			const std::string suffix = effectiveRequest.substr(5);
			bashScript = "p=\"$HOME\"" + WslPathMapper::quotePosixShellArg(suffix) + "; [ -x \"$p\" ] && printf '%s' \"$p\"";
		} else {
			const std::string quoted = WslPathMapper::quotePosixShellArg(effectiveRequest);
			bashScript = "if [ -x " + quoted + " ]; then printf '%s' " + quoted + "; else command -v " + quoted + " 2>/dev/null; fi";
		}
	} else {
		bashScript =
			"for p in \"$PALACE_BIN\" \"$(command -v palace 2>/dev/null)\" \"$HOME/palace_install/bin/palace\" \"/opt/palace/bin/palace\"; do "
			"if [ -n \"$p\" ] && [ -x \"$p\" ]; then printf '%s' \"$p\"; exit 0; fi; "
			"done; exit 1";
	}

	const std::wstring wslCmd = L"bash -lc " + utf8ToWide(WslPathMapper::quotePosixShellArg(bashScript));
	const ProcessResult res = probeRunner.runWslCommand(wslCmd);
	if (!res.success) {
		return {};
	}
	return trimAscii(res.stdOut);
}

ResolvedPalaceEnvironment WslProcessRunner::resolvePalaceEnvironment(
	const std::string& requestedDistro,
	const std::string& requestedBinary
) {
	ResolvedPalaceEnvironment out;

	std::string distroSpec = trimAscii(requestedDistro);
	if (isAutoValue(distroSpec)) {
		const std::string envDistro = getWinEnvVar(L"OT_PALACE_WSL_DISTRO");
		if (!envDistro.empty() && !isAutoValue(envDistro)) {
			distroSpec = envDistro;
		}
	}

	if (!isAutoValue(distroSpec)) {
		const std::wstring wDistro = utf8ToWide(distroSpec);
		const std::string binPath = resolvePalaceBinaryInDistro(wDistro, requestedBinary);
		if (!binPath.empty()) {
			out.distro = wDistro;
			out.palaceBinaryPath = binPath;
			out.found = true;
			out.diagnosticMessage = "Resolved AWS Palace in WSL distribution '" + distroSpec + "' at '" + binPath + "'.";
		} else {
			out.diagnosticMessage = "AWS Palace binary ('" + requestedBinary + "') not found in WSL distribution '" + distroSpec + "'.";
		}
		return out;
	}

	const std::vector<std::wstring> distros = listInstalledDistros();
	if (distros.empty()) {
		out.diagnosticMessage = "No installed WSL2 distributions detected via 'wsl.exe -l -q'.";
		return out;
	}

	for (const std::wstring& candidate : distros) {
		if (isIgnoredSystemDistro(candidate)) {
			continue;
		}
		const std::string binPath = resolvePalaceBinaryInDistro(candidate, requestedBinary);
		if (!binPath.empty()) {
			out.distro = candidate;
			out.palaceBinaryPath = binPath;
			out.found = true;
			out.diagnosticMessage = "Auto-detected AWS Palace in WSL distribution '" + wideToUtf8(candidate) + "' at '" + binPath + "'.";
			return out;
		}
	}

	out.diagnosticMessage = "AWS Palace binary ('" + requestedBinary + "') was not found in any installed WSL2 distribution.";
	return out;
}

ProcessResult WslProcessRunner::runWslCommand(
	const std::wstring& linuxCommand,
	std::function<void(const std::string&)> onStdOut,
	std::function<void(const std::string&)> onStdErr,
	const std::wstring& linuxCancelCommand
) {
	const auto tStart = std::chrono::steady_clock::now();
	ProcessResult result;

	std::wstring activeDistro;
	HANDLE cancelHandle = nullptr;
	{
		std::lock_guard<std::mutex> lock(m_stateMutex);
		ensureCancelEvent();
		if (m_cancelRequested.load(std::memory_order_acquire)) {
			result.cancelled = true;
			result.stdErr = "Cancelled before process start.";
			return result;
		}
		if (m_cancelEvent != nullptr) {
			ResetEvent(static_cast<HANDLE>(m_cancelEvent));
		}
		activeDistro = m_distro;
		cancelHandle = static_cast<HANDLE>(m_cancelEvent);
	}

	const std::wstring cmdLine = activeDistro.empty()
		? (L"wsl.exe -- " + linuxCommand)
		: (L"wsl.exe -d " + activeDistro + L" -- " + linuxCommand);

	SECURITY_ATTRIBUTES sa{};
	sa.nLength = sizeof(SECURITY_ATTRIBUTES);
	sa.bInheritHandle = TRUE;
	sa.lpSecurityDescriptor = nullptr;

	HANDLE hStdOutRead = nullptr;
	HANDLE hStdOutWrite = nullptr;
	HANDLE hStdErrRead = nullptr;
	HANDLE hStdErrWrite = nullptr;

	if (!CreatePipe(&hStdOutRead, &hStdOutWrite, &sa, 0)) {
		result.stdErr = "Failed to create StdOut pipe.";
		return result;
	}
	SetHandleInformation(hStdOutRead, HANDLE_FLAG_INHERIT, 0);

	if (!CreatePipe(&hStdErrRead, &hStdErrWrite, &sa, 0)) {
		CloseHandle(hStdOutRead);
		CloseHandle(hStdOutWrite);
		result.stdErr = "Failed to create StdErr pipe.";
		return result;
	}
	SetHandleInformation(hStdErrRead, HANDLE_FLAG_INHERIT, 0);

	HANDLE hNullInput = CreateFileW(
		L"NUL",
		GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		&sa,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		nullptr
	);

	HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
	if (hJob != nullptr) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
		jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
	}

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	si.hStdOutput = hStdOutWrite;
	si.hStdError = hStdErrWrite;
	si.hStdInput = (hNullInput != INVALID_HANDLE_VALUE) ? hNullInput : GetStdHandle(STD_INPUT_HANDLE);
	si.dwFlags |= STARTF_USESTDHANDLES;

	PROCESS_INFORMATION pi{};
	std::vector<wchar_t> cmdBuffer(cmdLine.begin(), cmdLine.end());
	cmdBuffer.push_back(L'\0');

	const BOOL procCreated = CreateProcessW(
		nullptr,
		cmdBuffer.data(),
		nullptr,
		nullptr,
		TRUE,
		CREATE_NO_WINDOW,
		nullptr,
		nullptr,
		&si,
		&pi
	);

	CloseHandle(hStdOutWrite);
	CloseHandle(hStdErrWrite);
	if (hNullInput != INVALID_HANDLE_VALUE) {
		CloseHandle(hNullInput);
	}

	if (!procCreated) {
		if (hJob != nullptr) {
			CloseHandle(hJob);
		}
		CloseHandle(hStdOutRead);
		CloseHandle(hStdErrRead);
		result.stdErr = "CreateProcessW(wsl.exe) failed with error code: " + std::to_string(GetLastError());
		const auto tEnd = std::chrono::steady_clock::now();
		result.durationMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
		return result;
	}

	if (hJob != nullptr) {
		AssignProcessToJobObject(hJob, pi.hProcess);
	}

	std::thread stdoutThread(readPipeLoop, hStdOutRead, std::ref(result.stdOut), std::cref(onStdOut));
	std::thread stderrThread(readPipeLoop, hStdErrRead, std::ref(result.stdErr), std::cref(onStdErr));

	bool cancelledNow = false;
	if (cancelHandle != nullptr) {
		HANDLE waitHandles[2] = { pi.hProcess, cancelHandle };
		const DWORD waitResult = WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);
		if (waitResult == WAIT_OBJECT_0 + 1) {
			cancelledNow = true;
			if (!linuxCancelCommand.empty()) {
				runQuickCancelCleanup(activeDistro, linuxCancelCommand);
			}
			if (hJob != nullptr) {
				if (TerminateJobObject(hJob, 130)) {
					WaitForSingleObject(pi.hProcess, INFINITE);
				} else {
					WaitForSingleObject(pi.hProcess, 3000);
				}
			} else {
				if (TerminateProcess(pi.hProcess, 130)) {
					WaitForSingleObject(pi.hProcess, INFINITE);
				} else {
					WaitForSingleObject(pi.hProcess, 3000);
				}
			}
		}
	} else {
		WaitForSingleObject(pi.hProcess, INFINITE);
	}

	if (stdoutThread.joinable()) {
		stdoutThread.join();
	}
	if (stderrThread.joinable()) {
		stderrThread.join();
	}

	DWORD exitCode = 1;
	if (GetExitCodeProcess(pi.hProcess, &exitCode)) {
		result.exitCode = static_cast<int>(exitCode);
	}
	result.cancelled = cancelledNow || m_cancelRequested.load(std::memory_order_acquire);
	result.success = (!result.cancelled && result.exitCode == 0);

	if (hJob != nullptr) {
		CloseHandle(hJob);
	}
	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	CloseHandle(hStdOutRead);
	CloseHandle(hStdErrRead);

	const auto tEnd = std::chrono::steady_clock::now();
	result.durationMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
	return result;
}
