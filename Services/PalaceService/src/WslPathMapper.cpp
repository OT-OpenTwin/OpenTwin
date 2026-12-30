// @otlicense
// File: WslPathMapper.cpp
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
#include "WslPathMapper.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#include <atomic>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::wstring utf8ToWstringAsciiSafe(const std::string& input) {
    return std::wstring(input.begin(), input.end());
}

std::vector<std::string> splitPathComponents(const std::string& normalized) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start < normalized.size()) {
        std::size_t pos = normalized.find('/', start);
        if (pos == std::string::npos) {
            if (start < normalized.size()) {
                parts.push_back(normalized.substr(start));
            }
            break;
        }
        if (pos > start) {
            parts.push_back(normalized.substr(start, pos - start));
        }
        start = pos + 1;
    }
    return parts;
}

std::string normalizeToForwardSlashes(std::string text) {
    for (char& ch : text) {
        if (ch == '\\') {
            ch = '/';
        }
    }
    return text;
}

bool startsWithCaseInsensitive(const std::string& value, const std::string& prefix) {
    if (value.size() < prefix.size()) {
        return false;
    }
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(value[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

std::string WslPathMapper::winToWslMountPath(const fs::path& winPath) {
    if (winPath.empty()) {
        throw std::invalid_argument("WslPathMapper::winToWslMountPath: Path must not be empty.");
    }

    std::string raw = normalizeToForwardSlashes(winPath.string());

    // Case 1: Already a WSL UNC path (//wsl.localhost/<distro>/... or //wsl$/<distro>/...)
    if (startsWithCaseInsensitive(raw, "//wsl.localhost/") || startsWithCaseInsensitive(raw, "//wsl$/")) {
        auto parts = splitPathComponents(raw.substr(2));
        // parts[0] = "wsl.localhost" or "wsl$", parts[1] = distro, parts[2..] = Linux path
        if (parts.size() < 2) {
            throw std::invalid_argument("WslPathMapper::winToWslMountPath: Invalid WSL UNC path: " + raw);
        }
        if (parts.size() == 2) {
            return "/";
        }
        std::string linuxPath;
        for (std::size_t i = 2; i < parts.size(); ++i) {
            linuxPath += "/" + parts[i];
        }
        return linuxPath;
    }

    // Case 2: Generic network UNC paths (e.g. //server/share) are not directly mounted under /mnt/<drive>
    if (raw.size() >= 2 && raw[0] == '/' && raw[1] == '/') {
        throw std::invalid_argument("WslPathMapper::winToWslMountPath: Non-WSL UNC paths are not supported: " + raw);
    }

    // Resolve relative paths to an absolute host path first
    fs::path resolved = winPath.is_absolute() ? winPath : fs::absolute(winPath);
    resolved = resolved.lexically_normal();

    std::string absNorm = normalizeToForwardSlashes(resolved.string());
    if (absNorm.size() < 2 || absNorm[1] != ':' || !std::isalpha(static_cast<unsigned char>(absNorm[0]))) {
        throw std::invalid_argument("WslPathMapper::winToWslMountPath: Expected drive path (<letter>:...), got: " + absNorm);
    }

    const char driveLetter = static_cast<char>(std::tolower(static_cast<unsigned char>(absNorm[0])));
    std::string rest = absNorm.substr(2); // z. B. "/Users/..." oder ""

    if (rest.empty() || rest == "/") {
        return std::string("/mnt/") + driveLetter;
    }
    if (rest.front() != '/') {
        rest.insert(rest.begin(), '/');
    }
    // Abschließenden Slash entfernen
    while (rest.size() > 1 && rest.back() == '/') {
        rest.pop_back();
    }

    return std::string("/mnt/") + driveLetter + rest;
}

fs::path WslPathMapper::wslToWinUncPath(const std::wstring& distro, const std::string& linuxPath) {
    if (distro.empty()) {
        throw std::invalid_argument("WslPathMapper::wslToWinUncPath: WSL distribution name must not be empty.");
    }
    if (linuxPath.empty() || linuxPath.front() != '/') {
        throw std::invalid_argument("WslPathMapper::wslToWinUncPath: Linux path must start with '/': " + linuxPath);
    }

    std::wstring unc = LR"(\\wsl.localhost\)" + distro;
    std::string cleanLinux = linuxPath;
    while (cleanLinux.size() > 1 && cleanLinux.back() == '/') {
        cleanLinux.pop_back();
    }

    for (char ch : cleanLinux) {
        unc.push_back(ch == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(ch)));
    }

    return fs::path(unc);
}

std::string WslPathMapper::quotePosixShellArg(const std::string& value) {
    std::string quoted = "'";
    for (char ch : value) {
        if (ch == '\'') {
            quoted += "'\"'\"'";
        } else {
            quoted.push_back(ch);
        }
    }
    quoted.push_back('\'');
    return quoted;
}

std::string WslPathMapper::makeUniqueRunId() {
    static std::atomic<unsigned int> s_counter{0};
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    const unsigned int seq = s_counter.fetch_add(1, std::memory_order_relaxed);

    std::ostringstream oss;
    oss << ms << "_" << std::setw(3) << std::setfill('0') << seq;
    return oss.str();
}

StagingWorkspace WslPathMapper::prepareStagingDir(
    const std::wstring& distro,
    StagingMode mode,
    const std::string& runId,
    const fs::path& hostBaseDir,
    const std::string& linuxBaseDir
) {
    const auto tStart = std::chrono::steady_clock::now();

    StagingWorkspace ws;
    ws.mode = mode;
    ws.runId = runId.empty() ? makeUniqueRunId() : runId;

    if (mode == StagingMode::NativeVhdx) {
        std::string cleanBase = linuxBaseDir.empty() ? "/var/tmp" : linuxBaseDir;
        if (cleanBase.front() != '/') {
            cleanBase.insert(cleanBase.begin(), '/');
        }
        while (cleanBase.size() > 1 && cleanBase.back() == '/') {
            cleanBase.pop_back();
        }

        ws.linuxWorkDir = cleanBase + "/palace_" + ws.runId;
        ws.winWorkDir = wslToWinUncPath(distro, ws.linuxWorkDir);
    } else {
        fs::path effectiveBase = hostBaseDir.empty() ? fs::temp_directory_path() : hostBaseDir;
        ws.winWorkDir = (effectiveBase / ("palace_" + ws.runId)).lexically_normal();
        ws.linuxWorkDir = winToWslMountPath(ws.winWorkDir);
    }

    fs::create_directories(ws.winWorkDir);

    const auto tEnd = std::chrono::steady_clock::now();
    ws.prepareTimeMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    return ws;
}

TransferStats WslPathMapper::stageInputFile(
    const fs::path& sourceFile,
    const fs::path& winStagingDir,
    const std::string& targetFilename
) {
    const auto tStart = std::chrono::steady_clock::now();

    if (!fs::exists(sourceFile) || !fs::is_regular_file(sourceFile)) {
        throw std::runtime_error("WslPathMapper::stageInputFile: Source file not found: " + sourceFile.string());
    }

    fs::create_directories(winStagingDir);
    const fs::path destName = targetFilename.empty() ? sourceFile.filename() : fs::path(utf8ToWstringAsciiSafe(targetFilename));
    const fs::path destFile = winStagingDir / destName;

    TransferStats stats;
    std::error_code ec;
    const bool alreadySame = fs::equivalent(sourceFile, destFile, ec);
    if (!alreadySame) {
        fs::copy_file(sourceFile, destFile, fs::copy_options::overwrite_existing);
        stats.fileCount = 1;
        stats.totalBytes = fs::file_size(destFile);
    }

    const auto tEnd = std::chrono::steady_clock::now();
    stats.durationMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    return stats;
}

TransferStats WslPathMapper::fetchResultsFromWslDir(
    const fs::path& winStagingDir,
    const fs::path& targetWinOutputDir
) {
    const auto tStart = std::chrono::steady_clock::now();

    TransferStats stats;
    if (!fs::exists(winStagingDir)) {
        throw std::runtime_error("WslPathMapper::fetchResultsFromWslDir: Staging directory does not exist: " + winStagingDir.string());
    }

    fs::create_directories(targetWinOutputDir);

    std::error_code ec;
    if (fs::equivalent(winStagingDir, targetWinOutputDir, ec)) {
        const auto tEnd = std::chrono::steady_clock::now();
        stats.durationMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
        return stats;
    }

    for (const auto& entry : fs::recursive_directory_iterator(winStagingDir)) {
        const fs::path relPath = fs::relative(entry.path(), winStagingDir);
        const fs::path targetPath = targetWinOutputDir / relPath;

        if (entry.is_directory()) {
            fs::create_directories(targetPath);
        } else if (entry.is_regular_file()) {
            fs::create_directories(targetPath.parent_path());
            fs::copy_file(entry.path(), targetPath, fs::copy_options::overwrite_existing);
            ++stats.fileCount;
            stats.totalBytes += entry.file_size();
        }
    }

    const auto tEnd = std::chrono::steady_clock::now();
    stats.durationMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    return stats;
}

std::error_code WslPathMapper::removeStagingDir(const fs::path& winStagingDir) {
    if (winStagingDir.empty()) {
        return std::make_error_code(std::errc::invalid_argument);
    }

    // Files inside a local or \\wsl.localhost staging directory can remain locked briefly
    // after MPI/WSL2 subprocess termination. Retry only transient lock errors, with zero delay on immediate success.
    std::error_code error;
    for (int delayMs : { 0, 25, 50, 100, 200, 400, 800 }) {
        if (delayMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        }
        fs::remove_all(winStagingDir, error);
        if (!error) {
            break;
        }
#ifdef _WIN32
        if (error.category() == std::system_category() &&
            (error.value() == ERROR_SHARING_VIOLATION ||
             error.value() == ERROR_LOCK_VIOLATION ||
             error.value() == ERROR_ACCESS_DENIED ||
             error.value() == ERROR_DIR_NOT_EMPTY)) {
            continue;
        }
#endif
        if (error != std::errc::device_or_resource_busy &&
            error != std::errc::directory_not_empty &&
            error != std::errc::permission_denied) {
            break;
        }
    }
    return error;
}

bool WslPathMapper::cleanupStagingDir(const fs::path& winStagingDir) {
    std::error_code existsEc;
    if (winStagingDir.empty() || !fs::exists(winStagingDir, existsEc)) {
        return false;
    }
    const std::error_code removeEc = removeStagingDir(winStagingDir);
    return !removeEc;
}
