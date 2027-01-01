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
#include "ModelBuilder.h"
#include "MeshingRun.h"
#include <thread>
#include "GmshMeshCreation.h"
#include "OTModelEntities/EntityMeshTet.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_BuilderAlgo.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRep_Builder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Solid.hxx>
#include <cmath>
#include <gmsh.h_cwrap>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <set>

TEST(TetMeshService, CheckFacetedPrism)
{
	BRepBuilderAPI_MakePolygon polygon;
	for (int i = 0; i < 256; ++i)
	{
		const double angle = 2. * std::acos(-1.) * i / 256.;
		polygon.Add(gp_Pnt(std::cos(angle), std::sin(angle), 0.));
	}
	polygon.Close();
	const TopoDS_Shape prism = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(polygon.Wire()), gp_Vec(0., 0., 1.));
	ModelBuilder builder(nullptr);
	for (int i = 0; i < 3; ++i)
	{
		const auto start = std::chrono::steady_clock::now();
		ModelBuilder::CheckTimes times;
		const auto report = builder.checkShapeForVolumeMeshing(prism, 1.e-9, 1.e-18, 1.e-27, 0.1, true, &times);
		std::cout << "Prism check: " << std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - start).count() << " ms" << std::endl;
		std::cout << "Prism breakdown (ms): validity " << times.validity << ", incidence " << times.incidence
			<< ", edges " << times.edges << ", faces " << times.faces << ", volumes " << times.volumes
			<< ", coincident " << times.coincident << ", gaps " << times.gaps
			<< ", diagnostics " << times.diagnostics << std::endl;
		EXPECT_TRUE(report.meshable) << report.toString();
	}
}

TEST(TetMeshService, DetectCoincidentFacesInLargeSolid)
{
	// Six separate shells put the face count above the spatial index threshold.
	BRep_Builder builder;
	TopoDS_Solid solid;
	builder.MakeSolid(solid);
	for (int i = 0; i < 6; ++i)
	{
		const auto box = BRepPrimAPI_MakeBox(gp_Pnt(i * 2., 0., 0.), 2., 2., 2.).Shape();
		TopExp_Explorer shell(box, TopAbs_SHELL);
		ASSERT_TRUE(shell.More());
		builder.Add(solid, shell.Current());
	}
	ModelBuilder::CheckTimes times;
	const auto report = ModelBuilder(nullptr).checkShapeForVolumeMeshing(solid, 1.e-9, 1.e-18, 1.e-27, 0.1, true, &times);
	EXPECT_EQ(times.coincidenceDistances, 5u);
	EXPECT_FALSE(report.meshable);
	ASSERT_EQ(report.coincidentFaces.size(), 5u);
	for (int run = 0; run < 3; ++run)
	{
		const auto repeated = ModelBuilder(nullptr).checkShapeForVolumeMeshing(solid);
		ASSERT_EQ(repeated.coincidentFaces.size(), report.coincidentFaces.size());
		for (size_t i = 0; i < report.coincidentFaces.size(); ++i)
		{
			EXPECT_TRUE(repeated.coincidentFaces[i].first.IsSame(report.coincidentFaces[i].first));
			EXPECT_TRUE(repeated.coincidentFaces[i].second.IsSame(report.coincidentFaces[i].second));
			EXPECT_EQ(repeated.coincidentFaces[i].distance, report.coincidentFaces[i].distance);
		}
	}
}

