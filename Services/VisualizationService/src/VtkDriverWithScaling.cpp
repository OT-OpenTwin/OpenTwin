// @otlicense
// File: VtkDriverWithScaling.cpp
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

#include "VtkDriverWithScaling.h"

#include "OTModelEntities/EntityVis2D3D.h"

#include <osg/Depth>
#include <osg/Geode>
#include <osg/Geometry>
#include <osg/LightModel>
#include <osg/Material>
#include <osg/Switch>
#include <osg/Texture2D>

#include <vtkAlgorithmOutput.h>
#include <vtkCellArray.h>
#include <vtkDataArray.h>
#include <vtkBandedPolyDataContourFilter.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkTriangleFilter.h>
#include <vtkUnsignedCharArray.h>
#include <vtkLookupTable.h>
#include <vtkPolyDataMapper.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

VtkDriverWithScaling::VtkDriverWithScaling() {}

VtkDriverWithScaling::~VtkDriverWithScaling()
{
	if (scalingData != nullptr)
	{
		delete scalingData;
		scalingData = nullptr;
	}
}

void VtkDriverWithScaling::getMinMaxScaling(double& minVal, double& maxVal)
{
	assert(scalingData != nullptr);
	assert(scalarRange != nullptr);

	auto scalingMethod = scalingData->GetScalingMethod();
	if (scalingMethod == ScalingProperties::ScalingMethod::rangeScale)
	{

		minVal = scalingData->GetRangeMin();
		maxVal = scalingData->GetRangeMax();
		if (minVal > maxVal)
		{
			//ToDo: UI display message
			minVal = maxVal;
		}
	}
	else if (scalingMethod == ScalingProperties::ScalingMethod::autoScale)
	{
		if (scalingData->GetGlobalRangeSet())
		{
			minVal = scalingData->GetGlobalMin();
			maxVal = scalingData->GetGlobalMax();
		}
		else
		{
			minVal = scalarRange[0];
			maxVal = scalarRange[1];
		}
	}
	else
	{
		throw std::invalid_argument("Not supported scaling method");
	}
}

namespace {

void addContourGeometry(osg::Geometry* geometry, osg::Switch* parent)
{
	osg::ref_ptr<osg::Geode> geode = new osg::Geode;
	geode->addDrawable(geometry);
	auto* state = geode->getOrCreateStateSet();
	state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF | osg::StateAttribute::PROTECTED);
	state->setMode(GL_LIGHTING, geometry->getNormalArray() != nullptr ? osg::StateAttribute::ON : osg::StateAttribute::OFF);
	if (geometry->getNormalArray() != nullptr)
	{
		state->setMode(GL_NORMALIZE, osg::StateAttribute::ON);

		osg::ref_ptr<osg::LightModel> lightModel = new osg::LightModel;
		lightModel->setTwoSided(true);
		state->setAttributeAndModes(lightModel);

		osg::ref_ptr<osg::Material> material = new osg::Material;
		material->setColorMode(osg::Material::AMBIENT_AND_DIFFUSE);
		material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4(0.06f, 0.06f, 0.06f, 1.0f));
		material->setShininess(osg::Material::FRONT_AND_BACK, 24.0f);
		state->setAttributeAndModes(material);
	}
	state->setAttributeAndModes(new osg::Depth(osg::Depth::LEQUAL, 0.0, 1.0 - 1e-6));
	parent->addChild(geode);
}

