// @otlicense
// File: GmshMeshInspector.cpp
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
#include "GmshMeshInspector.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

std::string trimLine(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    return s.substr(start);
}

bool readAsciiLine(std::istream& in, std::string& outLine) {
    if (!std::getline(in, outLine)) {
        return false;
    }
    if (!outLine.empty() && outLine.back() == '\r') {
        outLine.pop_back();
    }
    return true;
}

template <typename T>
bool readBinaryValue(std::istream& in, T& value) {
    return static_cast<bool>(in.read(reinterpret_cast<char*>(&value), sizeof(T)));
}

void skipBinaryBytes(std::istream& in, std::uint64_t byteCount) {
    in.seekg(static_cast<std::streamoff>(byteCount), std::ios::cur);
}

void addElementTypeCount(MeshElementStats& stats, int elemType, std::uint64_t count) {
    stats.countsByGmshType[elemType] += count;
    switch (elemType) {
        case 15: // 1-node point
            stats.points += count;
            break;
        case 1:  // 2-node line
        case 8:  // 3-node second order line
        case 26: // 4-node third order line
        case 27: // 5-node fourth order line
            stats.lines += count;
            break;
        case 2:  // 3-node triangle
        case 9:  // 6-node second order triangle
        case 20: // 9-node incomplete cubic triangle
        case 21: // 10-node cubic triangle
            stats.triangles += count;
            break;
        case 3:  // 4-node quadrangle
        case 10: // 9-node second order quadrangle
        case 16: // 8-node serendipity quadrangle
            stats.quads += count;
            break;
        case 4:  // 4-node tetrahedron
        case 11: // 10-node second order tetrahedron
        case 29: // 20-node cubic tetrahedron
            stats.tetrahedra += count;
            break;
        case 5:  // 8-node hexahedron
        case 12: // 27-node second order hexahedron
        case 17: // 20-node serendipity hexahedron
            stats.hexahedra += count;
            break;
        case 6:  // 6-node prism
        case 13: // 18-node second order prism
        case 18: // 15-node serendipity prism
            stats.prisms += count;
            break;
        case 7:  // 5-node pyramid
        case 14: // 14-node second order pyramid
        case 19: // 13-node serendipity pyramid
            stats.pyramids += count;
            break;
        default:
            stats.otherElements += count;
            break;
    }
}

void parseVersionComponents(const std::string& versionStr, int& major, int& minor) {
    major = 0;
    minor = 0;
    const auto dot = versionStr.find('.');
    try {
        if (dot == std::string::npos) {
            major = std::stoi(versionStr);
        } else {
            major = std::stoi(versionStr.substr(0, dot));
            minor = std::stoi(versionStr.substr(dot + 1));
        }
    } catch (...) {
        major = 0;
        minor = 0;
    }
}

bool parsePhysicalNameLine(const std::string& line, PhysicalGroupInfo& outGroup) {
    std::istringstream iss(line);
    if (!(iss >> outGroup.dimension >> outGroup.tag)) {
        return false;
    }

    // Rest der Zeile enthält den Namen in Anführungszeichen, z. B. "domain" oder "*Box1"
    std::string rest;
    std::getline(iss, rest);
    rest = trimLine(rest);
    if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') {
        outGroup.rawName = rest.substr(1, rest.size() - 2);
    } else {
        outGroup.rawName = rest;
    }

    outGroup.kind = GmshMeshInspector::classifyPhysicalGroup(
        outGroup.dimension,
        outGroup.rawName,
        outGroup.cleanName
    );
    return true;
}

void parseMsh22Elements(std::ifstream& in, GmshMeshInfo& info) {
    std::string countLine;
    if (!readAsciiLine(in, countLine)) {
        return;
    }
    const std::uint64_t numElements = std::stoull(trimLine(countLine));
    info.stats.totalElements = numElements;

    if (!info.isBinary) {
        std::uint64_t parsed = 0;
        std::string line;
        while (parsed < numElements && readAsciiLine(in, line)) {
            const std::string clean = trimLine(line);
            if (clean.empty()) {
                continue;
            }
            if (clean == "$EndElements") {
                break;
            }
            std::istringstream iss(clean);
            std::uint64_t elemTag = 0;
            int elemType = 0;
            if (iss >> elemTag >> elemType) {
                addElementTypeCount(info.stats, elemType, 1);
            }
            ++parsed;
        }
        info.elementStatsComplete = (parsed == numElements);
    } else {
        std::uint64_t parsed = 0;
        while (parsed < numElements && in.good()) {
            std::int32_t header[3] = {0, 0, 0}; // elemType, numElemsFollowing, numTags
            if (!readBinaryValue(in, header)) {
                break;
            }
            const int elemType = header[0];
            const std::uint64_t blockCount = static_cast<std::uint64_t>(header[1]);
            const std::uint64_t numTags = static_cast<std::uint64_t>(header[2]);
            const int nodesPerElem = GmshMeshInspector::nodesPerGmshElementType(elemType);
            if (nodesPerElem <= 0) {
                break;
            }

            addElementTypeCount(info.stats, elemType, blockCount);

            // Pro Element: 1 int32 tag + numTags int32s + nodesPerElem int32s
            const std::uint64_t intsPerElem = 1ULL + numTags + static_cast<std::uint64_t>(nodesPerElem);
            skipBinaryBytes(in, blockCount * intsPerElem * 4ULL);
            parsed += blockCount;
        }
        info.elementStatsComplete = (parsed == numElements);
    }
}

