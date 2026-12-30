// @otlicense
// File: test_PalaceResultManager.cpp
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

#include "PalaceResultManager.h"

#include "OTCore/TextEncoding.h"
#include "OTGui/Widgets/TableCfg.h"
#include "OTModelEntities/EntityFileCSV.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

TEST(PalaceResultManagerTest, BuildsNormalizedEigenmodesCapacitanceAndSParamTables) {
	// Eigenmodes
	const std::vector<EigenmodeEntry> modes = {
		{ 1, 2.456789, 1.23e-4, 1500.5, 1.0e-10, 2.0e-11 },
		{ 2, 4.912345, 0.0, 0.0, 3.0e-10, 4.0e-11 }
	};
	const PalaceTabularDataset eigDs = PalaceResultManager::buildEigenmodesTable(modes);
	EXPECT_EQ(eigDs.relativeResultPath, "Results/Eigenmodes");
	EXPECT_EQ(eigDs.fileName, "eig.csv");
	ASSERT_EQ(eigDs.headers.size(), 6u);
	ASSERT_EQ(eigDs.rows.size(), 2u);
	EXPECT_NE(eigDs.normalizedCsvText.find("Mode,Re{f} (GHz),Im{f} (GHz),Q,Error (Bkwd.),Error (Abs.)\n"), std::string::npos);
	EXPECT_NE(eigDs.normalizedCsvText.find("2.456789"), std::string::npos);

	// Capacitance matrix (including comma inside header to verify sanitization)
	CapacitanceMatrixResult cap;
	cap.terminalIndices = { 1, 2 };
	cap.columnHeaders = { "C[1,1] (F)", "C[1][2] (F)" };
	cap.matrixFarad = {
		{ 1.24e-12, -0.51e-12 },
		{ -0.51e-12, 1.24e-12 }
	};
	const PalaceTabularDataset capDs = PalaceResultManager::buildCapacitanceTable(cap);
	EXPECT_EQ(capDs.relativeResultPath, "Results/Capacitance Matrix");
	EXPECT_EQ(capDs.fileName, "terminal-C.csv");
	ASSERT_EQ(capDs.headers.size(), 3u);
	ASSERT_EQ(capDs.rows.size(), 2u);
	EXPECT_EQ(capDs.rows[0].size(), 3u);
	EXPECT_DOUBLE_EQ(capDs.rows[0][0], 1.0);
	EXPECT_DOUBLE_EQ(capDs.rows[1][1], -0.51e-12);
	EXPECT_NE(capDs.normalizedCsvText.find("Terminal,C[1 1] (F),C[1][2] (F)\n"), std::string::npos);

	// S-Parameters table
	SParameterTable sparam;
	sparam.frequenciesGHz = { 1.0, 2.0 };
	sparam.series = {
		{ "|S[1][1]| (dB)", { -20.5, -18.25 } },
		{ "|S[2][1]| (dB)", { -0.1, -0.2 } }
	};
	const PalaceTabularDataset sDs = PalaceResultManager::buildSParametersTable(sparam);
	EXPECT_EQ(sDs.relativeResultPath, "Results/S-Parameters (Table)");
	EXPECT_EQ(sDs.fileName, "port-S.csv");
	ASSERT_EQ(sDs.headers.size(), 3u);
	ASSERT_EQ(sDs.rows.size(), 2u);
	EXPECT_DOUBLE_EQ(sDs.rows[1][0], 2.0);
	EXPECT_DOUBLE_EQ(sDs.rows[1][2], -0.2);
	EXPECT_NE(sDs.normalizedCsvText.find("f (GHz),|S[1][1]| (dB),|S[2][1]| (dB)\n"), std::string::npos);
}

