// @otlicense
// File: TestSurfaceContourSampling.cpp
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

#include "VtkSurfaceContourSampling.h"
#include "DataSourceUnstructuredMesh.h"
#include "VtkDriverWithScaling.h"
#include "VtkDriverUnstructuredScalarVolume.h"
#include "VtkDriverUnstructuredVectorVolume.h"

#include "OTModelEntities/EntityInformation.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityMeshTetFace.h"
#include "OTModelEntities/EntityMeshTetFaceData.h"
#include "OTModelEntities/EntityMeshTetItem.h"
#include "OTModelEntities/EntityMeshTetNodes.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityResultUnstructuredMesh.h"
#include "OTModelEntities/EntityResultUnstructuredMeshData.h"
#include "OTModelEntities/EntityVisVtkScalarVolume.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesSelection.h"
#include "OTModelEntities/EntityVisUnstructuredScalarVolume.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesDouble.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesEntityList.h"
#include "OTModelEntities/EntityVisUnstructuredVectorVolume.h"

#include <gtest/gtest.h>
#include <bsoncxx/builder/basic/array.hpp>
#include <osg/Geode>
#include <osg/Geometry>
#include <osg/LightModel>
#include <osg/Material>
#include <osg/Switch>
#include <osg/Texture2D>
#include <osgDB/Registry>
#include <sstream>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkCleanPolyData.h>
#include <vtkUnsignedCharArray.h>
#include <vtkDoubleArray.h>
#include <vtkFloatArray.h>
#include <vtkCubeSource.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkRectilinearGrid.h>
#include <vtkSelectEnclosedPoints.h>
#include <vtkTransform.h>
#include <vtkTransformFilter.h>
#include <vtkTrivialProducer.h>
#include <vtkTriangle.h>
#include <vtkTriangleFilter.h>

class SurfaceContourSmoothingTest : public testing::Test
{
protected:
	void SetUp() override
	{
		view.setResultType(EntityResultBase::CARTESIAN_NODE);
		view.createProperties();
		PropertiesVisCartesianVector names;
		auto* mode = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(names.GetNameVisType()));
		ASSERT_NE(mode, nullptr);
		mode->setValue(names.GetValueContour3D());
		view.updatePropertyVisibilities();
		smoothing = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty("Smoothing", "Contour"));
		ASSERT_NE(smoothing, nullptr);

		vtkNew<vtkDoubleArray> axis;
		for (double x : {0., 0.5, 1.5}) axis->InsertNextValue(x);
		grid->SetDimensions(3, 3, 3);
		grid->SetXCoordinates(axis);
		grid->SetYCoordinates(axis);
		grid->SetZCoordinates(axis);
		surface->SetPoints(points);
		surface->SetPolys(faces);
		normals->SetNumberOfComponents(3);
		surface->GetPointData()->SetNormals(normals);
		surface->GetPointData()->SetScalars(values);
	}

	void addPoint(double x, double y, double value)
	{
		points->InsertNextPoint(x, y, 0.);
		values->InsertNextValue(value);
		normals->InsertNextTuple3(0., 0., 1.);
	}

	vtkSmartPointer<vtkPolyData> display(const std::string& level)
	{
		smoothing->setValue(level);
		return smoothSurfaceContour(*surface, *grid, 2., view);
	}

	EntityVisVtkVectorVolumeComplex view;
	EntityPropertiesSelection* smoothing = nullptr;
	vtkNew<vtkRectilinearGrid> grid;
	vtkNew<vtkPolyData> surface;
	vtkNew<vtkPoints> points;
	vtkNew<vtkDoubleArray> values;
	vtkNew<vtkFloatArray> normals;
	vtkNew<vtkCellArray> faces;
};

TEST_F(SurfaceContourSmoothingTest, FiltersWithinEachPatchAndPreservesSourceAndPeaks)
{
	// Two separate triangles sharing the same positions, as at a contact.
	for (double value : {0., 0.06})
	{
		const auto first = points->GetNumberOfPoints();
		addPoint(0., 0., value);
		addPoint(0.5, 0., 0.06);
		addPoint(0., 0.5, 0.06);
		const vtkIdType ids[] = {first, first + 1, first + 2};
		faces->InsertNextCell(3, ids);
	}
	addPoint(1., 1., 1.);
	addPoint(2., 1., 0.);
	addPoint(1., 2., 0.);
	const vtkIdType peak[] = {6, 7, 8};
	faces->InsertNextCell(3, peak);

	double previous = 0.;
	for (auto level : {"Low", "Medium", "High"})
	{
		auto result = display(level);
		ASSERT_EQ(result->GetNumberOfPoints(), 9);
		auto* filtered = result->GetPointData()->GetScalars();
		EXPECT_GT(filtered->GetTuple1(0), previous);
		previous = filtered->GetTuple1(0);
		EXPECT_LT(previous, 0.06);
		EXPECT_DOUBLE_EQ(filtered->GetTuple1(3), 0.06);
		EXPECT_NEAR(filtered->GetTuple1(6), 1., 1.e-6);
	}
	EXPECT_EQ(display("Off").GetPointer(), surface.GetPointer());
	EXPECT_EQ(values->GetTuple1(0), 0.);
}

TEST_F(SurfaceContourSmoothingTest, UsesLocalSpacingInModelUnits)
{
	// The second cell is twice as wide. Both triangles cover half a cell.
	for (double x : {0., 1.})
	{
		const auto first = points->GetNumberOfPoints();
		addPoint(x, 0., 0.);
		addPoint(x == 0. ? 0.5 : 2., 0., 0.04);
		addPoint(x, 0.5, 1.);
		const vtkIdType ids[] = {first, first + 1, first + 2};
		faces->InsertNextCell(3, ids);
	}
	auto result = display("Low");
	auto* filtered = result->GetPointData()->GetScalars();
	EXPECT_GT(filtered->GetTuple1(0), 0.);
	EXPECT_DOUBLE_EQ(filtered->GetTuple1(0), filtered->GetTuple1(3));
}

TEST_F(SurfaceContourSmoothingTest, ReducesFlatRegionsWithoutHolesOrInvertedFaces)
{
	constexpr int width = 13;
	for (int y = 0; y < width; ++y)
	{
		for (int x = 0; x < width; ++x)
		{
			addPoint(x * 0.25, y * 0.25, x == 6 && y == 6 ? 1. : 0.);
			if (x == 0 || y == 0) continue;
			const vtkIdType i = y * width + x;
			const vtkIdType ids[] = {i - width - 1, i - width, i, i - width - 1, i, i - 1};
			faces->InsertNextCell(3, ids);
			faces->InsertNextCell(3, ids + 3);
		}
	}
	auto result = display("Low");
	EXPECT_LT(result->GetNumberOfPolys(), faces->GetNumberOfCells() / 2);
	EXPECT_NEAR(result->GetScalarRange()[1], 1., 1.e-6);
	EXPECT_EQ(result->GetPointData()->GetNormals()->GetNumberOfTuples(), result->GetNumberOfPoints());
	auto* polys = result->GetPolys();
	vtkIdType count;
	const vtkIdType* ids;
	double area = 0.;
	for (polys->InitTraversal(); polys->GetNextCell(count, ids);)
	{
		ASSERT_EQ(count, 3);
		double a[3], b[3], c[3];
		result->GetPoint(ids[0], a);
		result->GetPoint(ids[1], b);
		result->GetPoint(ids[2], c);
		const double twiceArea = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
		EXPECT_GT(twiceArea, 0.);
		area += 0.5 * twiceArea;
	}
	EXPECT_DOUBLE_EQ(area, 9.);
	EXPECT_EQ(display("Off")->GetNumberOfPolys(), 288);
}

class SurfaceContourSamplingTest : public testing::TestWithParam<double>
{
};