void parseMsh41Elements(std::ifstream& in, GmshMeshInfo& info) {
    std::string headerLine;
    if (!readAsciiLine(in, headerLine)) {
        return;
    }
    std::istringstream hiss(headerLine);
    std::uint64_t numEntityBlocks = 0;
    std::uint64_t numElements = 0;
    std::uint64_t minTag = 0;
    std::uint64_t maxTag = 0;
    if (!(hiss >> numEntityBlocks >> numElements >> minTag >> maxTag)) {
        return;
    }
    info.stats.totalElements = numElements;

    if (!info.isBinary) {
        std::uint64_t parsed = 0;
        for (std::uint64_t block = 0; block < numEntityBlocks; ++block) {
            std::string blockLine;
            if (!readAsciiLine(in, blockLine)) {
                return;
            }
            std::istringstream bss(blockLine);
            int entityDim = 0;
            int entityTag = 0;
            int elemType = 0;
            std::uint64_t elemsInBlock = 0;
            if (!(bss >> entityDim >> entityTag >> elemType >> elemsInBlock)) {
                return;
            }
            addElementTypeCount(info.stats, elemType, elemsInBlock);
            std::string elemLine;
            for (std::uint64_t e = 0; e < elemsInBlock; ++e) {
                if (!readAsciiLine(in, elemLine)) {
                    return;
                }
            }
            parsed += elemsInBlock;
        }
        info.elementStatsComplete = (parsed == numElements);
    } else {
        std::uint64_t parsed = 0;
        const std::uint64_t sizeTBytes = static_cast<std::uint64_t>(info.dataSize);
        for (std::uint64_t block = 0; block < numEntityBlocks; ++block) {
            std::int32_t dimTagType[3] = {0, 0, 0};
            std::uint64_t elemsInBlock = 0;
            if (!readBinaryValue(in, dimTagType)) {
                return;
            }
            if (!in.read(reinterpret_cast<char*>(&elemsInBlock), static_cast<std::streamsize>(sizeTBytes))) {
                return;
            }
            const int elemType = dimTagType[2];
            const int nodesPerElem = GmshMeshInspector::nodesPerGmshElementType(elemType);
            if (nodesPerElem <= 0) {
                return;
            }
            addElementTypeCount(info.stats, elemType, elemsInBlock);
            skipBinaryBytes(in, elemsInBlock * (1ULL + static_cast<std::uint64_t>(nodesPerElem)) * sizeTBytes);
            parsed += elemsInBlock;
        }
        info.elementStatsComplete = (parsed == numElements);
    }
}

void skipMsh41Nodes(std::ifstream& in, GmshMeshInfo& info) {
    std::string headerLine;
    if (!readAsciiLine(in, headerLine)) {
        return;
    }
    std::istringstream hiss(headerLine);
    std::uint64_t numEntityBlocks = 0;
    std::uint64_t numNodes = 0;
    std::uint64_t minTag = 0;
    std::uint64_t maxTag = 0;
    if (!(hiss >> numEntityBlocks >> numNodes >> minTag >> maxTag)) {
        return;
    }
    info.stats.totalNodes = numNodes;

    if (info.isBinary) {
        const std::uint64_t sizeTBytes = static_cast<std::uint64_t>(info.dataSize);
        for (std::uint64_t block = 0; block < numEntityBlocks; ++block) {
            std::int32_t blockMeta[3] = {0, 0, 0}; // entityDim, entityTag, parametric
            std::uint64_t nodesInBlock = 0;
            if (!readBinaryValue(in, blockMeta)) {
                return;
            }
            if (!in.read(reinterpret_cast<char*>(&nodesInBlock), static_cast<std::streamsize>(sizeTBytes))) {
                return;
            }
            // Tags + 3 Koordinaten (ggf. zusätzlich paramDim falls parametric != 0)
            const std::uint64_t coordCount = 3ULL + (blockMeta[2] != 0 ? static_cast<std::uint64_t>(blockMeta[0]) : 0ULL);
            skipBinaryBytes(in, nodesInBlock * (sizeTBytes + coordCount * static_cast<std::uint64_t>(info.dataSize)));
        }
    }
    // Bei ASCII wird in inspectFile() direkt bis $EndNodes vorgelesen.
}

} // namespace

