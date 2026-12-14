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
#include "VtkDriverWithScaling.h"

#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityVisVtkScalarVolume.h"

#include <gtest/gtest.h>
#include <osg/Geode>
#include <osg/Geometry>
#include <osg/LightModel>
#include <osg/Material>
#include <osg/Switch>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkRectilinearGrid.h>
#include <vtkTransform.h>
#include <vtkTransformFilter.h>
#include <vtkTrivialProducer.h>
#include <vtkTriangle.h>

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

	void draw(vtkAlgorithmOutput* input, osg::Switch& parent, double range[2])
	{
		scalarRange = range;
		const double isolineColor[3] = {};
		AddSurfaceContourNode(input, &parent, true, isolineColor);
	}
};

} // namespace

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