TEST_P(SurfaceContourSamplingTest, SamplesClippedFacetsOnDumpBoundary)
{
	vtkNew<vtkDoubleArray> coordinates;
	coordinates->InsertNextValue(0.0);
	coordinates->InsertNextValue(0.5);
	coordinates->InsertNextValue(1.0);

	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(3, 3, 3);
	grid->SetXCoordinates(coordinates);
	grid->SetYCoordinates(coordinates);
	grid->SetZCoordinates(coordinates);

	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("DisplayField");
	vectors->SetNumberOfComponents(3);
	for (vtkIdType i = 0; i < grid->GetNumberOfPoints(); ++i)
	{
		double point[3];
		grid->GetPoint(i, point);
		vectors->InsertNextTuple3(point[0], 2.0 * point[1], 3.0);
	}
	grid->GetPointData()->SetVectors(vectors);

	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(grid);

	const double z = GetParam();
	vtkNew<vtkPoints> points;
	points->SetDataTypeToDouble();
	points->InsertNextPoint(-1.0, -1.0, z);
	points->InsertNextPoint(3.0, -1.0, z);
	points->InsertNextPoint(-1.0, 3.0, z);
	points->InsertNextPoint(0.0, 0.0, 2.0);
	points->InsertNextPoint(1.0, 0.0, 2.0);
	points->InsertNextPoint(0.0, 1.0, 2.0);

	vtkNew<vtkCellArray> triangles;
	const vtkIdType first[] = {0, 1, 2};
	const vtkIdType second[] = {3, 4, 5};
	triangles->InsertNextCell(3, first);
	triangles->InsertNextCell(3, second);
	vtkNew<vtkCellArray> singleFacets;
	singleFacets->DeepCopy(triangles);
	const vtkIdType duplicate[] = {2, 1, 0};
	triangles->InsertNextCell(3, duplicate);

	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);

	const auto samples = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid);
	ASSERT_GT(samples->GetNumberOfPolys(), 2);
	surface->SetPolys(singleFacets);
	const auto single = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid);
	EXPECT_EQ(samples->GetNumberOfPolys(), single->GetNumberOfPolys());

	auto* sampledVectors = samples->GetPointData()->GetVectors();
	ASSERT_NE(sampledVectors, nullptr);
	for (vtkIdType i = 0; i < samples->GetNumberOfPoints(); ++i)
	{
		double point[3];
		samples->GetPoint(i, point);
		EXPECT_GE(point[0], -1e-12);
		EXPECT_LE(point[0], 1.0 + 1e-12);
		EXPECT_GE(point[1], -1e-12);
		EXPECT_LE(point[1], 1.0 + 1e-12);
		EXPECT_DOUBLE_EQ(point[2], z);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 0), point[0], 1e-8);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 1), 2.0 * point[1], 1e-8);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 2), 3.0, 1e-8);
	}
}

INSTANTIATE_TEST_SUITE_P(DumpBoundaries, SurfaceContourSamplingTest,
	testing::Values(0.0, 1.0, 1.0 + 1e-15));

TEST(SurfaceContourMeshBoundaryTest, UsesAdjacentCellCentresOnlyAtCoveredMeshBoundaries)
{
	vtkNew<vtkDoubleArray> coordinates;
	for (double value : {1.0, 3.0 + 1e-11, 6.0})
	{
		coordinates->InsertNextValue(value * 1e-3);
	}

	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(3, 3, 3);
	grid->SetXCoordinates(coordinates);
	grid->SetYCoordinates(coordinates);
	grid->SetZCoordinates(coordinates);

	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("DisplayField");
	vectors->SetNumberOfComponents(3);
	for (vtkIdType i = 0; i < grid->GetNumberOfPoints(); ++i)
	{
		double point[3];
		grid->GetPoint(i, point);
		vectors->InsertNextTuple3(point[0], point[1], point[2]);
	}
	grid->GetPointData()->SetVectors(vectors);
	vtkNew<vtkTransform> transform;
	transform->Scale(1000.0, 1000.0, 1000.0);
	vtkNew<vtkTransformFilter> field;
	field->SetInputData(grid);
	field->SetTransform(transform);

	vtkNew<vtkPoints> points;
	vtkNew<vtkCellArray> triangles;
	for (double z : {0.0, 8.0, 9.0})
	{
		const vtkIdType offset = points->InsertNextPoint(2.0, 2.0, z);
		points->InsertNextPoint(3.0, 2.0, z);
		points->InsertNextPoint(2.0, 3.0, z);
		const vtkIdType ids[] = {offset, offset + 1, offset + 2};
		triangles->InsertNextCell(3, ids);
	}
	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);

	EntityMeshCartesianData mesh;
	mesh.getMeshLinesX() = {0.0, 2.0, 4.0, 8.0};
	mesh.getMeshLinesY() = mesh.getMeshLinesX();
	mesh.getMeshLinesZ() = mesh.getMeshLinesX();

	const auto samples = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid, &mesh);
	ASSERT_EQ(samples->GetNumberOfPolys(), 2);
	auto* sampledVectors = samples->GetPointData()->GetVectors();
	ASSERT_NE(sampledVectors, nullptr);
	for (vtkIdType i = 0; i < samples->GetNumberOfPoints(); ++i)
	{
		double point[3];
		samples->GetPoint(i, point);
		ASSERT_TRUE(point[2] == 0.0 || point[2] == 8.0);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 0), point[0], 1e-8);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 1), point[1], 1e-8);
		EXPECT_NEAR(sampledVectors->GetComponent(i, 2), point[2] == 0.0 ? 1.0 : 6.0, 1e-8);
	}

	// The same dump ends before the outermost cell of this mesh.
	mesh.getMeshLinesZ().push_back(10.0);
	const auto cropped = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid, &mesh);
	ASSERT_EQ(cropped->GetNumberOfPolys(), 1);
	EXPECT_DOUBLE_EQ(cropped->GetBounds()[5], 0.0);

	// A different mesh with the same outer bounds cannot supply this dump.
	mesh.getMeshLinesZ() = {0.0, 2.0, 4.0, 6.0, 8.0};
	const auto mismatched = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid, &mesh);
	EXPECT_EQ(mismatched->GetNumberOfPolys(), 0);
}

class PortContourTest : public testing::TestWithParam<int> {};

INSTANTIATE_TEST_SUITE_P(ExtraBoundaryCells, PortContourTest, testing::Values(0, 1, 2, 3, 6));

