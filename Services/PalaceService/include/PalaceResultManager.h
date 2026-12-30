// @otlicense
// File: PalaceResultManager.h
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

#include "PalaceLauncher.h"
#include "PalaceResultParser.h"

// C++ headers
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

class Application;
class EntityFileCSV;

/**
 * @brief Normalized tabular result dataset ready for OpenTwin EntityFileCSV (IVisualisationTable) persistence.
 */
struct PalaceTabularDataset {
	std::string relativeResultPath;        ///< Relative path below Solvers/Palace<N>/ (e.g. "Results/Eigenmodes")
	std::string fileName;                  ///< Logical CSV filename (e.g. "eig.csv")
	std::vector<std::string> headers;      ///< Column header labels
	std::vector<std::vector<double>> rows; ///< Numeric row values
	std::string normalizedCsvText;         ///< Clean UTF-8, comma-separated, C-locale ('.') CSV payload
};

/**
 * @brief Summary of all OpenTwin model entities created during post-processing of a Palace run.
 */
struct PalaceStoredResultsSummary {
	std::size_t tablesStored = 0;
	std::size_t curvesStored = 0;
	std::size_t meshesStored = 0;
	bool outputLogStored = false;
	std::vector<std::string> createdEntityNames;
	std::vector<std::string> warnings;
};

/**
 * @brief Post-processes AWS Palace outputs (CSV tables, 1D curves, 3D VTU fields, and console logs)
 *        and persists them as native OpenTwin model entities in MongoDB.
 */
class PalaceResultManager {
public:
	explicit PalaceResultManager(Application* _application = nullptr);
	~PalaceResultManager() = default;

	/**
	 * @brief Converts parsed AWS Palace eigenmodes (eig.csv) into a normalized tabular dataset.
	 */
	static PalaceTabularDataset buildEigenmodesTable(const std::vector<EigenmodeEntry>& _modes);

	/**
	 * @brief Converts a parsed AWS Palace capacitance matrix (terminal-C.csv) into a normalized tabular dataset.
	 */
	static PalaceTabularDataset buildCapacitanceTable(const CapacitanceMatrixResult& _cap);

	/**
	 * @brief Converts parsed AWS Palace S-parameters (port-S.csv) into a normalized tabular dataset.
	 */
	static PalaceTabularDataset buildSParametersTable(const SParameterTable& _sparam);

	/**
	 * @brief Discovers and parses eig.csv, terminal-C.csv, and port-S.csv below _postproDir
	 *        into normalized tabular datasets.
	 */
	static std::vector<PalaceTabularDataset> collectTabularResultsFromPostpro(const std::filesystem::path& _postproDir);

	/**
	 * @brief Configures an EntityFileCSV instance with explicit UTF-8, LF row delimiter,
	 *        comma column delimiter, and C-locale decimal point '.' regardless of host OS locale.
	 */
	static void configureCsvEntity(
		EntityFileCSV& _csvEntity,
		const std::string& _fullEntityName,
		const PalaceTabularDataset& _dataset
	);

	/**
	 * @brief Formats the complete solver output log including status, telemetry, created entities, and warnings.
	 */
	static std::string buildSolverOutputLogDocument(
		const PalaceExecutionResult& _runResult,
		const PalaceStoredResultsSummary& _storedSummary
	);

	/**
	 * @brief Persists all discovered CSV result tables under <solverEntityName>/Results/...
	 *        as EntityFileCSV entities (supporting OpenTwin's interactive Table Viewer and Text Viewer).
	 */
	void storeTabularResults(
		const std::string& _solverEntityName,
		const std::filesystem::path& _postproDir,
		PalaceStoredResultsSummary& _summary
	);

	/**
	 * @brief Persists the complete unfiltered solver log as EntityResultText under <solverEntityName>/Output.
	 */
	void storeSolverOutputLog(
		const std::string& _solverEntityName,
		const PalaceExecutionResult& _runResult,
		PalaceStoredResultsSummary& _summary
	);

	/**
	 * @brief Commits all newly staged topology and data entities to OpenTwin's model service.
	 */
	void finalizeStoredEntities(const std::string& _changeComment);

private:
	void storeSingleCsvTableEntity(
		const std::string& _fullEntityName,
		const PalaceTabularDataset& _dataset,
		PalaceStoredResultsSummary& _summary
	);

	Application* m_application = nullptr;
};
