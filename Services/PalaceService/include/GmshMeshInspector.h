// @otlicense
// File: GmshMeshInspector.h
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

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Klassifizierung eines Gmsh Physical-Group-Namens nach OpenTwin-Konvention.
 *
 * OpenTwin (`TetMeshService/src/PhysicalGroupsManager.cpp`) kodiert die semantische Rolle
 * direkt über das erste Zeichen des Physical-Group-Namens:
 * - `*Name`     : 3D-Volumengebiet (Material / Domain)
 * - `#Name`     : 2D-Objektoberfläche (Randbedingung / PEC)
 * - `$BOUNDARY` : Äußerer Rechenraumrand (Domain-Hülle)
 * - `%Name`     : 2D-Annotation / Port / Terminal
 */
enum class PhysicalGroupKind {
    Volume,           ///< Präfix `*` (oder reine 3D-Gruppe ohne Präfix)
    Surface,          ///< Präfix `#` (oder 2D-Gruppe ohne Präfix)
    ExteriorBoundary, ///< Exakt `$BOUNDARY`
    Annotation,       ///< Präfix `%`
    LineOrPoint       ///< 1D/0D Physical Group
};

/**
 * @brief Repräsentiert einen Eintrag aus dem `$PhysicalNames`-Block einer `.msh`-Datei.
 */
struct PhysicalGroupInfo {
    int dimension = 0;       ///< 0=Point, 1=Curve, 2=Surface, 3=Volume
    int tag = 0;             ///< Numerische Gmsh Physical-Tag-ID (für Palace "Attributes": [...])
    std::string rawName;     ///< Unveränderter Name aus der `.msh`-Datei (ohne Anführungszeichen)
    std::string cleanName;   ///< Bereinigter Name ohne OpenTwin-Präfix (`*`, `#`, `%`)
    PhysicalGroupKind kind = PhysicalGroupKind::Surface;
};

/**
 * @brief Element-Statistik nach Gmsh-Elementtyp (1=Line, 2=Tri3, 3=Quad4, 4=Tet4, 5=Hex8, ...).
 */
struct MeshElementStats {
    std::uint64_t totalNodes = 0;
    std::uint64_t totalElements = 0;
    std::uint64_t points = 0;
    std::uint64_t lines = 0;
    std::uint64_t triangles = 0;
    std::uint64_t quads = 0;
    std::uint64_t tetrahedra = 0;
    std::uint64_t hexahedra = 0;
    std::uint64_t prisms = 0;
    std::uint64_t pyramids = 0;
    std::uint64_t otherElements = 0;
    std::map<int, std::uint64_t> countsByGmshType;
};

/**
 * @brief Vollständiges Analyse-Ergebnis einer eingelesenen Gmsh-`.msh`-Datei.
 */
struct GmshMeshInfo {
    std::filesystem::path filePath;
    std::string versionString; ///< z. B. "2.2" oder "4.1"
    int majorVersion = 0;
    int minorVersion = 0;
    bool isBinary = false;
    int dataSize = 8;

    std::vector<PhysicalGroupInfo> physicalGroups;
    MeshElementStats stats;
    bool elementStatsComplete = false;

    /**
     * @brief Prüft, ob das Mesh im älteren MSH-v2.2-Format vorliegt (wie von `TetMeshService/MeshExport.cpp` genutzt).
     */
    bool isMsh22() const noexcept { return majorVersion == 2 && minorVersion == 2; }

    /**
     * @brief Sucht eine Physical Group anhand des exakten Namens oder bereinigten Namens.
     */
    std::optional<PhysicalGroupInfo> findGroupByName(const std::string& name) const;

    /**
     * @brief Gibt alle Gruppen einer bestimmten Klassifizierung zurück.
     */
    std::vector<PhysicalGroupInfo> filterByKind(PhysicalGroupKind kind) const;

    /**
     * @brief Gibt alle Tag-IDs von 3D-Volumengruppen zurück.
     */
    std::vector<int> volumeTags() const;

    /**
     * @brief Formatiert einen kompakten, menschenlesbaren Bericht für CLI-Ausgabe oder Logging.
     */
    std::string formatSummary() const;
};

/**
 * @brief Liest und analysiert Gmsh-`.msh`-Dateien (MSH 2.2 und 4.x, ASCII & Binary)
 *        ohne Abhängigkeit von der Gmsh-SDK oder OpenTwin.
 */
class GmshMeshInspector {
public:
    /**
     * @brief Inspiziert eine `.msh`-Datei auf der Festplatte.
     *
     * @param meshFile Pfad zur `.msh`-Datei.
     * @throws std::runtime_error wenn die Datei nicht geöffnet werden kann oder kein gültiges `$MeshFormat` enthält.
     */
    static GmshMeshInfo inspectFile(const std::filesystem::path& meshFile);

    /**
     * @brief Normalizes an ASCII Gmsh MSH 4.2 file in-place to MSH 4.1 for AWS Palace (MFEM) compatibility.
     *
     * Gmsh 5.0 defaults to MSH 4.2, which appends embedded-entity counts to curve/surface/volume lines
     * in `$Entities`, whereas AWS Palace (MFEM) strictly accepts MSH 2.2 or 4.1.
     *
     * @return true if the file was ASCII MSH 4.2 and was normalized to 4.1; false otherwise (file untouched).
     */
    static bool normalizeMsh42To41(const std::filesystem::path& meshFile);

    /**
     * @brief Klassifiziert einen Physical-Group-Namen anhand von Dimension und OpenTwin-Präfix.
     */
    static PhysicalGroupKind classifyPhysicalGroup(int dimension, const std::string& rawName, std::string& outCleanName);

    /**
     * @brief Liefert die Knotenanzahl zu einem Standard-Gmsh-Elementtyp (oder 0 falls unbekannt).
     */
    static int nodesPerGmshElementType(int gmshElementType) noexcept;
};