TEST_P(PortContourTest, PortFacesAndWallsUseOnlyInteriorVectors)
{
	vtkNew<vtkDoubleArray> axis;
	for (double v : {0.5, 1.5, 2.5, 3.5}) axis->InsertNextValue(v);
	const bool fullWidth = (GetParam() & 4) != 0;
	vtkNew<vtkDoubleArray> x;
	x->DeepCopy(axis);
	if (fullWidth) x->InsertNextValue(4.5);
	vtkNew<vtkDoubleArray> y;
	if (GetParam() & 1) y->InsertNextValue(-0.5);
	for (double v : {0.5, 1.5, 2.5, 3.5}) y->InsertNextValue(v);
	if (GetParam() & 2) y->InsertNextValue(4.5);
	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(static_cast<int>(x->GetNumberOfTuples()), static_cast<int>(y->GetNumberOfTuples()), 4);
	grid->SetXCoordinates(x);
	grid->SetYCoordinates(y);
	grid->SetZCoordinates(axis);
	for (const char* name : {"SurfaceReal", "SurfaceImaginary"})
	{
		vtkNew<vtkDoubleArray> vectors;
		vectors->SetName(name);
		vectors->SetNumberOfComponents(3);
		for (vtkIdType i = 0; i < grid->GetNumberOfPoints(); ++i)
		{
			double p[3];
			grid->GetPoint(i, p);
			const bool interior = (fullWidth ? p[0] < 4. : p[0] > 1. && p[0] < 3.) && p[1] > 0. && p[1] < 4.;
			vectors->InsertNextTuple3(interior ? 2. : 0., 0., interior ? -3. : 0.);
		}
		grid->GetPointData()->AddArray(vectors);
	}
	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(grid);
	vtkNew<vtkCubeSource> cube;
	const double bounds[] = {fullWidth ? 0. : 1., fullWidth ? 4. : 3., 0., 4., 0., 4.};
	cube->SetBounds(bounds[0], bounds[1], 0., 4., 0., 4.);
	vtkNew<vtkTriangleFilter> triangles;
	triangles->SetInputConnection(cube->GetOutputPort());
	triangles->Update();
	EntityMeshCartesianData mesh;
	mesh.getMeshLinesX() = {0., 1., 2., 3., 4.};
	mesh.getMeshLinesY() = mesh.getMeshLinesX();
	mesh.getMeshLinesZ() = mesh.getMeshLinesX();
	auto samples = sampleSurfaceContour(*triangles->GetOutput(), field->GetOutputPort(), *grid, &mesh,
		SurfaceContourSampling::InsideBodyPointVectors);
	ASSERT_GT(samples->GetNumberOfPolys(), 0);
	EXPECT_DOUBLE_EQ(samples->GetBounds()[2], 0.);
	EXPECT_DOUBLE_EQ(samples->GetBounds()[3], 4.);
	// Side walls alone also reach both endpoints. Check the actual cap areas.
	for (int side = 0; side < 6; ++side)
	{
		const int dim = side / 2;
		const double plane = bounds[side];
		double area = 0.;
		for (vtkIdType i = 0; i < samples->GetNumberOfCells(); ++i)
		{
			auto* face = samples->GetCell(i);
			ASSERT_EQ(face->GetNumberOfPoints(), 3);
			double a[3], b[3], c[3];
			face->GetPoints()->GetPoint(0, a);
			face->GetPoints()->GetPoint(1, b);
			face->GetPoints()->GetPoint(2, c);
			if (a[dim] == plane && b[dim] == plane && c[dim] == plane)
				area += vtkTriangle::TriangleArea(a, b, c);
		}
		EXPECT_NEAR(area, (fullWidth || dim == 0) ? 16. : 8., 1.e-8) << side;
	}
	for (const char* name : {"SurfaceReal", "SurfaceImaginary"})
	{
		auto* data = samples->GetPointData()->GetArray(name);
		ASSERT_NE(data, nullptr);
		for (vtkIdType i = 0; i < samples->GetNumberOfPoints(); ++i)
		{
			EXPECT_NEAR(data->GetComponent(i, 0), 2., 1.e-10);
			EXPECT_NEAR(data->GetComponent(i, 2), -3., 1.e-10);
		}
	}
}

TEST(SurfaceContourSamplingTest, SamplesPreparedCellArraysTogetherInModelCoordinates)
{
	vtkNew<vtkDoubleArray> coordinates;
	for (double value : {0.0, 0.001, 0.002})
	{
		coordinates->InsertNextValue(value);
	}

	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(3, 3, 3);
	grid->SetXCoordinates(coordinates);
	grid->SetYCoordinates(coordinates);
	grid->SetZCoordinates(coordinates);

	for (int component = 0; component < 2; ++component)
	{
		vtkNew<vtkDoubleArray> field;
		field->SetName(component == 0 ? "Real" : "Imaginary");
		field->SetNumberOfComponents(3);
		for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i)
		{
			const double value = static_cast<double>(i) + 1.0;
			field->InsertNextTuple3(component == 0 ? value : 0.0, component == 1 ? value : 0.0, 0.0);
		}
		grid->GetCellData()->AddArray(field);
	}

	auto prepared = prepareSurfaceContourField(*grid, 1000.0, true);
	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(prepared);

	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0.0, 0.0, 1.0);
	points->InsertNextPoint(2.0, 0.0, 1.0);
	points->InsertNextPoint(0.0, 2.0, 1.0);
	vtkNew<vtkCellArray> triangles;
	const vtkIdType ids[] = {0, 1, 2};
	triangles->InsertNextCell(3, ids);
	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);

	const auto samples = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid);
	ASSERT_GT(samples->GetNumberOfPolys(), 0);
	auto* real = samples->GetPointData()->GetArray("Real");
	auto* imaginary = samples->GetPointData()->GetArray("Imaginary");
	ASSERT_NE(real, nullptr);
	ASSERT_NE(imaginary, nullptr);
	for (vtkIdType i = 0; i < samples->GetNumberOfPoints(); ++i)
	{
		EXPECT_GT(real->GetComponent(i, 0), 0.0);
		EXPECT_DOUBLE_EQ(real->GetComponent(i, 0), imaginary->GetComponent(i, 1));
	}
}

TEST(SurfaceContourSamplingTest, RefinementBudgetPreservesAreaOnBothSides)
{
	constexpr double height = 1e-5;
	vtkNew<vtkDoubleArray> horizontal;
	horizontal->InsertNextValue(0.0);
	horizontal->InsertNextValue(1.0);
	vtkNew<vtkDoubleArray> vertical;
	vertical->InsertNextValue(0.0);
	vertical->InsertNextValue(height);
	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(2, 2, 2);
	grid->SetXCoordinates(horizontal);
	grid->SetYCoordinates(horizontal);
	grid->SetZCoordinates(vertical);

	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(grid);

	vtkNew<vtkPoints> points;
	points->SetDataTypeToDouble();
	vtkNew<vtkCellArray> triangles;
	for (double z : {0.0, height})
	{
		const vtkIdType offset = points->InsertNextPoint(0.0, 0.0, z);
		points->InsertNextPoint(1.0, 0.0, z);
		points->InsertNextPoint(0.0, 1.0, z);
		const vtkIdType ids[] = {offset, offset + 1, offset + 2};
		triangles->InsertNextCell(3, ids);
	}
	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);

	const auto samples = sampleSurfaceContour(*surface, field->GetOutputPort(), *grid);
	ASSERT_GT(samples->GetNumberOfPolys(), 125000);
	EXPECT_LE(samples->GetNumberOfPolys(), 500000);

	double area[2] = {};
	vtkIdType count;
	const vtkIdType* ids;
	auto* polygons = samples->GetPolys();
	for (polygons->InitTraversal(); polygons->GetNextCell(count, ids);)
	{
		ASSERT_EQ(count, 3);
		double p0[3], p1[3], p2[3];
		samples->GetPoint(ids[0], p0);
		samples->GetPoint(ids[1], p1);
		samples->GetPoint(ids[2], p2);
		area[p0[2] == 0.0 ? 0 : 1] += vtkTriangle::TriangleArea(p0, p1, p2);
	}
	EXPECT_NEAR(area[0], 0.5, 1e-10);
	EXPECT_NEAR(area[1], 0.5, 1e-10);
}

namespace {

class SurfaceContourRenderer : public VtkDriverWithScaling
{
public:
	std::string buildSceneNode(DataSourceManagerItem*, std::string&) override { return {}; }

	void draw(vtkAlgorithmOutput* input, osg::Switch& parent, double range[2], bool isolines = true)
	{
		scalarRange = range;
		const double isolineColor[3] = {};
		AddSurfaceContourNode(input, &parent, isolines, isolineColor);
	}
};

} // namespace