// Interpolate the scalar across each original triangle. Nearest filtering
// preserves discrete bands without cutting the mesh at every contour level.
bool drawTexturedContour(vtkPolyData& surface, osg::Switch* parent, vtkScalarsToColors& lut,
	const double range[2], int levels)
{
	auto* values = surface.GetPointData()->GetScalars();
	auto* normals = surface.GetPointData()->GetNormals();
	const auto size = surface.GetNumberOfPoints();
	if (!values || !normals || normals->GetNumberOfComponents() != 3 ||
		values->GetNumberOfTuples() != size || normals->GetNumberOfTuples() != size ||
		levels < 2 || levels > 4096 || size > std::numeric_limits<unsigned int>::max())
	{
		return false;
	}

	osg::ref_ptr<osg::DrawElementsUInt> indices = new osg::DrawElementsUInt(osg::PrimitiveSet::TRIANGLES);
	auto* polygons = surface.GetPolys();
	indices->reserve(3 * polygons->GetNumberOfCells());
	vtkIdType count;
	const vtkIdType* ids;
	for (polygons->InitTraversal(); polygons->GetNextCell(count, ids);)
	{
		if (count != 3) return false;
		for (int j = 0; j < 3; ++j)
		{
			indices->push_back(static_cast<unsigned int>(ids[j]));
		}
	}

	// Pad to a power of two so OSG never resamples the lookup table.
	int width = 1;
	while (width < levels) width *= 2;
	osg::ref_ptr<osg::Image> image = new osg::Image;
	image->allocateImage(width, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE);
	for (int i = 0; i < width; ++i)
	{
		const double value = std::lerp(range[0], range[1], std::min(i, levels - 1) / double(levels - 1));
		std::copy_n(lut.MapValue(value), 4, image->data(i));
	}
	osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(image);
	texture->setFilter(osg::Texture::MIN_FILTER, osg::Texture::NEAREST);
	texture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::NEAREST);
	texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);

	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
	osg::ref_ptr<osg::Vec3Array> directions = new osg::Vec3Array;
	osg::ref_ptr<osg::Vec2Array> coordinates = new osg::Vec2Array;
	vertices->reserve(size);
	directions->reserve(size);
	coordinates->reserve(size);
	for (vtkIdType i = 0; i < size; ++i)
	{
		double point[3], n[3];
		surface.GetPoint(i, point);
		normals->GetTuple(i, n);
		vertices->push_back(osg::Vec3(point[0], point[1], point[2]));
		directions->push_back(osg::Vec3(n[0], n[1], n[2]));
		const double fraction = (values->GetComponent(i, 0) - range[0]) / (range[1] - range[0]);
		if (!std::isfinite(fraction)) return false;
		coordinates->push_back(osg::Vec2(fraction * (levels - 1) / width, 0.5f));
	}

	osg::ref_ptr<osg::Vec4Array> color = new osg::Vec4Array;
	color->push_back(osg::Vec4(0.58f, 0.58f, 0.58f, 1.0f));
	osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
	geometry->setVertexArray(vertices);
	geometry->setNormalArray(directions, osg::Array::BIND_PER_VERTEX);
	geometry->setTexCoordArray(0, coordinates);
	geometry->setColorArray(color, osg::Array::BIND_OVERALL);
	geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture);
	geometry->addPrimitiveSet(indices);
	geometry->setUseDisplayList(false);
	geometry->setUseVertexBufferObjects(true);
	addContourGeometry(geometry, parent);
	return true;
}

} // namespace