TEST(PalaceResultManagerTest, CollectsAllCsvTablesFromPostproDirectory) {
	namespace fs = std::filesystem;
	const fs::path tempDir = fs::temp_directory_path() / ("ot_palace_postpro_test_" + WslPathMapper::makeUniqueRunId());
	fs::create_directories(tempDir / "sub1");
	fs::create_directories(tempDir / "sub2");

	struct CleanupGuard {
		fs::path dir;
		~CleanupGuard() { WslPathMapper::removeStagingDir(dir); }
	} guard{ tempDir };

	{
		std::ofstream out(tempDir / "sub1" / "eig.csv");
		out << "m, Re{f} (GHz), Im{f} (GHz), Q, Error (Bkwd.), Error (Abs.)\n"
		    << "1, 3.14159, 0.0, 1000.0, 1e-9, 1e-10\n";
	}
	{
		std::ofstream out(tempDir / "sub1" / "terminal-C.csv");
		out << "i, C[i][1] (F), C[i][2] (F)\n"
		    << "1, 2.0e-12, -1.0e-12\n"
		    << "2, -1.0e-12, 2.0e-12\n";
	}
	{
		std::ofstream out(tempDir / "sub2" / "port-S.csv");
		out << "f (GHz), |S[1][1]| (dB), |S[2][1]| (dB)\n"
		    << "1.0, -25.0, -0.05\n"
		    << "2.0, -22.0, -0.08\n";
	}

	const auto datasets = PalaceResultManager::collectTabularResultsFromPostpro(tempDir);
	ASSERT_EQ(datasets.size(), 3u);
	EXPECT_EQ(datasets[0].relativeResultPath, "Results/Eigenmodes");
	EXPECT_EQ(datasets[1].relativeResultPath, "Results/Capacitance Matrix");
	EXPECT_EQ(datasets[2].relativeResultPath, "Results/S-Parameters (Table)");
	EXPECT_DOUBLE_EQ(datasets[0].rows[0][1], 3.14159);
	EXPECT_DOUBLE_EQ(datasets[1].rows[0][1], 2.0e-12);
	EXPECT_DOUBLE_EQ(datasets[2].rows[1][1], -22.0);
}

TEST(PalaceResultManagerTest, ConfiguresEntityFileCsvForGermanAndEnglishLocales) {
	const PalaceTabularDataset eigDs = PalaceResultManager::buildEigenmodesTable({
		{ 1, 2.5, 0.0, 500.0, 1e-10, 1e-11 }
	});

	EntityFileCSV csvEntity(42, nullptr, nullptr, nullptr);
	PalaceResultManager::configureCsvEntity(csvEntity, "Solvers/Palace1/Results/Eigenmodes", eigDs);

	EXPECT_EQ(csvEntity.getName(), "Solvers/Palace1/Results/Eigenmodes");
	EXPECT_EQ(csvEntity.getColumnDelimiter(), ",");
	EXPECT_EQ(csvEntity.getRowDelimiter(), "\\n");
	EXPECT_EQ(csvEntity.getDecimalDelimiter(), '.');
	EXPECT_EQ(csvEntity.getHeaderMode(), ot::TableCfg::TableHeaderMode::Horizontal);
	EXPECT_EQ(csvEntity.getTextEncoding(), ot::TextEncoding::EncodingStandard::UTF8);
	EXPECT_TRUE(csvEntity.visualiseTable());
	EXPECT_TRUE(csvEntity.visualiseText());
}

TEST(PalaceResultManagerTest, BuildsOutputLogDocumentWithPersistedEntitiesAndWarnings) {
	PalaceExecutionResult runOk;
	runOk.success = true;
	runOk.rawConsoleLog = "Palace finished.\n";

	PalaceStoredResultsSummary summary;
	summary.tablesStored = 2;
	summary.createdEntityNames = {
		"Solvers/Palace1/Results/Eigenmodes",
		"Solvers/Palace1/Results/Capacitance Matrix"
	};
	summary.warnings = { "Sample post-processing warning." };

	const std::string docOk = PalaceResultManager::buildSolverOutputLogDocument(runOk, summary);
	EXPECT_NE(docOk.find("Palace finished."), std::string::npos);
	EXPECT_NE(docOk.find("AWS Palace solver completed successfully."), std::string::npos);
	EXPECT_NE(docOk.find("Persisted OpenTwin result entities (2):"), std::string::npos);
	EXPECT_NE(docOk.find("Solvers/Palace1/Results/Eigenmodes"), std::string::npos);
	EXPECT_NE(docOk.find("WARNING: Sample post-processing warning."), std::string::npos);

	PalaceExecutionResult runFail;
	runFail.success = false;
	runFail.errorMessage = "Exit code 1";
	const std::string docFail = PalaceResultManager::buildSolverOutputLogDocument(runFail, {});
	EXPECT_NE(docFail.find("ERROR: AWS Palace solver failed (Exit code 1)"), std::string::npos);
}