std::optional<PhysicalGroupInfo> GmshMeshInfo::findGroupByName(const std::string& name) const {
    for (const auto& group : physicalGroups) {
        if (group.rawName == name || group.cleanName == name) {
            return group;
        }
    }
    return std::nullopt;
}

std::vector<PhysicalGroupInfo> GmshMeshInfo::filterByKind(PhysicalGroupKind kind) const {
    std::vector<PhysicalGroupInfo> matches;
    for (const auto& group : physicalGroups) {
        if (group.kind == kind) {
            matches.push_back(group);
        }
    }
    return matches;
}

std::vector<int> GmshMeshInfo::volumeTags() const {
    std::vector<int> tags;
    for (const auto& group : physicalGroups) {
        if (group.kind == PhysicalGroupKind::Volume) {
            tags.push_back(group.tag);
        }
    }
    return tags;
}

std::string GmshMeshInfo::formatSummary() const {
    std::ostringstream oss;
    oss << "Mesh file      : " << filePath.string() << "\n"
        << "MSH format     : v" << versionString << " (" << (isBinary ? "Binary" : "ASCII")
        << ", dataSize=" << dataSize << ")"
        << (isMsh22() ? " [Palace Standard 2.2]" : " [Note: Not v2.2 - verify compatibility]") << "\n"
        << "Nodes          : " << stats.totalNodes << "\n"
        << "Total elements : " << stats.totalElements;
    if (stats.totalElements > 0) {
        oss << " (Tet=" << stats.tetrahedra
            << ", Hex=" << stats.hexahedra
            << ", Tri=" << stats.triangles
            << ", Quad=" << stats.quads
            << ", Line=" << stats.lines;
        if (stats.otherElements > 0) {
            oss << ", Other=" << stats.otherElements;
        }
        oss << ")";
    }
    oss << "\nPhysical Groups (" << physicalGroups.size() << "):\n";
    for (const auto& g : physicalGroups) {
        std::string kindLabel;
        switch (g.kind) {
            case PhysicalGroupKind::Volume:           kindLabel = "Volume"; break;
            case PhysicalGroupKind::Surface:          kindLabel = "Surface"; break;
            case PhysicalGroupKind::ExteriorBoundary: kindLabel = "ExteriorBoundary"; break;
            case PhysicalGroupKind::Annotation:       kindLabel = "Annotation"; break;
            case PhysicalGroupKind::LineOrPoint:      kindLabel = "Line/Point"; break;
        }
        oss << "  - dim=" << g.dimension << ", tag=" << g.tag
            << ", kind=" << kindLabel << ", raw=\"" << g.rawName << "\"";
        if (g.cleanName != g.rawName) {
            oss << ", clean=\"" << g.cleanName << "\"";
        }
        oss << "\n";
    }
    return oss.str();
}

PhysicalGroupKind GmshMeshInspector::classifyPhysicalGroup(
    int dimension,
    const std::string& rawName,
    std::string& outCleanName
) {
    if (rawName == "$BOUNDARY") {
        outCleanName = rawName;
        return PhysicalGroupKind::ExteriorBoundary;
    }
    if (!rawName.empty() && rawName.front() == '*') {
        outCleanName = rawName.substr(1);
        return PhysicalGroupKind::Volume;
    }
    if (!rawName.empty() && rawName.front() == '#') {
        outCleanName = rawName.substr(1);
        return PhysicalGroupKind::Surface;
    }
    if (!rawName.empty() && rawName.front() == '%') {
        outCleanName = rawName.substr(1);
        return PhysicalGroupKind::Annotation;
    }

    outCleanName = rawName;
    if (dimension >= 3) {
        return PhysicalGroupKind::Volume;
    }
    if (dimension == 2) {
        return PhysicalGroupKind::Surface;
    }
    return PhysicalGroupKind::LineOrPoint;
}