TEST(TetMeshService, RejectDisjointFacesWithOverlappingBounds)
{
	// A rotated square grid of cylindrical cavities. Adjacent bounding boxes
	// overlap in all axes, but the surfaces are separated by a positive gap.
	TopoDS_Solid background = BRepPrimAPI_MakeSphere(20.).Solid();
	BRep_Builder builder;
	for (int i = 0; i < 36; ++i)
	{
		const int row = i / 6;
		const int col = i % 6;
		const gp_Ax2 axis(gp_Pnt(1.5 * (row - col), 1.5 * (row + col - 5), -1.), gp::DZ());
		const auto cavity = BRepPrimAPI_MakeCylinder(axis, 1., 2.).Shape();
		TopExp_Explorer shell(cavity, TopAbs_SHELL);
		ASSERT_TRUE(shell.More());
		builder.Add(background, shell.Current().Reversed());
	}

	ModelBuilder model(nullptr);
	for (int run = 0; run < 3; ++run)
	{
		ModelBuilder::CheckTimes times;
		const auto report = model.checkShapeForVolumeMeshing(background, 1.e-9, 1.e-18, 1.e-27, 0.1, true, &times);
		std::cout << "Cylinder grid coincidence check: " << times.coincident << " ms" << std::endl;
		EXPECT_GT(times.coincidenceSamples, 0u);
		EXPECT_EQ(times.coincidenceDistances, 0u);
		EXPECT_TRUE(report.coincidentFaces.empty());
	}
}

TEST(TetMeshService, CheckThinCylindricalWall)
{
	ModelBuilder builder(nullptr);
	for (double radius : { 0.8, 0.99 })
	{
		const TopoDS_Shape outer = BRepPrimAPI_MakeCylinder(1., 1.);
		const TopoDS_Shape inner = BRepPrimAPI_MakeCylinder(radius, 1.);
		const TopoDS_Shape tube = BRepAlgoAPI_Cut(outer, inner);
		const auto report = builder.checkShapeForVolumeMeshing(tube);
		EXPECT_EQ(report.thinGapFaces.empty(), radius == 0.8) << report.toString();
	}
}

TEST(TetMeshService, RejectSampledGapWithTouchingRim)
{
	// The sampled interior of the conical cavity looks like a thin gap,
	// but the two curved faces touch at the lower circular rim.
	TopoDS_Solid outer = BRepPrimAPI_MakeCylinder(1., 1.).Solid();
	const auto cavity = BRepPrimAPI_MakeCone(1., 0.99, 1.).Shape();
	TopExp_Explorer shell(cavity, TopAbs_SHELL);
	ASSERT_TRUE(shell.More());
	BRep_Builder builder;
	builder.Add(outer, shell.Current().Reversed());

	ModelBuilder::CheckTimes times;
	const auto report = ModelBuilder(nullptr).checkShapeForVolumeMeshing(outer, 1.e-9, 1.e-18, 1.e-27, 0.1, true, &times);
	EXPECT_EQ(times.sampledPairs, 1u);
	EXPECT_EQ(times.distancePairs, 1u);
	EXPECT_TRUE(report.thinGapFaces.empty());
}

TEST(TetMeshService, DetectGapAtSphericalBoundary)
{
	TopoDS_Solid background = BRepPrimAPI_MakeSphere(1.).Solid();
	const auto cavity = BRepPrimAPI_MakeSphere(0.99).Shape();
	TopExp_Explorer shell(cavity, TopAbs_SHELL);
	ASSERT_TRUE(shell.More());
	BRep_Builder builder;
	builder.Add(background, shell.Current().Reversed());

	const auto report = ModelBuilder(nullptr).checkShapeForVolumeMeshing(background);
	ASSERT_EQ(report.thinGapFaces.size(), 1u);
	EXPECT_NEAR(report.thinGapFaces.front().meanDistance, 0.01, 1.e-8);
}