TEST(SurfaceContourTextureTest, PreservesIndexedMeshAndDiscreteBandsInScene)
{
	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0., 0., 0.);
	points->InsertNextPoint(1., 0., 0.);
	points->InsertNextPoint(1., 1., 0.);
	points->InsertNextPoint(0., 1., 0.);
	vtkNew<vtkCellArray> triangles;
	const vtkIdType ids[] = {0, 1, 2, 0, 2, 3};
	triangles->InsertNextCell(3, ids);
	triangles->InsertNextCell(3, ids + 3);
	vtkNew<vtkDoubleArray> scalars;
	vtkNew<vtkFloatArray> normals;
	normals->SetNumberOfComponents(3);
	for (vtkIdType i = 0; i < 4; ++i)
	{
		scalars->InsertNextValue(points->GetPoint(i)[0]);
		normals->InsertNextTuple3(0., 0., 1.);
	}
	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);
	surface->GetPointData()->SetScalars(scalars);
	surface->GetPointData()->SetNormals(normals);
	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(surface);

	EntityVisVtkScalarVolume result;
	result.createProperties();
	SurfaceContourRenderer renderer;
	renderer.setProperties(&result);
	osg::ref_ptr<osg::Switch> parent = new osg::Switch;
	double range[] = {0., 1.};
	renderer.draw(field->GetOutputPort(), *parent, range, false);

	auto* writer = osgDB::Registry::instance()->getReaderWriterForExtension("osgb");
	ASSERT_NE(writer, nullptr);
	std::stringstream buffer;
	osg::ref_ptr<osgDB::Options> options = new osgDB::Options("Compressor=zlib");
	ASSERT_TRUE(writer->writeNode(*parent, buffer, options).success());
	auto scene = writer->readNode(buffer);
	ASSERT_TRUE(scene.validNode());
	auto* root = scene.getNode()->asGroup();
	ASSERT_NE(root, nullptr);
	ASSERT_EQ(root->getNumChildren(), 1);
	auto* geode = root->getChild(0)->asGeode();
	ASSERT_NE(geode, nullptr);
	ASSERT_EQ(geode->getNumDrawables(), 1);
	auto* geometry = geode->getDrawable(0)->asGeometry();
	ASSERT_NE(geometry, nullptr);
	ASSERT_EQ(geometry->getNumPrimitiveSets(), 1);
	auto* mesh = geometry->getPrimitiveSet(0);
	ASSERT_EQ(mesh->getNumIndices(), 6);
	for (unsigned int i = 0; i < 6; ++i)
	{
		EXPECT_EQ(mesh->index(i), ids[i]);
	}
	ASSERT_EQ(geometry->getVertexArray()->getNumElements(), 4);
	auto* coordinates = dynamic_cast<osg::Vec2Array*>(geometry->getTexCoordArray(0));
	ASSERT_NE(coordinates, nullptr);
	ASSERT_EQ(coordinates->size(), 4);
	auto* texture = dynamic_cast<osg::Texture2D*>(geometry->getOrCreateStateSet()->getTextureAttribute(0, osg::StateAttribute::TEXTURE));
	ASSERT_NE(texture, nullptr);
	EXPECT_EQ(texture->getFilter(osg::Texture::MAG_FILTER), osg::Texture::NEAREST);
	EXPECT_EQ(texture->getFilter(osg::Texture::MIN_FILTER), osg::Texture::NEAREST);
	auto* image = texture->getImage();
	ASSERT_NE(image, nullptr);
	ASSERT_NE(image->data(), nullptr);
	const int last = static_cast<int>((*coordinates)[1].x() * image->s());
	ASSERT_GT(last, 0);
	ASSERT_LT(last, image->s());
	EXPECT_EQ((*coordinates)[0].x(), 0.f);
	EXPECT_GT(image->data(0)[2], image->data(0)[0]);
	EXPECT_GT(image->data(last)[0], image->data(last)[2]);
}

class SurfaceContourRenderingTest : public testing::TestWithParam<bool>
{
};

TEST_P(SurfaceContourRenderingTest, KeepsOppositeFacesAndUsesOneColorPerTriangle)
{
	vtkNew<vtkPoints> points;
	vtkNew<vtkCellArray> triangles;
	for (double z : {0.0, 1.0})
	{
		const vtkIdType offset = points->InsertNextPoint(0.0, 0.0, z);
		points->InsertNextPoint(1.0, 0.0, z);
		points->InsertNextPoint(0.0, 1.0, z);
		const vtkIdType ids[] = {offset, offset + (z == 0.0 ? 2 : 1), offset + (z == 0.0 ? 1 : 2)};
		triangles->InsertNextCell(3, ids);
	}
	vtkNew<vtkDoubleArray> scalars;
	const bool varyingField = GetParam();
	for (vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i)
	{
		scalars->InsertNextValue(varyingField ? points->GetPoint(i)[0] : 0.0);
	}
	vtkNew<vtkPolyData> surface;
	surface->SetPoints(points);
	surface->SetPolys(triangles);
	surface->GetPointData()->SetScalars(scalars);
	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(surface);

	EntityVisVtkScalarVolume result;
	result.createProperties();
	SurfaceContourRenderer renderer;
	renderer.setProperties(&result);

	osg::ref_ptr<osg::Switch> parent = new osg::Switch;
	double range[] = {0.0, varyingField ? 1.0 : 0.0};
	renderer.draw(field->GetOutputPort(), *parent, range);

	ASSERT_EQ(parent->getNumChildren(), varyingField ? 2 : 1);
	if (varyingField)
	{
		auto* lines = dynamic_cast<osg::Geode*>(parent->getChild(1));
		ASSERT_NE(lines, nullptr);
		ASSERT_EQ(lines->getNumDrawables(), 1);
		auto* lineGeometry = lines->getDrawable(0)->asGeometry();
		ASSERT_NE(lineGeometry, nullptr);
		ASSERT_EQ(lineGeometry->getNumPrimitiveSets(), 1);
		EXPECT_EQ(lineGeometry->getPrimitiveSet(0)->getMode(), osg::PrimitiveSet::LINES);
		EXPECT_GT(lineGeometry->getPrimitiveSet(0)->getNumIndices(), 2);
	}

	auto* geode = dynamic_cast<osg::Geode*>(parent->getChild(0));
	ASSERT_NE(geode, nullptr);
	const auto* state = geode->getStateSet();
	EXPECT_EQ(state->getMode(GL_CULL_FACE) & osg::StateAttribute::ON, 0);
	EXPECT_NE(state->getMode(GL_LIGHTING) & osg::StateAttribute::ON, 0);
	const auto* lightModel = dynamic_cast<const osg::LightModel*>(state->getAttribute(osg::StateAttribute::LIGHTMODEL));
	ASSERT_NE(lightModel, nullptr);
	EXPECT_TRUE(lightModel->getTwoSided());
	const auto* material = dynamic_cast<const osg::Material*>(state->getAttribute(osg::StateAttribute::MATERIAL));
	ASSERT_NE(material, nullptr);
	EXPECT_EQ(material->getColorMode(), osg::Material::AMBIENT_AND_DIFFUSE);
	auto* geometry = geode->getDrawable(0)->asGeometry();
	ASSERT_NE(geometry, nullptr);
	ASSERT_EQ(geometry->getNumPrimitiveSets(), 1);
	EXPECT_EQ(geometry->getPrimitiveSet(0)->getMode(), osg::PrimitiveSet::TRIANGLES);
	const auto* vertices = dynamic_cast<const osg::Vec3Array*>(geometry->getVertexArray());
	const auto* colors = dynamic_cast<const osg::Vec4ubArray*>(geometry->getColorArray());
	ASSERT_NE(vertices, nullptr);
	ASSERT_NE(colors, nullptr);
	ASSERT_EQ(vertices->size(), colors->size());
	const auto* normals = dynamic_cast<const osg::Vec3Array*>(geometry->getNormalArray());
	ASSERT_NE(normals, nullptr);
	ASSERT_EQ(vertices->size(), normals->size());
	ASSERT_GE(vertices->size(), 6);
	ASSERT_EQ(vertices->size() % 3, 0);

	double area[2] = {};
	bool hasMultipleColors = false;
	for (size_t i = 0; i < vertices->size(); i += 3)
	{
		const auto& a = (*vertices)[i];
		const auto& b = (*vertices)[i + 1];
		const auto& c = (*vertices)[i + 2];
		area[a.z() == 0.0f ? 0 : 1] += ((b - a) ^ (c - a)).length() * 0.5;
		const osg::Vec3 expectedNormal(0.0f, 0.0f, a.z() == 0.0f ? -1.0f : 1.0f);
		EXPECT_EQ((*normals)[i], expectedNormal);
		EXPECT_EQ((*normals)[i + 1], expectedNormal);
		EXPECT_EQ((*normals)[i + 2], expectedNormal);
		EXPECT_EQ((*colors)[i], (*colors)[i + 1]);
		EXPECT_EQ((*colors)[i], (*colors)[i + 2]);
		hasMultipleColors |= (*colors)[i] != colors->front();
	}
	EXPECT_EQ(hasMultipleColors, varyingField);
	EXPECT_NEAR(area[0], 0.5, 1e-6);
	EXPECT_NEAR(area[1], 0.5, 1e-6);
}

