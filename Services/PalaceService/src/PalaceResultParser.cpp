// @otlicense
// File: PalaceResultParser.cpp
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
#include "PalaceResultParser.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

std::string trimCopy(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    return s.substr(start);
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> cols;
    std::stringstream ss(line);
    std::string item;
    while (std::getline(ss, item, ',')) {
        cols.push_back(trimCopy(std::move(item)));
    }
    return cols;
}

struct CsvData {
    std::vector<std::string> headers;
    std::vector<std::vector<double>> rows;
};

CsvData readNumericCsvFile(const fs::path& csvPath) {
    if (!fs::exists(csvPath) || !fs::is_regular_file(csvPath)) {
        throw std::runtime_error("PalaceResultParser: CSV file not found: " + csvPath.string());
    }

    std::ifstream ifs(csvPath);
    if (!ifs.is_open()) {
        throw std::runtime_error("PalaceResultParser: Failed to open CSV file: " + csvPath.string());
    }

    CsvData data;
    std::string line;
    bool headerRead = false;
    while (std::getline(ifs, line)) {
        const std::string trimmed = trimCopy(line);
        if (trimmed.empty()) {
            continue;
        }
        auto cells = splitCsvLine(trimmed);
        if (!headerRead) {
            data.headers = std::move(cells);
            headerRead = true;
            continue;
        }
        std::vector<double> numericRow;
        numericRow.reserve(cells.size());
        for (const auto& cell : cells) {
            numericRow.push_back(std::stod(cell));
        }
        data.rows.push_back(std::move(numericRow));
    }
    return data;
}

std::string readFileText(const fs::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        throw std::runtime_error("PalaceResultParser: Failed to read file: " + path.string());
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

} // namespace

std::vector<EigenmodeEntry> PalaceResultParser::parseEigenmodesCsv(const fs::path& csvPath) {
    const CsvData csv = readNumericCsvFile(csvPath);
    std::vector<EigenmodeEntry> entries;
    entries.reserve(csv.rows.size());

    for (const auto& row : csv.rows) {
        if (row.size() < 4) {
            continue;
        }
        EigenmodeEntry e;
        e.modeIndex = static_cast<int>(row[0] + 0.5);
        e.freqReGHz = row[1];
        e.freqImGHz = row[2];
        e.qFactor = row[3];
        if (row.size() > 4) e.errorBackward = row[4];
        if (row.size() > 5) e.errorAbsolute = row[5];
        entries.push_back(e);
    }
    return entries;
}

SParameterTable PalaceResultParser::parseSParametersCsv(const fs::path& csvPath) {
    const CsvData csv = readNumericCsvFile(csvPath);
    SParameterTable table;
    if (csv.headers.size() < 2) {
        return table;
    }

    const std::size_t colCount = csv.headers.size();
    table.series.resize(colCount - 1);
    for (std::size_t c = 1; c < colCount; ++c) {
        table.series[c - 1].columnName = csv.headers[c];
        table.series[c - 1].values.reserve(csv.rows.size());
    }
    table.frequenciesGHz.reserve(csv.rows.size());

    for (const auto& row : csv.rows) {
        if (row.size() < colCount) {
            continue;
        }
        table.frequenciesGHz.push_back(row[0]);
        for (std::size_t c = 1; c < colCount; ++c) {
            table.series[c - 1].values.push_back(row[c]);
        }
    }
    return table;
}

CapacitanceMatrixResult PalaceResultParser::parseCapacitanceMatrixCsv(const fs::path& csvPath) {
    const CsvData csv = readNumericCsvFile(csvPath);
    CapacitanceMatrixResult cap;
    if (csv.headers.size() < 2) {
        return cap;
    }

    cap.columnHeaders.assign(csv.headers.begin() + 1, csv.headers.end());
    for (const auto& row : csv.rows) {
        if (row.size() < csv.headers.size()) {
            continue;
        }
        cap.terminalIndices.push_back(static_cast<int>(row[0] + 0.5));
        cap.matrixFarad.emplace_back(row.begin() + 1, row.end());
    }
    return cap;
}

std::string PalaceResultParser::formatEigenmodesSummary(const std::vector<EigenmodeEntry>& modes) {
    std::ostringstream oss;
    oss << "Eigenmodes (" << modes.size() << "):\n"
        << "  Mode | Re{f} (GHz)   | Im{f} (GHz)   | Q            | Err(Abs)\n"
        << "  -----+---------------+---------------+--------------+-----------\n";
    for (const auto& m : modes) {
        oss << "  " << std::setw(4) << m.modeIndex << " | "
            << std::setw(13) << std::setprecision(6) << std::fixed << m.freqReGHz << " | "
            << std::setw(13) << std::setprecision(6) << std::scientific << m.freqImGHz << " | "
            << std::setw(12) << std::setprecision(4) << std::fixed << m.qFactor << " | "
            << std::scientific << std::setprecision(2) << m.errorAbsolute << "\n";
    }
    return oss.str();
}

std::string PalaceResultParser::formatSParametersSummary(const SParameterTable& table) {
    std::ostringstream oss;
    oss << "S-Parameter points: " << table.frequenciesGHz.size()
        << ", series: " << table.series.size() << "\n";
    if (!table.frequenciesGHz.empty()) {
        oss << "  Frequency range: " << table.frequenciesGHz.front()
            << " .. " << table.frequenciesGHz.back() << " GHz\n";
    }
    for (const auto& s : table.series) {
        oss << "  - " << s.columnName << " (" << s.values.size() << " values)\n";
    }
    return oss.str();
}