TEST(TetMeshService, CheckGapsInSphericalBackground)
{
	// Closely spaced cylindrical cavities have only local proximity. The
	// annular cavity has a genuinely thin gap over the entire curved wall.
	TopoDS_Solid background = BRepPrimAPI_MakeSphere(20.).Solid();
	BRep_Builder builder;
	for (int i = 0; i < 36; ++i)
	{
		const gp_Ax2 axis(gp_Pnt((i % 6 - 2.5) * 2.03, (i / 6 - 2.5) * 2.03, -1.), gp::DZ());
		TopoDS_Shape cavity = BRepPrimAPI_MakeCylinder(axis, 1., 2.);
		if (i == 0) cavity = BRepAlgoAPI_Cut(cavity, BRepPrimAPI_MakeCylinder(axis, 0.99, 2.));
		TopExp_Explorer shell(cavity, TopAbs_SHELL);
		ASSERT_TRUE(shell.More());
		builder.Add(background, shell.Current().Reversed());
	}

	ModelBuilder model(nullptr);
	for (int run = 0; run < 3; ++run)
	{
		ModelBuilder::CheckTimes times;
		const auto report = model.checkShapeForVolumeMeshing(background, 1.e-9, 1.e-18, 1.e-27, 0.1, true, &times);
		std::cout << "Background gap check: " << times.gaps << " ms, distance " << times.gapDistance
			<< " ms, sampling " << times.gapSampling << " ms" << std::endl;
		std::cout << "Pairs sampled: " << times.sampledPairs << ", exact checks: " << times.distancePairs << std::endl;
		EXPECT_EQ(times.distancePairs, 1u);
		EXPECT_GT(times.sampledPairs, 1u);
		ASSERT_EQ(report.thinGapFaces.size(), 1u);
		EXPECT_NEAR(report.thinGapFaces.front().meanDistance, 0.01, 1.e-8);
	}
}

TEST(TetMeshService, CompareBooleanExecutionModes)
{
	// A plate intersected by cylinders, optionally inside a background sphere.
	// Recreate the inputs each time so neither run inherits modified topology.
	for (int count : { 2, 12, 38 })
	{
		std::vector<double> reference;
		for (bool parallel : { false, true })
		{
			TopTools_ListOfShape inputs;
			if (count > 2) inputs.Append(BRepPrimAPI_MakeSphere(20.).Shape());
			inputs.Append(BRepPrimAPI_MakeBox(gp_Pnt(-7., -7., -0.5), 14., 14., 1.).Shape());
			for (int i = 0; inputs.Size() < count; ++i)
			{
				const gp_Ax2 axis(gp_Pnt((i % 6 - 2.5) * 2., (i / 6 - 2.5) * 2., -1.), gp::DZ());
				inputs.Append(BRepPrimAPI_MakeCylinder(axis, 0.6, 2.).Shape());
			}

			BRepAlgoAPI_BuilderAlgo operation;
			operation.SetRunParallel(parallel);
			operation.SetArguments(inputs);
			const auto start = std::chrono::steady_clock::now();
			operation.Build();
			const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
			std::cout << "Boolean inputs " << count << ", parallel " << parallel << ": "
				<< elapsed.count() << " ms" << std::endl;
			ASSERT_TRUE(operation.IsDone());
			ASSERT_FALSE(operation.HasErrors());
			ASSERT_TRUE(BRepCheck_Analyzer(operation.Shape()).IsValid());

			std::vector<double> values;
			for (auto type : { TopAbs_SOLID, TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX })
			{
				TopTools_IndexedMapOfShape shapes;
				TopExp::MapShapes(operation.Shape(), type, shapes);
				values.push_back(shapes.Extent());
			}
			// ModelBuilder assigns child names in history order.
			auto record = [&](const TopTools_ListOfShape& parts) {
				values.push_back(parts.Size());
				for (const auto& part : parts)
				{
					GProp_GProps props;
					BRepGProp::VolumeProperties(part, props);
					values.push_back(props.Mass());
					const auto centre = props.CentreOfMass();
					values.insert(values.end(), { centre.X(), centre.Y(), centre.Z() });
				}
			};
			for (const auto& input : inputs)
			{
				values.push_back(operation.IsDeleted(input));
				record(operation.Generated(input));
				record(operation.Modified(input));
			}
			if (!parallel) reference = values;
			else
			{
				ASSERT_EQ(reference.size(), values.size());
				for (size_t i = 0; i < values.size(); ++i)
					EXPECT_NEAR(values[i], reference[i], 1.e-8) << "Inputs " << count << ", entry " << i;
			}
		}
	}
}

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