INSTANTIATE_TEST_SUITE_P(FieldVariation, SurfaceContourRenderingTest, testing::Bool());

TEST(TetrahedralContourTest, ExtractsOnlyExteriorTrianglesAndPreservesPointFields)
{
	DataSourceUnstructuredMesh source;
	auto* grid = source.GetVtkGrid();

	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0.0, 0.0, 0.0);
	points->InsertNextPoint(1.0, 0.0, 0.0);
	points->InsertNextPoint(0.0, 1.0, 0.0);
	points->InsertNextPoint(0.0, 0.0, 1.0);
	points->InsertNextPoint(0.0, 0.0, -1.0);
	grid->SetPoints(points);
	const vtkIdType upper[] = {0, 1, 2, 3};
	const vtkIdType lower[] = {0, 2, 1, 4};
	const vtkIdType shared[] = {0, 1, 2};
	grid->InsertNextCell(VTK_TETRA, 4, upper);
	grid->InsertNextCell(VTK_TETRA, 4, lower);
	grid->InsertNextCell(VTK_TRIANGLE, 3, shared);

	vtkNew<vtkDoubleArray> scalars;
	scalars->SetName("Scalar");
	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("Vector");
	vectors->SetNumberOfComponents(3);
	for (vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i)
	{
		double point[3];
		points->GetPoint(i, point);
		scalars->InsertNextValue(point[2]);
		vectors->InsertNextTuple(point);
	}
	grid->GetPointData()->SetScalars(scalars);
	grid->GetPointData()->SetVectors(vectors);

	auto* surface = source.GetContourSurface();
	ASSERT_NE(surface, nullptr);
	EXPECT_EQ(surface, source.GetContourSurface());
	ASSERT_NE(surface->GetPointData()->GetNormals(), nullptr);
	ASSERT_EQ(surface->GetNumberOfPolys(), 6);

	vtkIdType count;
	const vtkIdType* ids;
	auto* triangles = surface->GetPolys();
	for (triangles->InitTraversal(); triangles->GetNextCell(count, ids);)
	{
		ASSERT_EQ(count, 3);
		EXPECT_TRUE(surface->GetPoint(ids[0])[2] != 0.0 || surface->GetPoint(ids[1])[2] != 0.0 || surface->GetPoint(ids[2])[2] != 0.0);
	}

	auto* surfaceScalars = surface->GetPointData()->GetScalars();
	auto* surfaceVectors = surface->GetPointData()->GetVectors();
	ASSERT_NE(surfaceScalars, nullptr);
	ASSERT_NE(surfaceVectors, nullptr);
	for (vtkIdType i = 0; i < surface->GetNumberOfPoints(); ++i)
	{
		double point[3];
		surface->GetPoint(i, point);
		EXPECT_DOUBLE_EQ(point[2], surfaceScalars->GetComponent(i, 0));
		for (int axis = 0; axis < 3; ++axis)
		{
			EXPECT_DOUBLE_EQ(point[axis], surfaceVectors->GetComponent(i, axis));
		}
	}

	vtkNew<vtkCubeSource> body;
	body->SetBounds(-0.1, 1.1, -0.1, 1.1, 0.0, 1.1);
	body->Update();
	const auto selected = buildTetrahedralContourSurface(*grid, false, body->GetOutput());
	ASSERT_NE(selected.GetPointer(), nullptr);
	ASSERT_EQ(selected->GetNumberOfPolys(), 4);
	EXPECT_DOUBLE_EQ(selected->GetBounds()[4], 0.0);
	EXPECT_DOUBLE_EQ(selected->GetBounds()[5], 1.0);

	PropertiesVisUnstructuredScalar scalarProperties;
	EntityVisUnstructuredScalarVolume scalarResult;
	scalarResult.setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
	scalarResult.createProperties();
	auto* scalarMode = dynamic_cast<EntityPropertiesSelection*>(scalarResult.getProperties().getProperty(scalarProperties.GetNameVisType()));
	ASSERT_NE(scalarMode, nullptr);
	ASSERT_FALSE(scalarMode->getOptions().empty());
	EXPECT_EQ(scalarMode->getOptions().front().first, scalarProperties.GetValueContour3D());
	EXPECT_EQ(scalarMode->getValue(), scalarProperties.GetValueContour3D());
	scalarMode->setValue(scalarProperties.GetValueContour3D());
	scalarResult.updatePropertyVisibilities();

	VtkDriverUnstructuredScalarVolume scalarDriver;
	scalarDriver.setProperties(&scalarResult);
	std::string scalarRamp;
	EXPECT_FALSE(scalarDriver.buildSceneNode(&source, scalarRamp).empty());
	EXPECT_FALSE(scalarRamp.empty());

	PropertiesVisUnstructuredVector vectorProperties;
	EntityVisUnstructuredVectorVolume vectorResult;
	vectorResult.setResultType(EntityResultBase::UNSTRUCTURED_VECTOR);
	vectorResult.createProperties();
	auto* vectorMode = dynamic_cast<EntityPropertiesSelection*>(vectorResult.getProperties().getProperty(vectorProperties.GetNameVisType()));
	ASSERT_NE(vectorMode, nullptr);
	ASSERT_FALSE(vectorMode->getOptions().empty());
	EXPECT_EQ(vectorMode->getOptions().front().first, vectorProperties.GetValueContour3D());
	EXPECT_EQ(vectorMode->getValue(), vectorProperties.GetValueContour3D());
	vectorMode->setValue(vectorProperties.GetValueContour3D());
	auto* component = dynamic_cast<EntityPropertiesSelection*>(vectorResult.getProperties().getProperty(vectorProperties.GetNameVisComponent()));
	ASSERT_NE(component, nullptr);
	component->setValue(vectorProperties.GetValueComponentZ());
	vectorResult.updatePropertyVisibilities();

	VtkDriverUnstructuredVectorVolume vectorDriver;
	vectorDriver.setProperties(&vectorResult);
	std::string vectorRamp;
	EXPECT_FALSE(vectorDriver.buildSceneNode(&source, vectorRamp).empty());
	EXPECT_FALSE(vectorRamp.empty());
}

TEST(TetrahedralContourTest, RendersGetDPTemperatureResult)
{
	const double x[] = {0, 1, 0, 0, 0};
	const double y[] = {0, 0, 1, 0, 0};
	const double z[] = {0, 0, 0, 1, -1};
	const int connectivity[] = {4, 0, 1, 2, 3, 10, 4, 0, 2, 1, 4, 10};

	const auto makeData = [](const auto& data)
	{
		auto* binary = new EntityBinaryData;
		binary->setData(reinterpret_cast<const char*>(data), sizeof(data));
		return binary;
	};
	auto* xData = makeData(x);
	auto* yData = makeData(y);
	auto* zData = makeData(z);
	auto* cells = makeData(connectivity);
	auto* mesh = new EntityResultUnstructuredMesh;
	mesh->setMeshData(5, 2, 12, xData, yData, zData, cells);

	const float temperatures[] = {293.15f, 293.15f, 293.15f, 293.15f, 293.15003f};
	auto* scalar = makeData(temperatures);
	EntityBinaryData* none = nullptr;
	auto* values = new EntityResultUnstructuredMeshData;
	values->setData(5, 2, scalar, none, none, none);
	DataSourceUnstructuredMesh source;
	ASSERT_TRUE(source.loadData(static_cast<EntityBase*>(values), mesh));
	auto* surface = source.GetContourSurface();
	ASSERT_NE(surface, nullptr);
	ASSERT_EQ(surface->GetNumberOfPolys(), 6);

	EntityVisUnstructuredScalarVolume result;
	result.setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
	result.createProperties();
	result.setGlobalRange(293.15, 293.15003);
	PropertiesVisUnstructuredScalar properties;
	auto* mode = dynamic_cast<EntityPropertiesSelection*>(result.getProperties().getProperty(properties.GetNameVisType()));
	ASSERT_NE(mode, nullptr);
	mode->setValue(properties.GetValueContour3D());
	result.updatePropertyVisibilities();

	VtkDriverUnstructuredScalarVolume driver;
	driver.setProperties(&result);
	std::string ramp;
	EXPECT_FALSE(driver.buildSceneNode(&source, ramp).empty());
	EXPECT_FALSE(ramp.empty());
}

