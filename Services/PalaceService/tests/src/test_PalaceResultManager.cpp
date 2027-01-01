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
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"

#include <cmath>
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

TEST(PalaceResultManagerTest, BuildsComplexSParameterCurvesFromPairedDbAndDegColumns) {
	SParameterTable sparam;
	sparam.frequenciesGHz = { 1.0, 2.0 };
	sparam.series = {
		{ "|S[1][1]| (dB)", { -20.0, 0.0 } },
		{ "arg(S[1][1]) (deg.)", { 0.0, 90.0 } },
		{ "|S[2][1]| (dB)", { -6.020599913279624, -20.0 } },
		{ "arg(S[2][1]) (deg.)", { 180.0, -90.0 } }
	};

	const auto curves = PalaceResultManager::buildSParameterCurves(sparam);
	ASSERT_EQ(curves.size(), 2u);

	EXPECT_EQ(curves[0].curveLabel, "S1,1");
	EXPECT_EQ(curves[0].plotCategory, "S-Parameter");
	EXPECT_TRUE(curves[0].isComplex);
	EXPECT_EQ(curves[0].unit, "");
	ASSERT_EQ(curves[0].values.size(), 2u);
	EXPECT_NEAR(curves[0].values[0].real(), 0.1, 1e-9);
	EXPECT_NEAR(curves[0].values[0].imag(), 0.0, 1e-9);
	EXPECT_NEAR(curves[0].values[1].real(), 0.0, 1e-9);
	EXPECT_NEAR(curves[0].values[1].imag(), 1.0, 1e-9);

	EXPECT_EQ(curves[1].curveLabel, "S2,1");
	EXPECT_EQ(curves[1].plotCategory, "S-Parameter");
	EXPECT_TRUE(curves[1].isComplex);
	EXPECT_EQ(curves[1].unit, "");
	ASSERT_EQ(curves[1].values.size(), 2u);
	EXPECT_NEAR(curves[1].values[0].real(), -0.5, 1e-9);
	EXPECT_NEAR(curves[1].values[0].imag(), 0.0, 1e-9);
	EXPECT_NEAR(curves[1].values[1].real(), 0.0, 1e-9);
	EXPECT_NEAR(curves[1].values[1].imag(), -0.1, 1e-9);
}

TEST(PalaceResultManagerTest, FallsBackToScalarCurveForUnpairedSParameterColumn) {
	SParameterTable sparam;
	sparam.frequenciesGHz = { 1.0, 2.0, 3.0 };
	sparam.series = {
		{ "|S[1][1]| (dB)", { -15.0, -25.0, -18.0 } }
	};

	const auto curves = PalaceResultManager::buildSParameterCurves(sparam);
	ASSERT_EQ(curves.size(), 1u);
	EXPECT_FALSE(curves[0].isComplex);
	EXPECT_EQ(curves[0].unit, "dB");
	EXPECT_EQ(curves[0].plotCategory, "S-Parameter");
	ASSERT_EQ(curves[0].values.size(), 3u);
	EXPECT_DOUBLE_EQ(curves[0].values[0].real(), -15.0);
	EXPECT_DOUBLE_EQ(curves[0].values[1].real(), -25.0);
	EXPECT_DOUBLE_EQ(curves[0].values[2].real(), -18.0);
}

