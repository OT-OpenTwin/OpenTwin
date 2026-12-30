// @otlicense
// File: PalaceResultParser.h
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

#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Eine Zeile aus Palace `eig.csv` (`m, Re{f} (GHz), Im{f} (GHz), Q, Error (Bkwd.), Error (Abs.)`).
 */
struct EigenmodeEntry {
    int modeIndex = 0;
    double freqReGHz = 0.0;
    double freqImGHz = 0.0;
    double qFactor = 0.0;
    double errorBackward = 0.0;
    double errorAbsolute = 0.0;
};

/**
 * @brief Komplett eingelesene `port-S.csv`-Tabelle mit Frequenzachse und S-Parameter-Spalten.
 */
struct SParameterSeries {
    std::string columnName;          ///< z. B. "|S[1][1]| (dB)" oder "arg(S[2][1]) (deg.)"
    std::vector<double> values;
};

struct SParameterTable {
    std::vector<double> frequenciesGHz;
    std::vector<SParameterSeries> series;
};

/**
 * @brief Quadratische N x N Matrix aus `terminal-C.csv` (oder `terminal-Cm.csv`).
 */
struct CapacitanceMatrixResult {
    std::vector<int> terminalIndices;
    std::vector<std::string> columnHeaders;
    std::vector<std::vector<double>> matrixFarad;
};

/**
 * @brief Ergebnis beim Zusammenführen einer verteilten `.pvtu` + `proc*.vtu` zu einer einzelnen `.vtu`.
 */
struct VtuMergeResult {
    std::filesystem::path outputVtuPath;
    std::size_t pieceCount = 0;
    std::size_t totalBytes = 0;
};

/**
 * @brief Parst die von AWS Palace erzeugten ASCII-CSVs (`eig.csv`, `port-S.csv`, `terminal-C.csv`)
 *        und führt verteilte MPI-ParaView-Exports (`.pvtu` + `proc*.vtu`) in eine einzelne `.vtu`-Datei zusammen.
 */
class PalaceResultParser {
public:
    static std::vector<EigenmodeEntry> parseEigenmodesCsv(const std::filesystem::path& csvPath);
    static SParameterTable parseSParametersCsv(const std::filesystem::path& csvPath);
    static CapacitanceMatrixResult parseCapacitanceMatrixCsv(const std::filesystem::path& csvPath);

    static std::string formatEigenmodesSummary(const std::vector<EigenmodeEntry>& modes);
    static std::string formatSParametersSummary(const SParameterTable& table);
    static std::string formatCapacitanceSummary(const CapacitanceMatrixResult& cap);

    /**
     * @brief Sucht rekursiv alle `.pvtu`-Dateien (oder einzelne `proc*.vtu`, falls seriell) unter `paraviewDir`.
     */
    static std::vector<std::filesystem::path> discoverParaviewDatasets(const std::filesystem::path& paraviewDir);

    /**
     * @brief Führt eine Palace `.pvtu`-Metadatei mitsamt den referenzierten `proc*.vtu`-Teilen
     *        verlustfrei zu einer einzigen Multi-`<Piece>`-`.vtu`-Datei zusammen.
     */
    static VtuMergeResult mergePvtuToSingleVtu(
        const std::filesystem::path& pvtuPath,
        const std::filesystem::path& outputVtuPath
    );

    /**
     * @brief Lädt eine `.vtu`-Datei als null-terminierten `std::vector<char>` (`size + 1` Bytes),
     *        genau wie von OpenTwins `EntityResultUnstructuredMeshVtk` / `DataSourceUnstructuredMesh` erwartet.
     */
    static std::vector<char> readVtuNullTerminated(const std::filesystem::path& vtuPath);
};