TEST(TetrahedralContourTest, ClosesContactsWithoutAveragingZeroIntoExteriorField)
{
	// Three faces share a vertex inside a PEC contact, absent from the result grid.
	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0., 0., 0.);
	points->InsertNextPoint(1., 0., 0.);
	points->InsertNextPoint(0., 1., 0.);
	points->InsertNextPoint(0., 0., -1.);
	vtkNew<vtkUnstructuredGrid> grid;
	grid->SetPoints(points);
	grid->Allocate(1);
	const vtkIdType tet[] = {0, 1, 2, 3};
	grid->InsertNextCell(VTK_TETRA, 4, tet);
	vtkNew<vtkDoubleArray> potential;
	for (double v : {0., 0., 0., 10.}) potential->InsertNextValue(v);
	grid->GetPointData()->SetScalars(potential);

	vtkNew<vtkPolyData> body;
	vtkNew<vtkPoints> corners;
	vtkNew<vtkCellArray> triangles;
	body->SetPoints(corners);
	body->SetPolys(triangles);
	EntityMeshTetNodes nodes;
	nodes.setNumberOfNodes(4);
	nodes.setNodeCoordX(1, 1.);
	nodes.setNodeCoordY(2, 1.);
	nodes.setNodeCoordZ(3, 1.);
	const int faces[][3] = {{0, 2, 1}, {0, 1, 3}, {1, 2, 3}, {2, 0, 3}};
	for (const auto& face : faces)
	{
		EntityMeshTetTriangle triangle;
		triangle.setNumberOfNodes(3);
		for (int i = 0; i < 3; ++i) triangle.setNode(i, face[i]);
		appendGetDPFace(*body, triangle, nodes, false);
	}
	EXPECT_EQ(sampleGetDPSurface(*grid, *body)->GetNumberOfPolys(), 1);
	vtkNew<vtkDoubleArray> value;
	value->SetName("Electrostatic Potential");
	value->InsertNextValue(0.);
	body->GetFieldData()->AddArray(value);
	auto surface = sampleGetDPSurface(*grid, *body);
	ASSERT_EQ(surface->GetNumberOfPolys(), 4);
	EXPECT_EQ(surface->GetNumberOfPoints(), 4);
	EXPECT_TRUE(vtkSelectEnclosedPoints::IsSurfaceClosed(surface));
	EXPECT_EQ(surface->GetScalarRange()[0], 0.);
	EXPECT_EQ(surface->GetScalarRange()[1], 0.);

	grid->GetPointData()->SetScalars(nullptr);
	vtkNew<vtkDoubleArray> field;
	field->SetNumberOfComponents(3);
	field->InsertNextTuple3(0., 0., 10.);
	grid->GetCellData()->SetVectors(field);
	surface = sampleGetDPSurface(*grid, *body);
	EXPECT_EQ(surface->GetNumberOfPolys(), 1);
	ASSERT_NE(surface->GetPointData()->GetVectors(), nullptr);
	EXPECT_EQ(surface->GetPointData()->GetVectors()->GetComponent(0, 2), 10.);

	vtkNew<vtkUnsignedCharArray> contacts;
	contacts->SetName("ConductorContact");
	for (int i = 0; i < 4; ++i) contacts->InsertNextValue(i != 0);
	body->GetCellData()->AddArray(contacts);
	surface = sampleGetDPSurface(*grid, *body);
	ASSERT_EQ(surface->GetNumberOfPolys(), 4);
	for (int i = 0; i < 4; ++i)
	{
		auto* cell = surface->GetCell(i);
		for (int j = 0; j < 3; ++j)
		{
			const auto id = cell->GetPointId(j);
			EXPECT_EQ(surface->GetPointData()->GetVectors()->GetComponent(id, 2), i == 0 ? 10. : 0.);
		}
	}
	vtkNew<vtkCleanPolyData> clean;
	clean->SetInputData(surface);
	clean->Update();
	EXPECT_TRUE(vtkSelectEnclosedPoints::IsSurfaceClosed(clean->GetOutput()));
}

TEST(TetrahedralContourTest, SamplesPECFromAdjacentCellsAndSkipsContacts)
{
	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0., 0., 0.);
	points->InsertNextPoint(1., 0., 0.);
	points->InsertNextPoint(0., 1., 0.);
	points->InsertNextPoint(0., 0., 1.);
	points->InsertNextPoint(0., 0., -1.);
	vtkNew<vtkUnstructuredGrid> grid;
	grid->SetPoints(points);
	grid->Allocate(2);
	const vtkIdType upper[] = {0, 1, 2, 3};
	const vtkIdType lower[] = {0, 2, 1, 4};
	grid->InsertNextCell(VTK_TETRA, 4, upper);
	grid->InsertNextCell(VTK_TETRA, 4, lower);

	vtkNew<vtkDoubleArray> potential;
	for (double v : {110000., 110000., 0., 110000., 0.}) potential->InsertNextValue(v);
	grid->GetPointData()->SetScalars(potential);
	vtkNew<vtkFloatArray> field;
	field->SetNumberOfComponents(3);
	field->InsertNextTuple3(1., 2., 3.);
	field->InsertNextTuple3(4., 5., 6.);
	grid->GetCellData()->SetVectors(field);

	vtkNew<vtkPolyData> body;
	body->SetPoints(points);
	vtkNew<vtkCellArray> triangles;
	body->SetPolys(triangles);
	const vtkIdType contact[] = {1, 3, 4};
	triangles->InsertNextCell(3, contact);
	EXPECT_EQ(sampleGetDPSurface(*grid, *body)->GetNumberOfPolys(), 0);

	const vtkIdType boundary[] = {0, 1, 3};
	triangles->InsertNextCell(3, boundary);
	auto surface = sampleGetDPSurface(*grid, *body);
	ASSERT_EQ(surface->GetNumberOfPolys(), 1);
	ASSERT_EQ(surface->GetNumberOfPoints(), 3);
	for (int i = 0; i < 3; ++i)
	{
		EXPECT_EQ(surface->GetPointData()->GetScalars()->GetTuple1(i), 110000.);
		for (int axis = 0; axis < 3; ++axis)
			EXPECT_EQ(surface->GetPointData()->GetVectors()->GetComponent(i, axis), axis + 1.);
	}

	// The same interface belongs to both bodies, with opposite outward normals.
	for (bool reverse : {false, true})
	{
		triangles->Reset();
		const vtkIdType interfaceIds[] = {0, reverse ? 2 : 1, reverse ? 1 : 2};
		triangles->InsertNextCell(3, interfaceIds);
		surface = sampleGetDPSurface(*grid, *body);
		ASSERT_EQ(surface->GetNumberOfPolys(), 1);
		EXPECT_EQ(surface->GetPointData()->GetVectors()->GetComponent(0, 0), reverse ? 1. : 4.);
	}
}

