// @otlicense
// File: test_PalaceParsers.cpp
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

#include "PalaceProgressParser.h"
#include "PalaceResultParser.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <vector>

TEST(PalaceParsersTest, TracksTransientStepsMonotonicallyWithoutPrematureSaturation) {
	std::vector<PalaceProgressUpdate> updates;
	PalaceProgressParser parser([&updates](const PalaceProgressUpdate& u) {
		updates.push_back(u);
	});

	parser.feedChunk("Characteristic length and time scales:\n");
	parser.feedChunk("Finished partitioning mesh into 2 subdomains\n");
	parser.feedChunk("Computing transient response for:\n");
	parser.feedChunk("It 0/200: t = 0.0 ns\n");
	parser.feedChunk("PCG solver converged in 7 iterations\n");
	parser.feedChunk("It 50/200: t = 0.25 ns\n");
	parser.feedChunk("PCG solver converged in 7 iterations\n");
	const int pctAt50 = parser.latest().percent;
	EXPECT_GE(pctAt50, 38);
	EXPECT_LE(pctAt50, 45);

	parser.feedChunk("It 200/200: t = 1.0 ns\n");
	EXPECT_EQ(parser.latest().percent, 90);
	parser.feedChunk("Elapsed Time Report (s)\n");
	EXPECT_EQ(parser.latest().percent, 99);
}

TEST(PalaceParsersTest, ParsesEigenmodeAndSParameterAndCapacitanceCsv) {
	namespace fs = std::filesystem;
	const fs::path base = fs::temp_directory_path() / "ot_palace_parser_csv_test";
	fs::create_directories(base);

	const fs::path eigCsv = base / "eig.csv";
	{
		std::ofstream out(eigCsv);
		out << "m, Re{f} (GHz), Im{f} (GHz), Q, Error (Bkwd.), Error (Abs.)\n"
			<< "1.00e+00, 1.03934e-01, 2.07869e-05, 2.50000e+03, 2.5e-13, 2.8e-08\n";
	}
	const auto modes = PalaceResultParser::parseEigenmodesCsv(eigCsv);
	ASSERT_EQ(modes.size(), 1u);
	EXPECT_EQ(modes[0].modeIndex, 1);
	EXPECT_NEAR(modes[0].freqReGHz, 0.103934, 1e-6);

	const fs::path sCsv = base / "port-S.csv";
	{
		std::ofstream out(sCsv);
		out << "f (GHz), |S[1][1]| (dB), |S[2][1]| (dB)\n"
			<< "2.0, -40.5, -0.08\n"
			<< "4.0, -41.1, -0.09\n";
	}
	const auto sTable = PalaceResultParser::parseSParametersCsv(sCsv);
	ASSERT_EQ(sTable.frequenciesGHz.size(), 2u);
	ASSERT_EQ(sTable.series.size(), 2u);
	EXPECT_NEAR(sTable.series[0].values[0], -40.5, 1e-6);

	const fs::path cCsv = base / "terminal-C.csv";
	{
		std::ofstream out(cCsv);
		out << "i, C[i][1] (F), C[i][2] (F)\n"
			<< "1, 1.24e-12, -4.79e-13\n"
			<< "2, -4.79e-13, 2.48e-12\n";
	}
	const auto cap = PalaceResultParser::parseCapacitanceMatrixCsv(cCsv);
	ASSERT_EQ(cap.matrixFarad.size(), 2u);
	EXPECT_NEAR(cap.matrixFarad[0][0], 1.24e-12, 1e-18);

	fs::remove_all(base);
}

TEST(PalaceParsersTest, MergesPvtuPiecesIntoSingleNullTerminatedVtu) {
	namespace fs = std::filesystem;
	const fs::path base = fs::temp_directory_path() / "ot_palace_pvtu_merge_test";
	fs::create_directories(base);

	{
		std::ofstream out(base / "proc000000.vtu");
		out << "<?xml version=\"1.0\"?>\n"
			<< "<VTKFile type=\"UnstructuredGrid\" version=\"0.1\" byte_order=\"LittleEndian\">\n"
			<< "<UnstructuredGrid>\n"
			<< "<Piece NumberOfPoints=\"1\" NumberOfCells=\"0\"><Points/></Piece>\n"
			<< "</UnstructuredGrid>\n</VTKFile>\n";
	}
	{
		std::ofstream out(base / "proc000001.vtu");
		out << "<?xml version=\"1.0\"?>\n"
			<< "<VTKFile type=\"UnstructuredGrid\" version=\"0.1\" byte_order=\"LittleEndian\">\n"
			<< "<UnstructuredGrid>\n"
			<< "<Piece NumberOfPoints=\"2\" NumberOfCells=\"0\"><Points/></Piece>\n"
			<< "</UnstructuredGrid>\n</VTKFile>\n";
	}
	const fs::path pvtu = base / "data.pvtu";
	{
		std::ofstream out(pvtu);
		out << "<VTKFile type=\"PUnstructuredGrid\">\n<PUnstructuredGrid>\n"
			<< "<Piece Source=\"proc000000.vtu\"/>\n"
			<< "<Piece Source=\"proc000001.vtu\"/>\n"
			<< "</PUnstructuredGrid>\n</VTKFile>\n";
	}

	const fs::path mergedVtu = base / "merged.vtu";
	const VtuMergeResult merged = PalaceResultParser::mergePvtuToSingleVtu(pvtu, mergedVtu);
	EXPECT_EQ(merged.pieceCount, 2u);
	EXPECT_GT(merged.totalBytes, 0u);

	const std::vector<char> buf = PalaceResultParser::readVtuNullTerminated(mergedVtu);
	ASSERT_FALSE(buf.empty());
	EXPECT_EQ(buf.back(), '\0');

	fs::remove_all(base);
}
