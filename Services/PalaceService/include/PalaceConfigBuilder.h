// @otlicense
// File: PalaceConfigBuilder.h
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
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Unterstützte Simulationsarten von AWS Palace (`config["Problem"]["Type"]`).
 */
enum class PalaceProblemType {
    Eigenmode,
    Driven,
    Electrostatic
};

/**
 * @brief Materialdefinition für eine oder mehrere Volumen-Gruppen (`Domains.Materials`).
 */
struct PalaceMaterialSpec {
    std::vector<int> attributes;
    double permittivity = 1.0;
    double permeability = 1.0;
    std::optional<double> lossTan;
    std::optional<double> conductivity;
};

/**
 * @brief Definition eines Lumped-Port-Elements (`Boundaries.LumpedPort[].Elements[]`).
 */
struct PalacePortElementSpec {
    std::vector<int> attributes;
    std::string direction = "+X"; ///< z. B. "+X", "-X", "+Y", "-Y", "+Z", "-Z"
};

/**
 * @brief Lumped-Port-Definition für Driven-/Eigenmode-Analysen (`Boundaries.LumpedPort`).
 */
struct PalaceLumpedPortSpec {
    int index = 1;
    double resistanceOhm = 50.0;
    bool excitation = false;
    std::vector<PalacePortElementSpec> elements;
};

/**
 * @brief Elektroden-Definition für Elektrostatik (`Boundaries.Terminal`).
 */
struct PalaceTerminalSpec {
    int index = 1;
    std::vector<int> attributes;
};

/**
 * @brief Energiesammlung für Domain-Postprocessing (`Domains.Postprocessing.Energy`).
 */
struct PalaceEnergyPostSpec {
    int index = 1;
    std::vector<int> attributes;
};

/**
 * @brief Parameter für `Solver.Eigenmode`.
 */
struct PalaceEigenmodeSolverSpec {
    int numModes = 5;
    double tol = 1.0e-9;
    double targetFreqGHz = 0.1;
    int saveModes = 5;
};

/**
 * @brief Parameter für `Solver.Driven`.
 */
struct PalaceDrivenSolverSpec {
    double minFreqGHz = 0.1;
    double maxFreqGHz = 1.0;
    double freqStepGHz = 0.1;
    int saveStep = 0;
};

/**
 * @brief Parameter für `Solver.Electrostatic`.
 */
struct PalaceElectrostaticSolverSpec {
    int saveFields = 1;
};

/**
 * @brief Parameter für den linearen Gleichungslöser (`Solver.Linear`).
 */
struct PalaceLinearSolverSpec {
    std::string type = "Default";    ///< "Default", "BoomerAMG", "SuperLU", "MUMPS", ...
    std::string kspType = "GMRES";   ///< "GMRES", "CG", "FGMRES", ...
    double tol = 1.0e-9;
    int maxIts = 200;
};

/**
 * @brief Vollständiges Datenmodell einer AWS-Palace-Konfiguration (Schema v2.2.0).
 */
struct PalaceConfig {
    // Problem
    PalaceProblemType problemType = PalaceProblemType::Eigenmode;
    int verbose = 2;
    std::string outputDir = "postpro";
    bool enableParaview = true;
    bool enableGridFunction = false;

    // Model
    std::string meshFile = "model.msh";
    double l0Meters = 1.0e-3; ///< Skalierungsfaktor der Mesh-Koordinaten auf Meter (z. B. 1e-3 = mm)

    // Domains
    std::vector<PalaceMaterialSpec> materials;
    std::vector<PalaceEnergyPostSpec> energyPost;

    // Boundaries
    std::vector<int> pecAttributes;
    std::vector<int> groundAttributes;
    std::vector<int> absorbingAttributes;
    int absorbingOrder = 1;
    std::vector<PalaceLumpedPortSpec> lumpedPorts;
    std::vector<PalaceTerminalSpec> terminals;

    // Solver
    int order = 2;
    std::string device = "CPU"; ///< "CPU" oder "GPU"
    PalaceEigenmodeSolverSpec eigenmode;
    PalaceDrivenSolverSpec driven;
    PalaceElectrostaticSolverSpec electrostatic;
    PalaceLinearSolverSpec linear;
};

/**
 * @brief Optionale Überschreibungen beim Laden und Patchen einer externen `config.json`.
 */
struct PalaceConfigPatchOptions {
    std::optional<std::string> meshPath;
    std::optional<std::string> outputDir;
    std::optional<std::string> device;
    std::optional<int> order;
    std::optional<bool> enableParaview;
};

/**
 * @brief Generiert gültige AWS-Palace-Konfigurationen im JSON-Format und patcht bestehende JSON/JSON5-Configs.
 *
 * Arbeitet komplett ohne externe JSON-Bibliothek und unterstützt beim Lesen auch Palace-typische
 * Kommentare (`//`, `/* ... * /`) sowie trailing commas in Beispiel-Konfigurationen.
 */
class PalaceConfigBuilder {
public:
    static std::string problemTypeToString(PalaceProblemType type);
    static PalaceProblemType problemTypeFromString(const std::string& text);

    /**
     * @brief Validiert eine `PalaceConfig` auf minimale Pflichtangaben (Mesh, Material, Solver-Grenzen).
     * @throws std::invalid_argument bei ungültiger Konfiguration.
     */
    static void validate(const PalaceConfig& config);

    /**
     * @brief Serialisiert eine `PalaceConfig` als formatierten, RFC-8259-konformen JSON-String.
     */
    static std::string buildJson(const PalaceConfig& config);

    /**
     * @brief Schreibt eine `PalaceConfig` als Datei auf die Festplatte.
     */
    static void writeConfigFile(const PalaceConfig& config, const std::filesystem::path& outputPath);

    /**
     * @brief Liest eine bestehende Palace-Konfiguration (inkl. optionaler Kommentare/Trailing Commas),
     *        aktualisiert gezielte Felder (`Model.Mesh`, `Problem.Output`, ...) und gibt sauberes JSON zurück.
     */
    static std::string patchJsonString(const std::string& rawJsonText, const PalaceConfigPatchOptions& patch);

    /**
     * @brief Lädt eine Konfigurationsdatei, patcht sie und speichert das Ergebnis in `destinationPath`.
     */
    static void patchConfigFile(
        const std::filesystem::path& sourcePath,
        const std::filesystem::path& destinationPath,
        const PalaceConfigPatchOptions& patch
    );
};