TEST(TetrahedralContourTest, SubdividesCurvedFacesAtGetDPOutputDepth)
{
	EntityMeshTetNodes nodes;
	nodes.setNumberOfNodes(10);
	nodes.setNodeCoordX(1, 1.);
	nodes.setNodeCoordY(2, 1.);
	for (int count : {3, 6, 10})
	{
		EntityMeshTetTriangle triangle;
		triangle.setNumberOfNodes(count);
		for (int i = 0; i < count; ++i) triangle.setNode(i, i);
		nodes.setNodeCoordZ(3, 1.);
		nodes.setNodeCoordZ(4, 1.);
		vtkNew<vtkPolyData> body;
		vtkNew<vtkPoints> points;
		vtkNew<vtkCellArray> polys;
		body->SetPoints(points);
		body->SetPolys(polys);
		appendGetDPFace(*body, triangle, nodes, false);
		EXPECT_EQ(body->GetNumberOfPolys(), count == 3 ? 1 : count == 6 ? 4 : 16);
		// Halfway along edge 01, the quadratic midpoint or both cubic edge nodes contribute.
		const auto midpoint = count == 3 ? 0 : count == 6 ? 3 : 9;
		EXPECT_EQ(points->GetPoint(midpoint)[2], count == 3 ? 0. : count == 6 ? 1. : 1.125);
	}
}

TEST(TetrahedralContourTest, GeometryOmitsOnlyTheBackgroundBranchOfTheSelectedMesh)
{
	const std::string mesh = "Meshes/Tet 1/Mesh";
	std::list<ot::EntityInformation> children;
	auto add = [&](ot::UID id, const std::string& name)
	{
		auto& item = children.emplace_back();
		item.setEntityType("EntityMeshTetItem");
		item.setEntityName(name);
		item.setEntityID(id);
		item.setEntityVersion(id + 10);
	};
	add(1, mesh + "/Parts/Insulator");
	add(2, mesh + "/BackgroundPlate");
	add(3, "Meshes/Tet 2/Mesh/Part");
	TetMeshSnapshot withoutBackground;
	EXPECT_FALSE(collectGetDPGeometryItems(mesh, children, withoutBackground));

	add(4, mesh + "/Background");
	add(5, mesh + "/Background/Sphere");
	TetMeshSnapshot geometry;
	ASSERT_TRUE(collectGetDPGeometryItems(mesh, children, geometry));
	ASSERT_EQ(geometry.itemsByBody.size(), 2);
	EXPECT_EQ(geometry.itemsByBody.at(1), ot::UIDVersionPair(1, 11));
	EXPECT_EQ(geometry.itemsByBody.at(2), ot::UIDVersionPair(2, 12));
}

TEST(TetrahedralContourTest, ReloadsOriginalPotentialAndFieldBoundaryAfterRemeshing)
{
	// Start with an older volume document containing only the result connectivity.
	class LegacyMesh : public EntityResultUnstructuredMesh
	{
	public:
		using EntityBase::serialiseAsMongoDocument;
		void addStorageData(bsoncxx::builder::basic::document& storage) override
		{
			using bsoncxx::builder::basic::kvp;
			storage.append(kvp("numberPoints", 4LL), kvp("numberCells", 1LL), kvp("sizeCellData", 6LL));
			for (const std::string prefix : {"xCoordData", "yCoordData", "zCoordData", "cellData"})
				storage.append(kvp(prefix + "ID", 80LL), kvp(prefix + "Version", 81LL));
		}
	};
	class StoredMesh : public EntityResultUnstructuredMesh
	{
	public:
		using EntityBase::serialiseAsMongoDocument;
	};
	std::map<ot::UID, EntityBase*> entities;
	StoredMesh original;
	const auto legacy = LegacyMesh().serialiseAsMongoDocument();
	original.restoreFromDataBase(nullptr, nullptr, nullptr, legacy.view(), entities);
	EXPECT_EQ(original.getTetMeshSnapshot().mesh, ot::invalidUIDVersion);

	TetMeshSnapshot mesh;
	mesh.mesh = {10, 20};
	mesh.nodes = {11, 21};
	mesh.faces = {12, 22};
	mesh.itemsByBody = {{42, {13, 23}}, {43, {15, 25}}};
	mesh.pecContactFaces = std::set<int>{7, 9};
	original.setTetMeshSnapshot(mesh);
	const auto saved = original.serialiseAsMongoDocument();

	// The same body now has a replacement mesh item and new coordinates.
	mesh.mesh.second = 30;
	mesh.nodes.second = 31;
	mesh.faces.second = 32;
	mesh.itemsByBody[42] = {99, 33};
	mesh.pecContactFaces = std::set<int>{};
	EntityResultUnstructuredMesh restored;
	restored.restoreFromDataBase(nullptr, nullptr, nullptr, saved.view(), entities);
	const auto& snapshot = restored.getTetMeshSnapshot();
	EXPECT_EQ(snapshot.mesh, ot::UIDVersionPair(10, 20));
	EXPECT_EQ(snapshot.itemsByBody.at(43), ot::UIDVersionPair(15, 25));
	ASSERT_TRUE(snapshot.pecContactFaces.has_value());
	EXPECT_EQ(*snapshot.pecContactFaces, (std::set<int>{7, 9}));

	class FaceIndex : public EntityMeshTetFaceData
	{
	public:
		using EntityBase::serialiseAsMongoDocument;
		void addStorageData(bsoncxx::builder::basic::document& storage) override
		{
			using namespace bsoncxx::builder::basic;
			storage.append(kvp("MeshFacesIndex", make_array(7)), kvp("MeshFacesID", make_array(14LL)),
				kvp("MeshFacesVersion", make_array(24LL)));
		}
	};
	const ot::UIDVersionPairList expected = {{13, 23}, {11, 21}, {12, 22}, {14, 24}};
	ot::UIDVersionPairList reads, prefetched;
	auto read = [&](ot::UIDVersionPair ref) -> std::unique_ptr<EntityBase> {
		reads.push_back(ref);
		if (ref == ot::UIDVersionPair(13, 23) || ref == ot::UIDVersionPair(15, 25))
		{
			auto item = std::make_unique<EntityMeshTetItem>();
			EntityPropertiesDouble::createProperty("Solver", "Electrostatic Potential", 110000., "GetDP", item->getProperties());
			item->setNumberFaces(1);
			item->setFace(0, ref.first == 13 ? 7 : -7);
			return item;
		}
		if (ref == ot::UIDVersionPair(11, 21))
		{
			auto nodes = std::make_unique<EntityMeshTetNodes>();
			nodes->setNumberOfNodes(3);
			nodes->setNodeCoordX(1, 1.);
			nodes->setNodeCoordY(2, 1.);
			return nodes;
		}
		if (ref == ot::UIDVersionPair(12, 22))
		{
			auto index = std::make_unique<EntityMeshTetFaceData>();
			const auto doc = FaceIndex().serialiseAsMongoDocument();
			std::map<ot::UID, EntityBase*> map;
			index->restoreFromDataBase(nullptr, nullptr, nullptr, doc.view(), map);
			return index;
		}
		if (ref == ot::UIDVersionPair(14, 24))
		{
			auto face = std::make_unique<EntityMeshTetFace>();
			face->setNumberTriangles(1);
			auto& triangle = face->getTriangle(0);
			triangle.setNumberOfNodes(3);
			for (int i = 0; i < 3; ++i) triangle.setNode(i, i);
			return face;
		}
		return nullptr;
	};
	auto prefetch = [&](const ot::UIDVersionPairList& refs) {
		prefetched.insert(prefetched.end(), refs.begin(), refs.end());
	};
	EXPECT_EQ(loadGetDPBody(snapshot, 44, read, prefetch), nullptr);
	auto body = loadGetDPBody(snapshot, 42, read, prefetch);
	ASSERT_NE(body, nullptr);
	ASSERT_NE(body->GetFieldData()->GetArray("Electrostatic Potential"), nullptr);
	EXPECT_EQ(body->GetFieldData()->GetArray("Electrostatic Potential")->GetTuple1(0), 110000.);
	EXPECT_EQ(reads, expected);
	EXPECT_EQ(prefetched, expected);
	auto* contacts = body->GetCellData()->GetArray("ConductorContact");
	ASSERT_NE(contacts, nullptr);
	EXPECT_EQ(contacts->GetTuple1(0), 1.);
	reads.clear();
	prefetched.clear();
	auto shared = loadGetDPBody(snapshot, 43, read, prefetch, {snapshot.itemsByBody.at(42)});
	ASSERT_NE(shared, nullptr);
	ASSERT_NE(shared->GetCellData()->GetArray("ConductorContact"), nullptr);
	EXPECT_EQ(shared->GetCellData()->GetArray("ConductorContact")->GetTuple1(0), 1.);
	const ot::UIDVersionPairList otherExpected = {{15, 25}, {11, 21}, {12, 22}, {14, 24}};
	EXPECT_EQ(reads, otherExpected);
	EXPECT_EQ(prefetched, otherExpected);
	EXPECT_EQ(loadGetDPBody(mesh, 42, read, prefetch), nullptr);

	// An explicitly empty array must not trigger the legacy scan.
	auto empty = snapshot;
	empty.pecContactFaces.emplace();
	original.setTetMeshSnapshot(empty);
	const auto noContacts = original.serialiseAsMongoDocument();
	EntityResultUnstructuredMesh noContactsRestored;
	noContactsRestored.restoreFromDataBase(nullptr, nullptr, nullptr, noContacts.view(), entities);
	reads.clear();
	prefetched.clear();
	auto isolated = loadGetDPBody(noContactsRestored.getTetMeshSnapshot(), 42, read, prefetch, {snapshot.itemsByBody.at(43)});
	ASSERT_NE(isolated, nullptr);
	EXPECT_EQ(isolated->GetCellData()->GetArray("ConductorContact"), nullptr);
	EXPECT_EQ(reads, expected);
	EXPECT_EQ(prefetched, expected);

	vtkNew<vtkPoints> points;
	points->InsertNextPoint(0., 0., 0.);
	points->InsertNextPoint(1., 0., 0.);
	points->InsertNextPoint(0., 1., 0.);
	points->InsertNextPoint(0., 0., 1.);
	vtkNew<vtkUnstructuredGrid> grid;
	grid->SetPoints(points);
	grid->Allocate(1);
	const vtkIdType tet[] = {0, 1, 2, 3};
	grid->InsertNextCell(VTK_TETRA, 4, tet);
	vtkNew<vtkDoubleArray> potential;
	for (double v : {110000., 110000., 110000., 0.}) potential->InsertNextValue(v);
	grid->GetPointData()->SetScalars(potential);
	vtkNew<vtkDoubleArray> field;
	field->SetNumberOfComponents(3);
	field->InsertNextTuple3(3., 4., 5.);
	grid->GetCellData()->SetVectors(field);
	// Geometry uses both original items. Face 9 is internal and must not
	// be fetched. Only exterior face 7 is in the stored face index.
	auto readAssembly = [&](ot::UIDVersionPair ref) -> std::unique_ptr<EntityBase> {
		auto entity = read(ref);
		if (auto* item = dynamic_cast<EntityMeshTetItem*>(entity.get()))
		{
			item->setNumberFaces(ref.first == 13 ? 2 : 1);
			item->setFace(0, ref.first == 13 ? 9 : -9);
			if (ref.first == 13) item->setFace(1, 7);
		}
		return entity;
	};
	auto assembly = loadGetDPBody(snapshot, ot::invalidUID, readAssembly, prefetch);
	ASSERT_NE(assembly, nullptr);
	EXPECT_EQ(assembly->GetNumberOfPolys(), 1);
	EXPECT_EQ(assembly->GetFieldData()->GetArray("Electrostatic Potential"), nullptr);
	auto combined = sampleGetDPSurface(*grid, *assembly);
	ASSERT_EQ(combined->GetNumberOfPolys(), 1);
	ASSERT_NE(combined->GetPointData()->GetScalars(), nullptr);
	ASSERT_NE(combined->GetPointData()->GetVectors(), nullptr);
	EXPECT_EQ(combined->GetPointData()->GetScalars()->GetTuple1(0), 110000.);
	EXPECT_EQ(combined->GetPointData()->GetVectors()->GetComponent(0, 2), 5.);

	auto surface = sampleGetDPSurface(*grid, *body);
	ASSERT_EQ(surface->GetNumberOfPolys(), 1);
	for (int i = 0; i < 3; ++i)
	{
		EXPECT_EQ(surface->GetPointData()->GetScalars()->GetTuple1(i), 110000.);
		for (int axis = 0; axis < 3; ++axis)
			EXPECT_EQ(surface->GetPointData()->GetVectors()->GetComponent(i, axis), 3. + axis);
	}
}

