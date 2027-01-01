// @otlicense
// File: VtkDriverUnstructuredScalarSurface.cpp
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

#include "VtkDriverUnstructuredScalarSurface.h"
#include "DataSourceManager.h"
#include "DataSourceManagerItem.h"
#include "DataSourceUnstructuredMesh.h"

#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/Properties/PlaneProperties.h"
#include "OTModelEntities/Properties/PropertiesVis2D3D.h"
#include "OTModelEntities/EntityMeshCartesianData.h"

#include <osg/StateSet>
#include <osg/Node>
#include <osg/BlendFunc>
#include <osg/CullFace>
#include <osg/Switch>
#include <osg/Geometry>
#include <osg/Geode>
#include <osg/PolygonOffset>
#include <osg/PolygonMode>
#include <osg/LineWidth>
#include <osg/Depth>
#include <osg/LightModel>
#include <osg/LightSource>
#include <osg/MatrixTransform>
#include <osg/Matrix>

#include <osg/Image>
#include <osg/Texture2D>
#include <osgDB/ReadFile>

#include "vtk2osg.h"

#include <vtkActor.h>
#include <vtkNew.h>
#include <vtkPolyDataMapper.h>
#include <vtkCellDataToPointData.h>
#include <vtkProperty.h>
#include <vtkPolyData.h>
#include <vtkFloatArray.h>
#include <vtkPointData.h>
#include <vtkPlane.h>
#include <vtkCutter.h>
#include <vtkSphereSource.h>
#include <vtkGlyph3D.h>
#include <vtkInformation.h>
#include <vtkLookupTable.h>
#include <vtkDoubleArray.h>
#include <vtkCellData.h>
#include <vtkFeatureEdges.h>
#include <vtkLookupTable.h>
#include <vtkMaskPoints.h>
#include <vtkGeometryFilter.h>
#include <vtkPolyDataNormals.h>
#include <vtkPlaneCutter.h>
#include <vtkContourFilter.h>
#include <vtkPlanes.h>
#include <vtkDataArray.h>
#include <vtkExtractEdges.h>

VtkDriverUnstructuredScalarSurface::VtkDriverUnstructuredScalarSurface() {}

VtkDriverUnstructuredScalarSurface::~VtkDriverUnstructuredScalarSurface()
{
	DeletePropertyData();
}

void VtkDriverUnstructuredScalarSurface::CheckForModelUpdates()
{
	bool requiresModelUpdate = scalingData->UpdateMinMaxProperties(scalarRange[0], scalarRange[1]);

	if (requiresModelUpdate)
	{
		long long entityID, entityVersion;
		scalingData->GetEntityProperties(entityID, entityVersion);
		updateTopoEntityID.push_back(entityID);
		updateTopoEntityVersion.push_back(entityVersion);
		updateTopoForceVisibility.push_back(true);
	}
}

void VtkDriverUnstructuredScalarSurface::DeletePropertyData(void)
{
	VtkDriverWithScaling::DeletePropertyData();

	if (visData != nullptr)
	{
		delete visData;
		visData = nullptr;
	}
}

std::string VtkDriverUnstructuredScalarSurface::buildSceneNode(DataSourceManagerItem* dataItem, std::string& colorRamp)
{
	objectsToDelete.clear();

	updateTopoEntityID.clear();
	updateTopoEntityVersion.clear();

	std::time_t timer = time(nullptr);
	reportTime("VTK image creation started", timer);

	osg::Node* node = new osg::Switch;

	dataSource = dynamic_cast<DataSourceUnstructuredMesh*>(dataItem);

	if (dataSource != nullptr)
	{
		vtkNew<vtkCellDataToPointData> cellToPoint;

		dataConnection = nullptr;

		if (dataSource->GetHasCellScalar())
		{
			cellToPoint->SetInputData(dataSource->GetVtkGrid());
			cellToPoint->ProcessAllArraysOn();
			cellToPoint->Update();

			scalarRange = cellToPoint->GetOutput()->GetScalarRange();

			dataConnection = cellToPoint->GetOutputPort();
		}
		else
		{
			scalarRange = dataSource->GetVtkGrid()->GetScalarRange();
		}

		AssembleNode(node);

		getColorRampData(colorRamp);

		CheckForModelUpdates();
	}

	for (auto item : objectsToDelete)
	{
		item->Delete();
	}
	objectsToDelete.clear();

	// Now we serialize the node information and return it as a string
	std::stringstream dataOut;

	osgDB::ReaderWriter* readerWriter = osgDB::Registry::instance()->getReaderWriterForExtension("osgb");

	if (readerWriter != nullptr)
	{
		readerWriter->writeNode(*node, dataOut, new osgDB::Options("Compressor=zlib"));
	}

	reportTime("VTK data serialized", timer);

	return dataOut.str();
}

vtkAlgorithmOutput* VtkDriverUnstructuredScalarSurface::GetPointSource(void)
{
	vtkNew<vtkSphereSource> sphere;

	sphere->SetRadius(0.1);
	sphere->SetPhiResolution(6);
	sphere->SetThetaResolution(12);

	vtkPolyDataNormals* shadedSphere = vtkPolyDataNormals::New();
	objectsToDelete.push_back(shadedSphere);

	shadedSphere->SetInputConnection(sphere->GetOutputPort());
	shadedSphere->SetFeatureAngle(80.0);
	shadedSphere->FlipNormalsOff();
	shadedSphere->Update();

	return shadedSphere->GetOutputPort();
}

