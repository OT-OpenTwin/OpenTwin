// @otlicense
// File: test_PalaceConfigBuilder.cpp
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

#include "PalaceConfigBuilder.h"

#include <gtest/gtest.h>
#include <stdexcept>

TEST(PalaceConfigBuilderTest, GeneratesDrivenConfigWithLumpedPorts) {
	PalaceConfig cfg;
	cfg.problemType = PalaceProblemType::Driven;
	cfg.meshFile = "/var/tmp/job1/model.msh";
	cfg.outputDir = "/var/tmp/job1/postpro";
	cfg.l0Meters = 1.0e-3;
	cfg.order = 2;

	PalaceMaterialSpec mat;
	mat.attributes = { 1 };
	mat.permittivity = 2.08;
	mat.permeability = 1.0;
	cfg.materials.push_back(mat);

	cfg.pecAttributes = { 2 };
	PalaceLumpedPortSpec port1;
	port1.index = 1;
	port1.resistanceOhm = 50.0;
	port1.excitation = true;
	port1.elements.push_back({ { 3 }, "+R" });
	cfg.lumpedPorts.push_back(port1);

	cfg.driven.minFreqGHz = 2.0;
	cfg.driven.maxFreqGHz = 10.0;
	cfg.driven.freqStepGHz = 2.0;

	const std::string json = PalaceConfigBuilder::buildJson(cfg);
	EXPECT_NE(json.find("\"Type\": \"Driven\""), std::string::npos);
	EXPECT_NE(json.find("\"LumpedPort\""), std::string::npos);
	EXPECT_NE(json.find("\"Direction\": \"+R\""), std::string::npos);
	EXPECT_NE(json.find("\"Permittivity\": 2.08"), std::string::npos);
}

TEST(PalaceConfigBuilderTest, RejectsInvalidEmptyMaterials) {
	PalaceConfig cfg;
	cfg.meshFile = "model.msh";
	EXPECT_THROW(PalaceConfigBuilder::validate(cfg), std::invalid_argument);
}

TEST(PalaceConfigBuilderTest, PatchesJsoncWithCommentsAndTrailingCommas) {
	const std::string rawJsonc = R"({
		// Palace example comment
		"Problem": {
			"Type": "Eigenmode",
			"Output": "postpro/old",
		},
		"Model": {
			"Mesh": "mesh/old.msh",
		},
	})";

	PalaceConfigPatchOptions patch;
	patch.meshPath = "/var/tmp/run/model.msh";
	patch.outputDir = "/var/tmp/run/postpro";

	const std::string patched = PalaceConfigBuilder::patchJsonString(rawJsonc, patch);
	EXPECT_NE(patched.find("/var/tmp/run/model.msh"), std::string::npos);
	EXPECT_NE(patched.find("/var/tmp/run/postpro"), std::string::npos);
}
