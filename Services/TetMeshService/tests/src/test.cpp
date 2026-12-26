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
#include "GmshMeshCreation.h"
#include "OTModelEntities/EntityMeshTet.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <gmsh.h_cwrap>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <set>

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

TEST(TetMeshService, CurvedMeshesAlwaysUseOptimization)
{
	EntityMeshTet mesh;
	mesh.createProperties("Materials", 1);
	auto order = dynamic_cast<EntityPropertiesSelection*>(mesh.getProperties().getProperty("Element order"));
	auto optimization = dynamic_cast<EntityPropertiesBoolean*>(mesh.getProperties().getProperty("Optimization"));
	ASSERT_NE(order, nullptr);
	ASSERT_NE(optimization, nullptr);

	Properties settings;
	for (bool enabled : { false, true })
	{
		optimization->setValue(enabled);
		for (const std::string choice : { "Medium (2)", "High (3)", "Low (1)" })
		{
			order->setValue(choice);
			settings.readSettings(&mesh);
			EXPECT_EQ(settings.getMeshOptimization(), enabled || choice != "Low (1)");
			EXPECT_EQ(optimization->getValue(), enabled);
		}
	}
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

class GmshTest : public testing::TestWithParam<int>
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

class JacobianErrors : public GmshTest {};

TEST_P(JacobianErrors, DetectInvertedElements)
{
	gmsh::option::setNumber("General.NumThreads", 1);
	gmsh::option::setNumber("Mesh.MeshSizeMin", 0.3);
	gmsh::option::setNumber("Mesh.MeshSizeMax", 0.3);
	gmsh::model::occ::addBox(0, 0, 0, 1, 1, 1);
	gmsh::model::occ::synchronize();
	gmsh::model::mesh::generate(3);
	gmsh::model::mesh::setOrder(GetParam());
	EXPECT_TRUE(GmshMeshCreation::findNegativeJacobians(2).empty());
	EXPECT_TRUE(GmshMeshCreation::findNegativeJacobians(3).empty());

	std::vector<size_t> nodes;
	std::vector<double> coords, parameters;
	gmsh::model::mesh::getNodes(nodes, coords, parameters, 3);
	ASSERT_FALSE(nodes.empty());
	gmsh::model::mesh::setNode(nodes.front(), { coords[0] + 0.5, coords[1], coords[2] }, {});
	EXPECT_TRUE(GmshMeshCreation::findNegativeJacobians(2).empty());
	EXPECT_FALSE(GmshMeshCreation::findNegativeJacobians(3).empty());

	// Linear triangles have a constant surface Jacobian relative to their own
	// normal. A local sign change within a triangle requires higher order.
	if (GetParam() == 1) return;

	// Move a node within the x-min face to invert adjacent triangles.
	gmsh::model::mesh::getNodes(nodes, coords, parameters, 2, 1);
	ASSERT_FALSE(nodes.empty());
	gmsh::model::mesh::setNode(nodes.front(), { coords[0], coords[1] + 0.5, coords[2] }, {});
	EXPECT_FALSE(GmshMeshCreation::findNegativeJacobians(2).empty());
}

static void generateBlockWithHole(int order, double radius)
{
	gmsh::option::setNumber("General.NumThreads", 1);
	gmsh::option::setNumber("Mesh.Algorithm3D", 11);
	gmsh::option::setNumber("Mesh.MeshSizeExtendFromBoundary", 0);
	gmsh::option::setNumber("Mesh.MeshSizeMax", 0.22);
	gmsh::option::setNumber("Mesh.Optimize", 0);
	gmsh::option::setNumber("Mesh.MinimumCircleNodes", 3);
	const int box = gmsh::model::occ::addBox(0, 0, 0, 1, 1, 0.5);
	const int hole = gmsh::model::occ::addCylinder(0.5, 0.5, -0.1, 0, 0, 0.7, radius);
	gmsh::vectorpair result;
	std::vector<gmsh::vectorpair> mapping;
	gmsh::model::occ::cut({ { 3, box } }, { { 3, hole } }, result, mapping);
	gmsh::model::occ::synchronize();
	gmsh::model::mesh::generate(2);
	gmsh::model::mesh::generate(3);
	gmsh::model::mesh::setOrder(order);
}

TEST_P(JacobianErrors, LocalCurvatureReduction)
{
	generateBlockWithHole(GetParam(), 0.15);
	auto triangles = GmshMeshCreation::findNegativeJacobians(2);
	auto tetrahedra = GmshMeshCreation::findNegativeJacobians(3);
	const size_t initial = triangles.size() + tetrahedra.size();
	std::set<size_t> allowed;
	for (const auto& errors : { triangles, tetrahedra })
	{
		for (size_t id : errors)
		{
			int type, dim, tag;
			std::vector<size_t> nodes;
			gmsh::model::mesh::getElement(id, type, nodes, dim, tag);
			allowed.insert(nodes.begin() + dim + 1, nodes.end());
		}
	}
	std::vector<size_t> ids, finalIds;
	std::vector<double> coords, finalCoords, parameters;
	gmsh::model::mesh::getNodes(ids, coords, parameters);
	const int reduction = GmshMeshCreation::reduceCurvature(triangles, tetrahedra);
	gmsh::model::mesh::getNodes(finalIds, finalCoords, parameters);
	ASSERT_EQ(ids, finalIds);
	std::cout << "Order " << GetParam() << ": " << initial << " inverted, "
		<< triangles.size() + tetrahedra.size() << " remaining, reduction " << reduction << "%" << std::endl;
	if (GetParam() == 1)
	{
		EXPECT_EQ(reduction, 0);
		EXPECT_EQ(coords, finalCoords);
		return;
	}

	EXPECT_GT(reduction, 0);
	EXPECT_LE(reduction, 100);
	EXPECT_TRUE(triangles.empty());
	EXPECT_TRUE(tetrahedra.empty());
	for (size_t i = 0; i < ids.size(); ++i)
	{
		if (allowed.count(ids[i])) continue;
		for (size_t k = 0; k < 3; ++k) EXPECT_EQ(coords[3 * i + k], finalCoords[3 * i + k]);
	}

	// A second check of the valid curved mesh must leave every node untouched.
	EXPECT_EQ(0, GmshMeshCreation::reduceCurvature(triangles, tetrahedra));
	gmsh::model::mesh::getNodes(ids, coords, parameters);
	EXPECT_EQ(coords, finalCoords);
	EXPECT_EQ(triangles, GmshMeshCreation::findNegativeJacobians(2));
	EXPECT_EQ(tetrahedra, GmshMeshCreation::findNegativeJacobians(3));
}

TEST_F(GmshTest, RepeatCurvatureCorrectionUntilNoProgress)
{
	generateBlockWithHole(3, 0.06);
	auto triangles = GmshMeshCreation::findNegativeJacobians(2);
	auto tetrahedra = GmshMeshCreation::findNegativeJacobians(3);
	size_t previous = triangles.size() + tetrahedra.size();
	std::vector<size_t> ids, finalIds;
	std::vector<double> coords, finalCoords, parameters;
	std::vector<size_t> history;
	const int reduction = GmshMeshCreation::reduceCurvature(triangles, tetrahedra,
		[&](int pass, size_t corrected, size_t remaining) {
			EXPECT_EQ(pass, history.size() + 1);
			EXPECT_EQ(corrected + remaining, previous);
			std::cout << "Pass " << pass << ": " << corrected << " corrected, "
				<< remaining << " remaining" << std::endl;
			if (!corrected) gmsh::model::mesh::getNodes(ids, coords, parameters);
			history.push_back(remaining);
			previous = remaining;
		});

	EXPECT_GT(reduction, 0);
	EXPECT_LE(reduction, 100);
	ASSERT_GE(history.size(), 3u);
	EXPECT_LE(history.size(), 5u);
	EXPECT_LT(history[1], history[0]);
	EXPECT_EQ(history.back(), history[history.size() - 2]);
	EXPECT_GT(history.back(), 0u);
	EXPECT_TRUE(triangles.empty());
	EXPECT_TRUE(tetrahedra.empty());
	gmsh::model::mesh::getNodes(finalIds, finalCoords, parameters);
	ASSERT_EQ(ids, finalIds);
	size_t moved = 0;
	for (size_t i = 0; i < ids.size(); ++i)
	{
		if (!std::equal(coords.begin() + 3 * i, coords.begin() + 3 * i + 3, finalCoords.begin() + 3 * i)) ++moved;
	}
	EXPECT_GT(moved, 0u);
	EXPECT_LE(moved, 64u);
	std::cout << "Patch: " << moved << " nodes moved, maximum overall reduction " << reduction << "%" << std::endl;
	for (int dim : { 2, 3 })
	{
		std::vector<int> types;
		std::vector<std::vector<size_t>> elements, nodes;
		gmsh::model::mesh::getElements(types, elements, nodes, dim);
		for (const auto& tags : elements)
		{
			std::vector<double> quality;
			gmsh::model::mesh::getElementQualities(tags, quality, "minDetJac");
			for (double value : quality) EXPECT_GT(value, 0.);
		}
	}
	EXPECT_EQ(triangles, GmshMeshCreation::findNegativeJacobians(2));
	EXPECT_EQ(tetrahedra, GmshMeshCreation::findNegativeJacobians(3));
}

TEST_F(GmshTest, RollBackLimitedPatch)
{
	generateBlockWithHole(3, 0.06);
	auto triangles = GmshMeshCreation::findNegativeJacobians(2);
	auto tetrahedra = GmshMeshCreation::findNegativeJacobians(3);
	std::vector<size_t> ids, finalIds;
	std::vector<double> coords, finalCoords, parameters;
	GmshMeshCreation::reduceCurvature(triangles, tetrahedra,
		[&](int, size_t corrected, size_t) {
			if (!corrected) gmsh::model::mesh::getNodes(ids, coords, parameters);
		}, 1);
	ASSERT_FALSE(ids.empty());
	gmsh::model::mesh::getNodes(finalIds, finalCoords, parameters);
	EXPECT_EQ(ids, finalIds);
	EXPECT_EQ(coords, finalCoords);
	EXPECT_EQ(triangles.size() + tetrahedra.size(), 1u);
	EXPECT_EQ(triangles, GmshMeshCreation::findNegativeJacobians(2));
	EXPECT_EQ(tetrahedra, GmshMeshCreation::findNegativeJacobians(3));
}

INSTANTIATE_TEST_SUITE_P(Gmsh, JacobianErrors, testing::Values(1, 2, 3));

class TetMeshAlgorithms : public GmshTest {};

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