TEST(TetrahedralContourTest, ResolvesPotentialSurfaceWithinSelectedSolver)
{
	EntityVisUnstructuredScalarVolume result;
	result.setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
	result.setName("Solvers/GetDP 2/Results/Potential/Volume");
	result.createProperties();
	PropertiesVisUnstructuredScalar properties;
	auto* body = dynamic_cast<EntityPropertiesEntityList*>(result.getProperties().getProperty(properties.GetNameContourBody(), "Contour"));
	ASSERT_NE(body, nullptr);
	EXPECT_TRUE(getPotentialSurfaceName(result).empty());
	body->setValueID(42);
	body->setValueName("Geometry/bushing/PEC/solid1");
	EXPECT_EQ(getPotentialSurfaceName(result), "Solvers/GetDP 2/Results/Potential/Surface/bushing/PEC/solid1");
	result.setName("Solvers/GetDP 2/Results/Temperature");
	EXPECT_TRUE(getPotentialSurfaceName(result).empty());
}

TEST(TetrahedralContourTest, RestoresBodySelectionForAnExistingScalarContour)
{
	class StoredScalarVolume : public EntityVisUnstructuredScalarVolume
	{
	public:
		using EntityBase::serialiseAsMongoDocument;
	};

	StoredScalarVolume original;
	original.setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
	original.createProperties();

	PropertiesVisUnstructuredScalar properties;
	auto* mode = dynamic_cast<EntityPropertiesSelection*>(original.getProperties().getProperty(properties.GetNameVisType()));
	ASSERT_NE(mode, nullptr);
	mode->setValue(properties.GetValueContour3D());
	original.getProperties().forceResetUpdateForAllProperties();
	ASSERT_TRUE(original.getProperties().deleteProperty(properties.GetNameContourBody(), "Contour"));
	const auto document = original.serialiseAsMongoDocument();

	EntityVisUnstructuredScalarVolume restored;
	std::map<ot::UID, EntityBase*> entities;
	restored.restoreFromDataBase(nullptr, nullptr, nullptr, document.view(), entities);

	const auto* body = dynamic_cast<const EntityPropertiesEntityList*>(restored.getProperties().getProperty(properties.GetNameContourBody(), "Contour"));
	ASSERT_NE(body, nullptr);
	EXPECT_TRUE(body->getVisible());
	EXPECT_EQ(body->getValueName(), "Geometry");
}

TEST(TetrahedralContourTest, PersistsSurfaceFieldsWithTheVectorResult)
{
	class StoredVectorVolume : public EntityVisUnstructuredVectorVolume
	{
	public:
		using EntityBase::serialiseAsMongoDocument;
	};

	StoredVectorVolume original;
	original.setResultType(EntityResultBase::UNSTRUCTURED_VECTOR);
	original.createProperties();
	original.setSource(100, 1);
	original.setSurfaceFields({{42, {101, 2, 102, 3}}});
	const auto document = original.serialiseAsMongoDocument();

	EntityVisUnstructuredVectorVolume restored;
	std::map<ot::UID, EntityBase*> entities;
	restored.restoreFromDataBase(nullptr, nullptr, nullptr, document.view(), entities);

	EXPECT_EQ(restored.getSourceID(), 100);
	EXPECT_EQ(restored.getSurfaceField(43), nullptr);
	const auto* field = restored.getSurfaceField(42);
	ASSERT_NE(field, nullptr);
	EXPECT_EQ(field->sourceID, 101);
	EXPECT_EQ(field->sourceVersion, 2);
	EXPECT_EQ(field->meshID, 102);
	EXPECT_EQ(field->meshVersion, 3);
}