void VtkDriverUnstructuredScalarSurface::AssembleNode(osg::Node* parent)
{
	const auto type = visData->GetSelectedVisType();
	if (type == PropertiesVisUnstructuredScalarSurface::VisualizationType::Contour2D ||
		type == PropertiesVisUnstructuredScalarSurface::VisualizationType::Contour3D)
	{
		AddNodeContour(parent);
	}
	else if (type == PropertiesVisUnstructuredScalarSurface::VisualizationType::Points)
	{
		AddNodePoints(parent);
	}
	else
	{
		assert(0); // Unknown type
	}
}

void VtkDriverUnstructuredScalarSurface::AddNodeContour(osg::Node* parent)
{
	vtkNew<vtkGeometryFilter> filter;
	if (dataConnection != nullptr) filter->SetInputConnection(dataConnection);
	else filter->SetInputData(dataSource->GetVtkGrid());

	filter->Update();
	if (filter->GetOutput()->GetNumberOfPolys() == 0) return;

	const bool contour2D = visData->GetSelectedVisType() == PropertiesVisUnstructuredScalarSurface::VisualizationType::Contour2D;
	if (contour2D && visData->GetShow2dMesh())
	{
		vtkNew<vtkExtractEdges> edges;
		edges->SetInputConnection(filter->GetOutputPort());

		vtkNew<vtkPolyDataMapper> edgesMapper;
		edgesMapper->SetInputConnection(edges->GetOutputPort());
		edgesMapper->ScalarVisibilityOff();

		vtkNew<vtkActor> edgesActor;
		edgesActor->SetMapper(edgesMapper);
		edgesActor->GetProperty()->SetColor(visData->GetColor2dMeshR(), visData->GetColor2dMeshG(), visData->GetColor2dMeshB());

		osg::Node* planeNode = VTKActorToOSG(edgesActor);
		if (planeNode != nullptr)
		{
			// Keep the mesh in front of the shaded surface, like the isolines.
			planeNode->getOrCreateStateSet()->setAttributeAndModes(new osg::Depth(osg::Depth::LEQUAL, 0.0, 1.0 - 2e-6));
			dynamic_cast<osg::Switch*>(parent)->addChild(planeNode);
		}
	}

	const double color[] = { visData->GetColor2dIsolinesR(), visData->GetColor2dIsolinesG(), visData->GetColor2dIsolinesB() };
	double range[2];
	if (contour2D) getMinMaxScaling(range[0], range[1]);
	AddSurfaceContourNode(filter->GetOutputPort(), parent, visData->GetShow2dIsolines(), color, contour2D ? range : nullptr);
}

void VtkDriverUnstructuredScalarSurface::AddNodePoints(osg::Node* parent)
{
	vtkNew<vtkMaskPoints> downSampling;

	if (dataConnection != nullptr) downSampling->SetInputConnection(dataConnection);
	else downSampling->SetInputData(dataSource->GetVtkGrid());

	downSampling->SetMaximumNumberOfPoints(std::max(1, visData->GetMaxPoints()));
	downSampling->RandomModeOn();
	downSampling->SetRandomModeType(5);
	downSampling->Update();

	scalarRange = downSampling->GetOutput()->GetScalarRange();

	double minVal = 0.0, maxVal = 0.0;
	getMinMaxScaling(minVal, maxVal);

	vtkNew<vtkPolyDataMapper> scalarFieldMapper;
	vtkNew<vtkGlyph3D> glyph;

	glyph->SetSourceConnection(GetPointSource());
	glyph->SetInputConnection(downSampling->GetOutputPort());
	glyph->ScalingOn();
	glyph->SetColorModeToColorByScalar();
	glyph->SetScaleModeToScaleByScalar();
	double normalization = std::abs(maxVal);

	double dx = dataSource->GetVtkGrid()->GetBounds()[1] - dataSource->GetVtkGrid()->GetBounds()[0];
	double dy = dataSource->GetVtkGrid()->GetBounds()[3] - dataSource->GetVtkGrid()->GetBounds()[2];
	double dz = dataSource->GetVtkGrid()->GetBounds()[5] - dataSource->GetVtkGrid()->GetBounds()[4];

	double pointRadius = 0.1 * sqrt(dx * dx + dy * dy + dz * dz);

	if (normalization != 0)
	{
		glyph->SetScaleFactor(pointRadius * visData->GetPointScale() / normalization);
	}
	else
	{
		glyph->SetScaleFactor(pointRadius * visData->GetPointScale());
	}
	glyph->OrientOn();
	glyph->Update();

	scalarFieldMapper->SetInputConnection(glyph->GetOutputPort());

	SetColouring(scalarFieldMapper);
	scalarFieldMapper->UseLookupTableScalarRangeOn();
	scalarFieldMapper->SetScalarModeToUsePointData();
	scalarFieldMapper->SetColorModeToMapScalars();

	vtkNew<vtkActor> scalarFieldActor;
	scalarFieldActor->SetMapper(scalarFieldMapper);

	osg::Node* cutNode = VTKActorToOSG(scalarFieldActor);
	dynamic_cast<osg::Switch*>(parent)->addChild(cutNode);
}

void VtkDriverUnstructuredScalarSurface::setProperties(EntityVis2D3D* visEntity)
{
	DeletePropertyData();

	VtkDriverWithScaling::setProperties(visEntity);
	visData = new PropertyBundleDataHandleVisUnstructuredScalarSurface(visEntity);
}