void VtkDriverWithScaling::AddSurfaceContourNode(vtkAlgorithmOutput* scalar, osg::Node* parent, bool isolines, const double isolineColor[3],
	const double contourRange[2])
{
	const double* range = contourRange ? contourRange : scalarRange;
	const bool varyingField = range[0] < range[1];

	auto* parentSwitch = dynamic_cast<osg::Switch*>(parent);
	scalar->GetProducer()->Update();
	auto* input = vtkPolyData::SafeDownCast(scalar->GetProducer()->GetOutputDataObject(scalar->GetIndex()));
	vtkNew<vtkPolyDataMapper> mapper;
	SetColouring(mapper);
	if (!isolines && varyingField && !contourRange && input &&
		drawTexturedContour(*input, parentSwitch, *mapper->GetLookupTable(), range, scalingData->GetColourResolution()))
	{
		return;
	}

	vtkNew<vtkBandedPolyDataContourFilter> bands;
	bands->SetInputConnection(scalar);

	// Cached surfaces already carry normals. Compute them here for other
	// callers before splitting by field value to avoid lighting seams.
	vtkNew<vtkPolyDataNormals> surfaceNormals;
	if (input == nullptr || input->GetPointData()->GetNormals() == nullptr)
	{
		surfaceNormals->SetInputConnection(scalar);
		surfaceNormals->ComputePointNormalsOn();
		surfaceNormals->SplittingOn();
		surfaceNormals->SetFeatureAngle(30.0);
		surfaceNormals->ConsistencyOff();
		bands->SetInputConnection(surfaceNormals->GetOutputPort());
	}
	bands->SetScalarModeToValue();
	bands->GenerateValues(varyingField ? scalingData->GetColourResolution() : 1, range[0], range[1]);
	bands->SetGenerateContourEdges(isolines && varyingField);

	vtkNew<vtkTriangleFilter> triangles;
	triangles->SetInputConnection(bands->GetOutputPort());
	triangles->PassVertsOff();
	triangles->PassLinesOff();

	mapper->SetInputConnection(triangles->GetOutputPort());
	mapper->SetScalarModeToUseCellData();
	mapper->SetColorModeToMapScalars();
	mapper->UseLookupTableScalarRangeOn();
	mapper->Update();

	auto* surface = mapper->GetInput();
	auto* mappedColors = mapper->MapScalars(1.0);
	if (surface == nullptr || mappedColors == nullptr || mappedColors->GetNumberOfTuples() != surface->GetNumberOfPolys())
	{
		return;
	}

	auto* pointNormals = surface->GetPointData()->GetNormals();
	const bool hasNormals = pointNormals != nullptr && pointNormals->GetNumberOfTuples() == surface->GetNumberOfPoints();

	// Adjacent bands can share points but have different cell colors.
	// Give each triangle's vertices the same color to keep the band flat.
	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
	osg::ref_ptr<osg::Vec4ubArray> colors = new osg::Vec4ubArray;
	osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
	auto* polygons = surface->GetPolys();
	vertices->reserve(3 * polygons->GetNumberOfCells());
	colors->reserve(3 * polygons->GetNumberOfCells());
	if (hasNormals)
	{
		normals->reserve(3 * polygons->GetNumberOfCells());
	}

	// Leave headroom for the diffuse contribution of the viewer's light.
	const double colorScale = hasNormals ? 0.58 : 1.0;
	vtkIdType cell = 0;
	vtkIdType count;
	const vtkIdType* ids;
	for (polygons->InitTraversal(); polygons->GetNextCell(count, ids); ++cell)
	{
		const auto* color = mappedColors->GetPointer(4 * cell);
		const osg::Vec4ub bandColor(static_cast<unsigned char>(color[0] * colorScale),
			static_cast<unsigned char>(color[1] * colorScale), static_cast<unsigned char>(color[2] * colorScale), color[3]);
		for (vtkIdType i = 0; i < count; ++i)
		{
			double point[3];
			surface->GetPoint(ids[i], point);
			vertices->push_back(osg::Vec3(point[0], point[1], point[2]));
			colors->push_back(bandColor);
			if (hasNormals)
			{
				double n[3];
				pointNormals->GetTuple(ids[i], n);
				osg::Vec3 normal(n[0], n[1], n[2]);
				normal.normalize();
				normals->push_back(normal);
			}
		}
	}

	osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
	geometry->setVertexArray(vertices);
	geometry->setColorArray(colors, osg::Array::BIND_PER_VERTEX);
	geometry->addPrimitiveSet(new osg::DrawArrays(osg::PrimitiveSet::TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
	geometry->setUseDisplayList(false);
	geometry->setUseVertexBufferObjects(true);

	if (hasNormals)
	{
		geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
	}
	addContourGeometry(geometry, parentSwitch);

	if (isolines && varyingField)
	{
		auto* edges = bands->GetContourEdgesOutput();
		auto* lines = edges->GetLines();
		if (lines->GetNumberOfCells() == 0)
		{
			return;
		}

		// Batch the isolines into one draw call and share their vertices
		// instead of serializing an OSG primitive for each segment.
		osg::ref_ptr<osg::Vec3Array> lineVertices = new osg::Vec3Array;
		osg::ref_ptr<osg::DrawElementsUInt> segments = new osg::DrawElementsUInt(osg::PrimitiveSet::LINES);
		segments->reserve(2 * lines->GetNumberOfCells());
		const auto unused = std::numeric_limits<unsigned int>::max();
		std::vector<unsigned int> pointIndices(edges->GetNumberOfPoints(), unused);
		for (lines->InitTraversal(); lines->GetNextCell(count, ids);)
		{
			for (vtkIdType i = 0; i < count; ++i)
			{
				auto& index = pointIndices[ids[i]];
				if (index == unused)
				{
					double point[3];
					edges->GetPoint(ids[i], point);
					index = static_cast<unsigned int>(lineVertices->size());
					lineVertices->push_back(osg::Vec3(point[0], point[1], point[2]));
				}
				if (i > 0)
				{
					segments->push_back(pointIndices[ids[i - 1]]);
					segments->push_back(index);
				}
			}
		}

		osg::ref_ptr<osg::Vec4Array> lineColor = new osg::Vec4Array;
		lineColor->push_back(osg::Vec4(isolineColor[0], isolineColor[1], isolineColor[2], 1.0));
		osg::ref_ptr<osg::Geometry> lineGeometry = new osg::Geometry;
		lineGeometry->setVertexArray(lineVertices);
		lineGeometry->setColorArray(lineColor, osg::Array::BIND_OVERALL);
		lineGeometry->addPrimitiveSet(segments);
		lineGeometry->setUseDisplayList(false);
		lineGeometry->setUseVertexBufferObjects(true);

		osg::ref_ptr<osg::Geode> edgeNode = new osg::Geode;
		edgeNode->addDrawable(lineGeometry);
		auto* lineState = edgeNode->getOrCreateStateSet();
		lineState->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
		// Isolines use a slightly closer depth range than the filled triangles.
		lineState->setAttributeAndModes(new osg::Depth(osg::Depth::LEQUAL, 0.0, 1.0 - 2e-6));
		parentSwitch->addChild(edgeNode);
	}
}

void VtkDriverWithScaling::SetColouring(vtkPolyDataMapper* mapper, bool preserveColorRampEndpoints)
{
	colorRampData.clear();

	vtkNew<vtkLookupTable> lut;
	lut->SetNumberOfTableValues(scalingData->GetColourResolution());
	lut->SetHueRange(.667, 0.0);
	lut->SetAlphaRange(1., 1.);
	lut->IndexedLookupOff();
	lut->SetVectorModeToMagnitude();

	double minVal = 0.0, maxVal = 0.0;
	getMinMaxScaling(minVal, maxVal);
	const double colorRampEndpoints[] = { minVal, maxVal };

	assert(scalingData != nullptr);

	auto scalingFunction = scalingData->GetScalingFunction();
	if (scalingFunction == ScalingProperties::ScalingFunction::linScale)
	{
		lut->SetScaleToLinear();
	}
	else if (scalingFunction == ScalingProperties::ScalingFunction::logScale)
	{
		//Log scaling requires the range to be > 0
		if (minVal <= 0)
		{
			minVal = maxVal / 1000.0;
		}

		if (maxVal <= 0)
		{
			minVal = maxVal = pow(10, -200);
		}

		lut->SetScaleToLog10();
	}
	else
	{
		throw std::invalid_argument("Not supported scaling function");
	}
	lut->SetTableRange(minVal, maxVal);
	lut->Build();

	extractColorRampFromLookupTable(lut, preserveColorRampEndpoints ? colorRampEndpoints : nullptr);

	mapper->SetLookupTable(lut);
}

void VtkDriverWithScaling::extractColorRampFromLookupTable(vtkLookupTable* lut, const double* colorRampEndpoints)
{
	double range[2];
	lut->GetTableRange(range);

	vtkIdType n = lut->GetNumberOfTableValues();
	const int scale = lut->GetScale();

	std::vector<double> values;
	std::vector<double> colorR;
	std::vector<double> colorG;
	std::vector<double> colorB;

	values.reserve(n + 1);
	colorR.reserve(n);
	colorG.reserve(n);
	colorB.reserve(n);

	for (vtkIdType i = 0; i < n; ++i)
	{
		double rgba[4];
		lut->GetTableValue(i, rgba);

		double start, end;

		if (scale == VTK_SCALE_LOG10)
		{
			double logMin = range[0] <= 0 ? -200 : log10(range[0]);
			double logMax = range[1] <= 0 ? -200 : log10(range[1]);

			double logStart = logMin + (double(i) / n) * (logMax - logMin);
			double logEnd = logMin + (double(i + 1) / n) * (logMax - logMin);

			start = pow(10.0, logStart);
			end = pow(10.0, logEnd);
		}
		else
		{
			start = range[0] + (double(i) / n) * (range[1] - range[0]);
			end = range[0] + (double(i + 1) / n) * (range[1] - range[0]);
		}

		colorR.push_back(rgba[0]);
		colorG.push_back(rgba[1]);
		colorB.push_back(rgba[2]);

		values.push_back(start);
		if (i == n - 1)
		{
			// This is the last value, so we also need to store the end of the range
			values.push_back(end);
		}
	}

	if (!values.empty())
	{
		values.front() = colorRampEndpoints != nullptr ? colorRampEndpoints[0] : range[0];
		values.back() = colorRampEndpoints != nullptr ? colorRampEndpoints[1] : range[1];
	}

	// Now we build information about the colorramp
	ot::JsonDocument colorRampDoc;
	colorRampDoc.AddMember("Label", ot::JsonString(unit, colorRampDoc.GetAllocator()), colorRampDoc.GetAllocator());
	colorRampDoc.AddMember("NumberValues", n, colorRampDoc.GetAllocator());
	colorRampDoc.AddMember("Values", ot::JsonArray(values, colorRampDoc.GetAllocator()), colorRampDoc.GetAllocator());
	colorRampDoc.AddMember("ColorR", ot::JsonArray(colorR, colorRampDoc.GetAllocator()), colorRampDoc.GetAllocator());
	colorRampDoc.AddMember("ColorG", ot::JsonArray(colorG, colorRampDoc.GetAllocator()), colorRampDoc.GetAllocator());
	colorRampDoc.AddMember("ColorB", ot::JsonArray(colorB, colorRampDoc.GetAllocator()), colorRampDoc.GetAllocator());

	colorRampData = colorRampDoc.toJson();
}

void VtkDriverWithScaling::setProperties(EntityVis2D3D* visEntity)
{
	scalingData = new PropertyBundleDataHandleScaling(visEntity);
	unit = visEntity->getUnit();
}

void VtkDriverWithScaling::DeletePropertyData(void)
{
	if (scalingData != nullptr)
	{
		delete scalingData;
		scalingData = nullptr;
	}
}

void VtkDriverWithScaling::getColorRampData(std::string& _colorRampData)
{
	_colorRampData = colorRampData;
}