int GmshMeshInspector::nodesPerGmshElementType(int gmshElementType) noexcept {
    switch (gmshElementType) {
        case 1:  return 2;   // 2-node line
        case 2:  return 3;   // 3-node triangle
        case 3:  return 4;   // 4-node quadrangle
        case 4:  return 4;   // 4-node tetrahedron
        case 5:  return 8;   // 8-node hexahedron
        case 6:  return 6;   // 6-node prism
        case 7:  return 5;   // 5-node pyramid
        case 8:  return 3;   // 3-node 2nd-order line
        case 9:  return 6;   // 6-node 2nd-order triangle
        case 10: return 9;   // 9-node 2nd-order quadrangle
        case 11: return 10;  // 10-node 2nd-order tetrahedron
        case 12: return 27;  // 27-node 2nd-order hexahedron
        case 13: return 18;  // 18-node 2nd-order prism
        case 14: return 14;  // 14-node 2nd-order pyramid
        case 15: return 1;   // 1-node point
        case 16: return 8;   // 8-node serendipity quad
        case 17: return 20;  // 20-node serendipity hex
        case 18: return 15;  // 15-node serendipity prism
        case 19: return 13;  // 13-node serendipity pyramid
        case 20: return 9;   // 9-node cubic incomplete triangle
        case 21: return 10;  // 10-node cubic triangle
        case 26: return 4;   // 4-node cubic line
        case 27: return 5;   // 5-node 4th-order line
        case 29: return 20;  // 20-node cubic tetrahedron
        default: return 0;
    }
}

GmshMeshInfo GmshMeshInspector::inspectFile(const fs::path& meshFile) {
    if (!fs::exists(meshFile) || !fs::is_regular_file(meshFile)) {
        throw std::runtime_error("GmshMeshInspector: Mesh file not found: " + meshFile.string());
    }

    std::ifstream in(meshFile, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error("GmshMeshInspector: Failed to open mesh file: " + meshFile.string());
    }

    GmshMeshInfo info;
    info.filePath = meshFile;
    bool foundMeshFormat = false;

    std::string line;
    while (readAsciiLine(in, line)) {
        const std::string token = trimLine(line);
        if (token.empty()) {
            continue;
        }

        if (token == "$MeshFormat") {
            std::string fmtLine;
            if (!readAsciiLine(in, fmtLine)) {
                throw std::runtime_error("GmshMeshInspector: Incomplete $MeshFormat block.");
            }
            std::istringstream iss(fmtLine);
            int fileType = 0;
            if (!(iss >> info.versionString >> fileType >> info.dataSize)) {
                throw std::runtime_error("GmshMeshInspector: Invalid $MeshFormat header line: " + fmtLine);
            }
            info.isBinary = (fileType == 1);
            parseVersionComponents(info.versionString, info.majorVersion, info.minorVersion);

            if (info.isBinary) {
                std::int32_t one = 0;
                if (!readBinaryValue(in, one) || one != 1) {
                    throw std::runtime_error("GmshMeshInspector: Invalid endianness marker in binary MSH file.");
                }
            }
            foundMeshFormat = true;
            while (readAsciiLine(in, line)) {
                if (trimLine(line) == "$EndMeshFormat") {
                    break;
                }
            }
        } else if (token == "$PhysicalNames") {
            std::string countLine;
            if (!readAsciiLine(in, countLine)) {
                continue;
            }
            const int count = std::stoi(trimLine(countLine));
            for (int i = 0; i < count; ++i) {
                std::string groupLine;
                if (!readAsciiLine(in, groupLine)) {
                    break;
                }
                PhysicalGroupInfo group;
                if (parsePhysicalNameLine(groupLine, group)) {
                    info.physicalGroups.push_back(std::move(group));
                }
            }
            while (readAsciiLine(in, line)) {
                if (trimLine(line) == "$EndPhysicalNames") {
                    break;
                }
            }
        } else if (token == "$Nodes") {
            if (info.majorVersion <= 2) {
                std::string countLine;
                if (readAsciiLine(in, countLine)) {
                    info.stats.totalNodes = std::stoull(trimLine(countLine));
                    if (info.isBinary) {
                        const std::uint64_t bytesPerNode = 4ULL + 3ULL * static_cast<std::uint64_t>(info.dataSize);
                        skipBinaryBytes(in, info.stats.totalNodes * bytesPerNode);
                    }
                }
            } else {
                skipMsh41Nodes(in, info);
            }
            while (readAsciiLine(in, line)) {
                if (trimLine(line) == "$EndNodes") {
                    break;
                }
            }
        } else if (token == "$Elements") {
            if (info.majorVersion <= 2) {
                parseMsh22Elements(in, info);
            } else {
                parseMsh41Elements(in, info);
            }
            while (readAsciiLine(in, line)) {
                if (trimLine(line) == "$EndElements") {
                    break;
                }
            }
        }
    }

    if (!foundMeshFormat) {
        throw std::runtime_error("GmshMeshInspector: Missing $MeshFormat block in " + meshFile.string());
    }

    return info;
}

