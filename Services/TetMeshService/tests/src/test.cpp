// @otlicense
// File: test.cpp
// 
// License:
// Copyright 2025 by OpenTwin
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

#include "Properties.h"
#include "OTModelEntities/EntityMeshTet.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <gmsh.h_cwrap>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>

TEST(TetMeshService, VolumeAlgorithmSelection)
{
	EntityMeshTet mesh;
	mesh.createProperties("Materials", 1);
	auto selection = dynamic_cast<EntityPropertiesSelection*>(mesh.getProperties().getProperty("3D mesh algorithm"));
	ASSERT_NE(selection, nullptr);
	EXPECT_EQ(selection->getValue(), "Parallel Delaunay");
	Properties settings;
	settings.readSettings(&mesh);
	EXPECT_EQ(settings.getMeshAlg3D(), 11);
}

TEST(TetMeshService, RestoredMeshesKeepVolumeAlgorithm)
{
	using bsoncxx::builder::basic::kvp;
	for (const std::string choice : { "Delauney", "HXT", "Parallel Delaunay" })
	{
		EntityMeshTet mesh;
		mesh.createProperties("Materials", 1);
		auto selection = dynamic_cast<EntityPropertiesSelection*>(mesh.getProperties().getProperty("3D mesh algorithm"));
		ASSERT_NE(selection, nullptr);
		if (choice != "Parallel Delaunay")
		{
			// Simulate the option list stored before the Gmsh 5 update.
			selection->resetOptions(std::list<std::string>{ "Delauney", "HXT" });
		}
		selection->setValue(choice);

		auto stored = bsoncxx::builder::basic::make_document(
			kvp("SchemaVersion_EntityMeshTet", 1), kvp("EntityID", 10LL), kvp("Version", 1LL),
			kvp("Name", "Meshes/TetMesh1"), kvp("initiallyHidden", false),
			kvp("MeshValid", false), kvp("MeshData", -1LL),
			kvp("Properties", bsoncxx::from_json(mesh.getProperties().createJSON(nullptr, false))));
		EntityMeshTet restored;
		std::map<ot::UID, EntityBase*> entities;
		restored.restoreFromDataBase(nullptr, nullptr, nullptr, stored.view(), entities);
		auto algorithm = dynamic_cast<EntityPropertiesSelection*>(restored.getProperties().getProperty("3D mesh algorithm"));
		ASSERT_NE(algorithm, nullptr);
		EXPECT_EQ(algorithm->getValue(), choice);
		const auto options = algorithm->getOptionStrings();
		EXPECT_EQ(std::count(options.begin(), options.end(), "Parallel Delaunay"), 1);
		Properties settings;
		settings.readSettings(&restored);
		EXPECT_EQ(settings.getMeshAlg3D(), choice == "Delauney" ? 1 : choice == "HXT" ? 10 : 11);
	}
}

class TetMeshAlgorithms : public testing::TestWithParam<int>
{
protected:
	void SetUp() override
	{
		gmsh::initialize(0, nullptr, false);
		gmsh::option::setNumber("General.Terminal", 0);
		gmsh::option::setNumber("General.NumThreads", 4);
	}

	void TearDown() override
	{
		gmsh::finalize();
	}
};

TEST_P(TetMeshAlgorithms, MeshNativeShape)
{
	std::string version, options;
	gmsh::option::getString("General.Version", version);
	EXPECT_EQ(version, "5.0.0");
	gmsh::option::getString("General.BuildOptions", options);
	EXPECT_NE(options.find("OpenMP"), std::string::npos);

	const TopoDS_Shape shape = BRepPrimAPI_MakeBox(1., 1., 1.).Shape();
	gmsh::model::add("box");
	gmsh::vectorpair entities;
	gmsh::model::occ::importShapesNativePointer(&shape, entities, false);
	gmsh::model::occ::synchronize();
	gmsh::option::setNumber("Mesh.Algorithm3D", GetParam());
	const int field = gmsh::model::mesh::field::add("MathEval");
	gmsh::model::mesh::field::setString(field, "F", "0.05");
	gmsh::model::mesh::field::setAsBackgroundMesh(field);
	gmsh::model::mesh::generate(2);
	const auto start = std::chrono::steady_clock::now();
	gmsh::model::mesh::generate(3);
	const auto elapsed = std::chrono::steady_clock::now() - start;

	std::vector<size_t> elements, nodes;
	gmsh::model::mesh::getElementsByType(4, elements, nodes);
	ASSERT_FALSE(elements.empty());
	EXPECT_EQ(nodes.size(), 4 * elements.size());
	std::vector<double> quality;
	gmsh::model::mesh::getElementQualities(elements, quality, "minSICN");
	ASSERT_EQ(quality.size(), elements.size());
	const double minimum = *std::min_element(quality.begin(), quality.end());
	EXPECT_GT(minimum, 0.);
	std::cout << "Algorithm " << GetParam() << ": " << elements.size() << " tetrahedra, minSICN "
		<< minimum << ", 3D time " << std::chrono::duration<double>(elapsed).count() << " s\n";
}

INSTANTIATE_TEST_SUITE_P(Gmsh, TetMeshAlgorithms, testing::Values(1, 10, 11));
