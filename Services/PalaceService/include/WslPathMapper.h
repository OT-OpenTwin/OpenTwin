// @otlicense
// File: WslPathMapper.h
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

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>

/**
 * @brief Übertragungs- und Ausführungsmodus zwischen Windows-Host und WSL2-Instanz.
 */
enum class StagingMode {
    SharedHost9P, ///< Direkter Zugriff aus WSL auf ein Windows-Verzeichnis via /mnt/<laufwerk>/... (9P)
    NativeVhdx    ///< Kopieren der Eingaben in das native WSL-Dateisystem (/tmp/...) über \\wsl.localhost\...
};

/**
 * @brief Beschreibt das vorbereitete Arbeitsverzeichnis für einen Palace-Lauf.
 */
struct StagingWorkspace {
    StagingMode mode = StagingMode::NativeVhdx;
    std::string runId;
    std::string linuxWorkDir;              ///< Pfad innerhalb der WSL2-Distribution (z. B. /tmp/palace_...)
    std::filesystem::path winWorkDir;      ///< Unter Windows zugänglicher Pfad (lokal oder \\wsl.localhost\...)
    double prepareTimeMs = 0.0;            ///< Gemessene Vorbereitungszeit in ms
};

/**
 * @brief Ergebnis eines Datei-Staging- oder Rücktransfer-Vorgangs inkl. I/O-Timing.
 */
struct TransferStats {
    std::size_t fileCount = 0;
    std::uintmax_t totalBytes = 0;
    double durationMs = 0.0;
};

/**
 * @brief Übersetzt Pfade zwischen Windows, 9P-Mounts (/mnt/<drive>) und WSL2-UNC (\\wsl.localhost\<distro>)
 *        und verwaltet das Arbeitsverzeichnis-Staging für Modus A (9P) und Modus B (Native VHDX).
 */
class WslPathMapper {
public:
    /**
     * @brief Konvertiert einen Windows-Pfad in den entsprechenden Linux-Pfad innerhalb von WSL2.
     *
     * Unterstützt:
     * - Laufwerkspfade (`C:\Users\foo` -> `/mnt/c/Users/foo`)
     * - WSL-UNC-Pfade (`\\wsl.localhost\FedoraLinux-44\tmp\job1` oder `\\wsl$\...` -> `/tmp/job1`)
     * - Bereits relative Pfade werden vorab zu einem absoluten Windows-Pfad aufgelöst.
     *
     * @throws std::invalid_argument wenn der Pfad leer ist oder ein unbekannter Netzwerk-UNC-Pfad übergeben wird.
     */
    static std::string winToWslMountPath(const std::filesystem::path& winPath);

    /**
     * @brief Konvertiert einen absoluten Linux-Pfad in den Windows-UNC-Pfad (`\\wsl.localhost\<distro>\...`).
     *
     * @param distro Name der WSL2-Distribution (z. B. `L"FedoraLinux-44"`).
     * @param linuxPath Absoluter Linux-Pfad (muss mit `/` beginnen, z. B. `/tmp/palace_run_1`).
     * @throws std::invalid_argument wenn `distro` leer ist oder `linuxPath` nicht mit `/` beginnt.
     */
    static std::filesystem::path wslToWinUncPath(const std::wstring& distro, const std::string& linuxPath);

    /**
     * @brief Formatiert ein Argument sicher mit einfachen Anführungszeichen für eine POSIX-Shell.
     */
    static std::string quotePosixShellArg(const std::string& value);

    /**
     * @brief Erzeugt eine eindeutige Run-ID auf Basis eines Zeitstempels und eines Prozess-Zählers.
     */
    static std::string makeUniqueRunId();

    /**
     * @brief Erstellt das Arbeitsverzeichnis für eine Palace-Simulation gemäß gewähltem StagingMode.
     *
     * - `NativeVhdx`: Erstellt `\\wsl.localhost\<distro><linuxBaseDir>/palace_<runId>` (Standard: `/tmp`).
     * - `SharedHost9P`: Nutzt `hostBaseDir / ("palace_" + runId)` und leitet `linuxWorkDir` via `winToWslMountPath` ab.
     */
    static StagingWorkspace prepareStagingDir(
        const std::wstring& distro,
        StagingMode mode,
        const std::string& runId = {},
        const std::filesystem::path& hostBaseDir = {},
        const std::string& linuxBaseDir = "/var/tmp"
    );

    /**
     * @brief Kopiert eine einzelne Eingabedatei (z. B. model.msh, config.json) in das Staging-Verzeichnis.
     *
     * Ist die Quelldatei bereits exakt die Zieldatei, findet keine unnötige Kopie statt.
     */
    static TransferStats stageInputFile(
        const std::filesystem::path& sourceFile,
        const std::filesystem::path& winStagingDir,
        const std::string& targetFilename = {}
    );

    /**
     * @brief Überträgt Ergebnisdateien aus dem Staging-Verzeichnis zurück in einen Windows-Zielordner.
     *
     * Bei identischem Quell- und Zielpfad (z. B. unter Modus A ohne separaten Exportordner) wird kein Kopiervorgang ausgelöst.
     */
    static TransferStats fetchResultsFromWslDir(
        const std::filesystem::path& winStagingDir,
        const std::filesystem::path& targetWinOutputDir
    );

    /**
     * @brief Removes a temporary staging directory, retrying transient file-lock errors
     *        (e.g. shortly after MPI/WSL2 subprocess termination) with zero delay on immediate success.
     *
     * @return Empty std::error_code on success or if the directory no longer exists; otherwise the final error code.
     */
    static std::error_code removeStagingDir(const std::filesystem::path& winStagingDir);

    /**
     * @brief Removes a temporary staging directory (unless --keep-tmp is active).
     *
     * @return true if an existing staging directory was removed cleanly; false if the path was empty/missing or removal failed.
     */
    static bool cleanupStagingDir(const std::filesystem::path& winStagingDir);
};