TEST(TetMeshService, OptimizationEnabledByDefault)
{
	EntityMeshTet mesh;
	mesh.createProperties("Materials", 1);
	auto optimization = dynamic_cast<EntityPropertiesBoolean*>(mesh.getProperties().getProperty("Optimization"));
	ASSERT_NE(optimization, nullptr);
	EXPECT_TRUE(optimization->getValue());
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

TEST(TetMeshService, AbortDuringModelBuildingStopsSelection)
{
	ModelBuilder builder(nullptr);
	const TopoDS_Shape shape = BRepPrimAPI_MakeBox(1., 1., 1.);
	{
		MeshingRun run;
		ASSERT_TRUE(run.acquired());
		MeshingRun busy;
		EXPECT_FALSE(busy.acquired());
		std::thread abort([] { MeshingRun::requestAbort(); });
		abort.join();
		EXPECT_THROW(builder.checkShapeForVolumeMeshing(shape), MeshingRun::Cancelled);
		EXPECT_FALSE(MeshingRun::beginCommit());
		EXPECT_FALSE(MeshingRun::nextMesh());
	}

	MeshingRun run;
	ASSERT_TRUE(run.acquired());
	EXPECT_NO_THROW(builder.checkShapeForVolumeMeshing(shape));
	ASSERT_TRUE(MeshingRun::beginCommit());
	MeshingRun::requestAbort();
	EXPECT_FALSE(MeshingRun::cancelled());
	EXPECT_TRUE(MeshingRun::nextMesh());
}

TEST_F(GmshTest, AbortDuringEdgeMeshingAndRestart)
{
	std::vector<int> types;
	{
		MeshingRun run;
		ASSERT_TRUE(run.acquired());
		gmsh::model::occ::addBox(0., 0., 0., 1., 1., 1.);
		gmsh::model::occ::synchronize();
		int error = 0;
		gmshModelMeshSetSizeCallback([](int dim, int, double, double, double, double size, void*) {
			if (dim == 1) MeshingRun::requestAbort();
			return size;
		}, nullptr, &error);
		ASSERT_EQ(error, 0);
		gmsh::model::mesh::generate(2);
		gmshModelMeshRemoveSizeCallback(&error);
		EXPECT_EQ(error, 0);
		EXPECT_TRUE(MeshingRun::cancelled());
		gmsh::model::mesh::getElementTypes(types, 2);
		EXPECT_TRUE(types.empty());
	}

	MeshingRun run;
	ASSERT_TRUE(run.acquired());
	gmsh::clear();
	gmsh::model::occ::addBox(0., 0., 0., 1., 1., 1.);
	gmsh::model::occ::synchronize();
	gmsh::model::mesh::generate(3);
	gmsh::model::mesh::getElementTypes(types, 3);
	EXPECT_FALSE(types.empty());
}

TEST_F(GmshTest, DetectDegenerateElementsWithoutOptimization)
{
	gmsh::option::setNumber("Mesh.Optimize", 0);
	const int volume = gmsh::model::addDiscreteEntity(3);
	gmsh::model::mesh::addNodes(3, volume, { 1, 2, 3, 4, 5, 6, 7, 8, 9 }, {
		0., 0., 0.,  1., 0., 0.,  0., 1., 0.,  1., 1., 0.,  0., 0., 1.e-16,
		1.e-8, 0., 0.,  0., 1.e-8, 0.,  0., 0., 1.e-8,  0., 0., -1. });
	// Flat, nearly flat, small but well-shaped, and inverted.
	gmsh::model::mesh::addElementsByType(volume, 4, { 1, 2, 3, 4 }, {
		1, 2, 3, 4,  1, 2, 3, 5,  1, 6, 7, 8,  1, 2, 3, 9 });
	std::vector<size_t> degenerate;
	EXPECT_EQ(GmshMeshCreation::findNegativeJacobians(3, &degenerate), std::vector<size_t>({ 4 }));
	EXPECT_EQ(degenerate, std::vector<size_t>({ 1, 2 }));

	const int surface = gmsh::model::addDiscreteEntity(2);
	gmsh::model::mesh::addElementsByType(surface, 2, { 5, 6 }, { 1, 2, 6,  1, 6, 7 });
	EXPECT_TRUE(GmshMeshCreation::findNegativeJacobians(2, &degenerate).empty());
	EXPECT_EQ(degenerate, std::vector<size_t>({ 5 }));
}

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