TEST(PalaceResultManagerTest, BuildsOTResultDataAccessDatasetDescriptionsForCurves) {
	PalaceSParameterCurve complexCurve;
	complexCurve.curveLabel = "S1,1";
	complexCurve.plotCategory = "S-Parameter";
	complexCurve.isComplex = true;
	complexCurve.frequenciesGHz = { 1.0, 2.0 };
	complexCurve.values = { { 0.1, 0.0 }, { 0.0, 1.0 } };

	PalaceSParameterCurve scalarCurve;
	scalarCurve.curveLabel = "|S[2][1]| (dB)";
	scalarCurve.plotCategory = "S-Parameter";
	scalarCurve.unit = "dB";
	scalarCurve.isComplex = false;
	scalarCurve.frequenciesGHz = { 1.0, 2.0 };
	scalarCurve.values = { { -0.5, 0.0 }, { -0.8, 0.0 } };

	const std::map<std::string, double> sweepParams = { { "Length", 12.5 } };
	auto descriptions = PalaceResultManager::buildDatasetDescriptionsForCurves({ complexCurve, scalarCurve }, sweepParams);
	ASSERT_EQ(descriptions.size(), 2u);

	auto it = descriptions.begin();
	{
		QuantityDescription* q = it->getQuantityDescription();
		ASSERT_NE(q, nullptr);
		EXPECT_EQ(q->getName(), "S-Parameter/S1,1");
		auto* qCurve = dynamic_cast<QuantityDescriptionCurve*>(q);
		ASSERT_NE(qCurve, nullptr);
		EXPECT_EQ(qCurve->getDataPoints().size(), 2u);

		const auto& params = it->getParameters();
		ASSERT_EQ(params.size(), 2u);
		auto pIt = params.begin();
		EXPECT_EQ((*pIt)->getMetadataParameter().parameterName, "Frequency");
		EXPECT_EQ((*pIt)->getMetadataParameter().unit, "GHz");
		EXPECT_FALSE((*pIt)->getParameterConstantForDataset());
		EXPECT_EQ((*pIt)->getMetadataParameter().values.size(), 2u);

		++pIt;
		EXPECT_EQ((*pIt)->getMetadataParameter().parameterName, "Length");
		EXPECT_TRUE((*pIt)->getParameterConstantForDataset());
		ASSERT_EQ((*pIt)->getMetadataParameter().values.size(), 1u);
		EXPECT_DOUBLE_EQ((*pIt)->getMetadataParameter().values.front().getDouble(), 12.5);
	}

	++it;
	{
		QuantityDescription* q = it->getQuantityDescription();
		ASSERT_NE(q, nullptr);
		EXPECT_EQ(q->getName(), "S-Parameter/|S[2][1]| (dB)");
		auto* qCurve = dynamic_cast<QuantityDescriptionCurve*>(q);
		ASSERT_NE(qCurve, nullptr);
		EXPECT_EQ(qCurve->getDataPoints().size(), 2u);
	}
}

TEST(PalaceResultManagerTest, CollectsSParameterCurvesFromPostproDirectory) {
	namespace fs = std::filesystem;
	const fs::path tempDir = fs::temp_directory_path() / ("ot_palace_sparam_test_" + WslPathMapper::makeUniqueRunId());
	fs::create_directories(tempDir / "driven");

	struct CleanupGuard {
		fs::path dir;
		~CleanupGuard() { WslPathMapper::removeStagingDir(dir); }
	} guard{ tempDir };

	{
		std::ofstream out(tempDir / "driven" / "port-S.csv");
		out << "f (GHz), |S[1][1]| (dB), arg(S[1][1]) (deg.), |S[2][1]| (dB), arg(S[2][1]) (deg.)\n"
		    << "1.0, -20.0, 0.0, 0.0, 90.0\n"
		    << "2.0, -14.0, -90.0, -6.020599913279624, 180.0\n";
	}

	const auto curves = PalaceResultManager::collectSParameterCurvesFromPostpro(tempDir);
	ASSERT_EQ(curves.size(), 2u);
	EXPECT_EQ(curves[0].curveLabel, "S1,1");
	EXPECT_TRUE(curves[0].isComplex);
	EXPECT_NEAR(curves[0].values[0].real(), 0.1, 1e-9);
	EXPECT_NEAR(curves[0].values[0].imag(), 0.0, 1e-9);

	EXPECT_EQ(curves[1].curveLabel, "S2,1");
	EXPECT_TRUE(curves[1].isComplex);
	EXPECT_NEAR(curves[1].values[0].real(), 0.0, 1e-9);
	EXPECT_NEAR(curves[1].values[0].imag(), 1.0, 1e-9);
	EXPECT_NEAR(curves[1].values[1].real(), -0.5, 1e-9);
	EXPECT_NEAR(curves[1].values[1].imag(), 0.0, 1e-9);
}