bool GmshMeshInspector::normalizeMsh42To41(const fs::path& meshFile) {
    if (!fs::exists(meshFile) || !fs::is_regular_file(meshFile)) {
        return false;
    }

    std::ifstream in(meshFile, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    std::vector<std::string> lines;
    std::string line;
    bool isAsciiMsh42 = false;
    bool foundMeshFormat = false;

    while (readAsciiLine(in, line)) {
        if (!foundMeshFormat && trimLine(line) == "$MeshFormat") {
            lines.push_back(line);
            foundMeshFormat = true;
            std::string fmtLine;
            if (!readAsciiLine(in, fmtLine)) {
                return false;
            }
            std::istringstream iss(fmtLine);
            std::string versionStr;
            int fileType = 0;
            int dataSize = 8;
            if (!(iss >> versionStr >> fileType >> dataSize)) {
                return false;
            }
            if (versionStr != "4.2" || fileType != 0) {
                return false;
            }
            isAsciiMsh42 = true;
            lines.push_back("4.1 " + std::to_string(fileType) + " " + std::to_string(dataSize));
            continue;
        }
        lines.push_back(std::move(line));
    }
    in.close();

    if (!isAsciiMsh42) {
        return false;
    }

    auto stripMsh42EmbeddedSuffix = [](const std::string& rawLine) -> std::string {
        std::istringstream iss(rawLine);
        std::vector<std::string> tokens;
        std::string tok;
        while (iss >> tok) {
            tokens.push_back(std::move(tok));
        }
        if (tokens.size() < 9) {
            return rawLine;
        }

        std::size_t numPhysicalTags = 0;
        {
            std::istringstream tss(tokens[7]);
            if (!(tss >> numPhysicalTags) || !tss.eof()) {
                return rawLine;
            }
        }
        const std::size_t numBoundIdx = 8 + numPhysicalTags;
        if (numBoundIdx >= tokens.size()) {
            return rawLine;
        }

        std::size_t numBoundingEntities = 0;
        {
            std::istringstream tss(tokens[numBoundIdx]);
            if (!(tss >> numBoundingEntities) || !tss.eof()) {
                return rawLine;
            }
        }
        const std::size_t keepCount = numBoundIdx + 1 + numBoundingEntities;
        if (tokens.size() <= keepCount) {
            return rawLine;
        }

        std::ostringstream oss;
        for (std::size_t i = 0; i < keepCount; ++i) {
            if (i > 0) {
                oss << ' ';
            }
            oss << tokens[i];
        }
        return oss.str();
    };

    bool inEntities = false;
    bool entitiesHeaderParsed = false;
    std::uint64_t remainingPoints = 0;
    std::uint64_t remainingHigherDim = 0;

    for (std::string& curLine : lines) {
        const std::string trimmed = trimLine(curLine);
        if (trimmed == "$Entities") {
            inEntities = true;
            entitiesHeaderParsed = false;
            remainingPoints = 0;
            remainingHigherDim = 0;
            continue;
        }
        if (trimmed == "$EndEntities") {
            inEntities = false;
            continue;
        }
        if (!inEntities) {
            continue;
        }
        if (!entitiesHeaderParsed) {
            std::istringstream hiss(trimmed);
            std::uint64_t numPoints = 0;
            std::uint64_t numCurves = 0;
            std::uint64_t numSurfaces = 0;
            std::uint64_t numVolumes = 0;
            if (hiss >> numPoints >> numCurves >> numSurfaces >> numVolumes) {
                remainingPoints = numPoints;
                remainingHigherDim = numCurves + numSurfaces + numVolumes;
                entitiesHeaderParsed = true;
            }
            continue;
        }
        if (trimmed.empty()) {
            continue;
        }
        if (remainingPoints > 0) {
            --remainingPoints;
            continue;
        }
        if (remainingHigherDim > 0) {
            curLine = stripMsh42EmbeddedSuffix(curLine);
            --remainingHigherDim;
        }
    }

    std::ofstream out(meshFile, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("GmshMeshInspector: Failed to write normalized MSH 4.1 file: " + meshFile.string());
    }
    for (const std::string& outLine : lines) {
        out << outLine << '\n';
    }
    out.close();

    return true;
}