std::string PalaceResultParser::formatCapacitanceSummary(const CapacitanceMatrixResult& cap) {
    std::ostringstream oss;
    oss << "Capacitance matrix (" << cap.matrixFarad.size() << "x" << cap.columnHeaders.size() << "):\n";
    for (std::size_t i = 0; i < cap.matrixFarad.size(); ++i) {
        oss << "  i=" << cap.terminalIndices[i] << ": ";
        for (std::size_t j = 0; j < cap.matrixFarad[i].size(); ++j) {
            if (j > 0) oss << ", ";
            oss << std::scientific << std::setprecision(6) << cap.matrixFarad[i][j] << " F";
        }
        oss << "\n";
    }
    return oss.str();
}

std::vector<fs::path> PalaceResultParser::discoverParaviewDatasets(const fs::path& paraviewDir) {
    std::vector<fs::path> datasets;
    if (!fs::exists(paraviewDir)) {
        return datasets;
    }
    for (const auto& entry : fs::recursive_directory_iterator(paraviewDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".pvtu") {
            datasets.push_back(entry.path());
        }
    }
    std::sort(datasets.begin(), datasets.end());
    return datasets;
}

VtuMergeResult PalaceResultParser::mergePvtuToSingleVtu(
    const fs::path& pvtuPath,
    const fs::path& outputVtuPath
) {
    if (!fs::exists(pvtuPath) || !fs::is_regular_file(pvtuPath)) {
        throw std::runtime_error("PalaceResultParser: PVTU file not found: " + pvtuPath.string());
    }

    const std::string pvtuText = readFileText(pvtuPath);
    const fs::path baseDir = pvtuPath.parent_path();

    static const std::regex kPieceSourceRegex(R"REGEX(<Piece\s+Source\s*=\s*"([^"]+)"\s*/?>)REGEX");
    std::vector<fs::path> pieceFiles;
    auto begin = std::sregex_iterator(pvtuText.begin(), pvtuText.end(), kPieceSourceRegex);
    auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        pieceFiles.push_back(baseDir / (*it)[1].str());
    }

    if (pieceFiles.empty()) {
        throw std::runtime_error("PalaceResultParser: No <Piece Source=.../> entries found in " + pvtuPath.string());
    }

    if (outputVtuPath.has_parent_path()) {
        fs::create_directories(outputVtuPath.parent_path());
    }
    std::ofstream out(outputVtuPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("PalaceResultParser: Failed to write output VTU file: " + outputVtuPath.string());
    }

    std::size_t writtenBytes = 0;
    for (std::size_t idx = 0; idx < pieceFiles.size(); ++idx) {
        const std::string pieceXml = readFileText(pieceFiles[idx]);

        const std::size_t pieceStart = pieceXml.find("<Piece");
        const std::size_t pieceEndTag = pieceXml.find("</Piece>", pieceStart == std::string::npos ? 0 : pieceStart);
        if (pieceStart == std::string::npos || pieceEndTag == std::string::npos) {
            throw std::runtime_error("PalaceResultParser: Invalid VTU <Piece> block in " + pieceFiles[idx].string());
        }
        const std::size_t pieceEnd = pieceEndTag + std::string("</Piece>").size();

        if (idx == 0) {
            // XML-Deklaration + <VTKFile ...> + <UnstructuredGrid> aus dem ersten Piece übernehmen
            const std::string header = pieceXml.substr(0, pieceStart);
            out.write(header.data(), static_cast<std::streamsize>(header.size()));
            writtenBytes += header.size();
        }

        const std::size_t pieceLen = pieceEnd - pieceStart;
        out.write(pieceXml.data() + pieceStart, static_cast<std::streamsize>(pieceLen));
        out.put('\n');
        writtenBytes += pieceLen + 1;
    }

    static constexpr const char kFooter[] = "</UnstructuredGrid>\n</VTKFile>\n";
    out.write(kFooter, sizeof(kFooter) - 1);
    writtenBytes += sizeof(kFooter) - 1;

    VtuMergeResult res;
    res.outputVtuPath = outputVtuPath;
    res.pieceCount = pieceFiles.size();
    res.totalBytes = writtenBytes;
    return res;
}

std::vector<char> PalaceResultParser::readVtuNullTerminated(const fs::path& vtuPath) {
    if (!fs::exists(vtuPath) || !fs::is_regular_file(vtuPath)) {
        throw std::runtime_error("PalaceResultParser: VTU file not found: " + vtuPath.string());
    }
    std::ifstream ifs(vtuPath, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) {
        throw std::runtime_error("PalaceResultParser: Failed to open VTU file: " + vtuPath.string());
    }
    const std::streamsize size = ifs.tellg();
    ifs.seekg(0, std::ios::beg);

    std::vector<char> buffer(static_cast<std::size_t>(size) + 1U, '\0');
    if (size > 0) {
        if (!ifs.read(buffer.data(), size)) {
            throw std::runtime_error("PalaceResultParser: Failed to read VTU file: " + vtuPath.string());
        }
    }
    buffer.back() = '\0'; // Zwingend für OpenTwin DataSourceUnstructuredMesh (std::string(data.data()))
    return buffer;
}
