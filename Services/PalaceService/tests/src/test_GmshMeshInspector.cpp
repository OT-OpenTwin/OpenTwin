// @otlicense
// File: test_GmshMeshInspector.cpp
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

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

TEST(GmshMeshInspectorTest, ClassifiesOpenTwinPhysicalGroupPrefixes) {
	std::string clean;
	EXPECT_EQ(GmshMeshInspector::classifyPhysicalGroup(3, "*Dielectric", clean), PhysicalGroupKind::Volume);
	EXPECT_EQ(clean, "Dielectric");

	EXPECT_EQ(GmshMeshInspector::classifyPhysicalGroup(2, "#CavityWall", clean), PhysicalGroupKind::Surface);
	EXPECT_EQ(clean, "CavityWall");

	EXPECT_EQ(GmshMeshInspector::classifyPhysicalGroup(2, "$BOUNDARY", clean), PhysicalGroupKind::ExteriorBoundary);
	EXPECT_EQ(clean, "$BOUNDARY");

	EXPECT_EQ(GmshMeshInspector::classifyPhysicalGroup(2, "%Port1", clean), PhysicalGroupKind::Annotation);
	EXPECT_EQ(clean, "Port1");
}

TEST(GmshMeshInspectorTest, ParsesSyntheticMsh22Ascii) {
	namespace fs = std::filesystem;
	const fs::path meshPath = fs::temp_directory_path() / "ot_palace_unit_msh22.msh";
	{
		std::ofstream out(meshPath);
		out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n"
			<< "$PhysicalNames\n3\n"
			<< "3 1 \"*AirVolume\"\n"
			<< "2 2 \"#OuterPEC\"\n"
			<< "2 3 \"%Port1\"\n"
			<< "$EndPhysicalNames\n"
			<< "$Nodes\n4\n"
			<< "1 0 0 0\n2 1 0 0\n3 0 1 0\n4 0 0 1\n"
			<< "$EndNodes\n"
			<< "$Elements\n2\n"
			<< "1 4 2 1 1 1 2 3 4\n"
			<< "2 2 2 2 2 1 2 3\n"
			<< "$EndElements\n";
	}

	const GmshMeshInfo info = GmshMeshInspector::inspectFile(meshPath);
	fs::remove(meshPath);

	EXPECT_TRUE(info.isMsh22());
	EXPECT_FALSE(info.isBinary);
	EXPECT_EQ(info.stats.totalNodes, 4u);
	EXPECT_EQ(info.stats.tetrahedra, 1u);
	EXPECT_EQ(info.stats.triangles, 1u);
	ASSERT_EQ(info.physicalGroups.size(), 3u);

	const auto vol = info.findGroupByName("AirVolume");
	ASSERT_TRUE(vol.has_value());
	EXPECT_EQ(vol->tag, 1);
	EXPECT_EQ(vol->kind, PhysicalGroupKind::Volume);
}
