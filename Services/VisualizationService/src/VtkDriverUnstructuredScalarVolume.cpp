// @otlicense
// File: VtkDriverUnstructuredScalarVolume.cpp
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

#include "VtkDriverUnstructuredScalarVolume.h"
#include "VtkSurfaceContourSampling.h"
#include "DataSourceManager.h"
#include "DataSourceManagerItem.h"
#include "DataSourceUnstructuredMesh.h"
#include "DataSourceVtkScalar.h"

#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/EntityVisUnstructuredScalarSurface.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTServiceFoundation/ApplicationBase.h"
#include <memory>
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
#include <vtkTrivialProducer.h>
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
#include <vtkBandedPolyDataContourFilter.h>
#include <vtkGeometryFilter.h>
#include <vtkPolyDataNormals.h>
#include <vtkPlaneCutter.h>
#include <vtkContourFilter.h>
#include <vtkPlanes.h>
#include <vtkDataArray.h>
#include <vtkRectilinearGrid.h>

#include <algorithm>

VtkDriverUnstructuredScalarVolume::VtkDriverUnstructuredScalarVolume() {}

VtkDriverUnstructuredScalarVolume::~VtkDriverUnstructuredScalarVolume()
{
	DeletePropertyData();
}

void VtkDriverUnstructuredScalarVolume::CheckForModelUpdates()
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

void VtkDriverUnstructuredScalarVolume::DeletePropertyData(void)
{
	VtkDriverWithScaling::DeletePropertyData();

	if (planeData != nullptr)
	{
		delete planeData;
		planeData = nullptr;
	}

	if (visData != nullptr)
	{
		delete visData;
		visData = nullptr;
	}
}

namespace
{
	// A PEC has a prescribed potential on its boundary but no interior field cells.
	// Use the solver's boundary triangles when available, including for existing results.
	vtkPolyData* loadPotentialSurface(ot::ApplicationBase& application, EntityVis2D3D& volume)
	{
		const auto name = getPotentialSurfaceName(volume);
		ot::EntityInformation info;
		if (name.empty() || !ot::ModelServiceAPI::getEntityInformation(name, info)) return nullptr;

		std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
		auto* result = dynamic_cast<EntityVisUnstructuredScalarSurface*>(entity.get());
		if (result == nullptr) return nullptr;

		auto* item = DataSourceManager::getDataItem(result->getSourceID(), result->getSourceVersion(),
			result->getMeshID(), result->getMeshVersion(), application.getModelComponent(), result);
		auto* source = dynamic_cast<DataSourceUnstructuredMesh*>(item);
		return source && source->GetHasPointScalar() ? source->GetSurfaceField() : nullptr;
	}
}

std::string VtkDriverUnstructuredScalarVolume::buildSceneNode(DataSourceManagerItem* dataItem, std::string &colorRamp)
{
	objectsToDelete.clear();
	scalarRange = nullptr;

	updateTopoEntityID.clear();
	updateTopoEntityVersion.clear();

	std::time_t timer = time(nullptr);
	reportTime("VTK image creation started", timer);

	osg::ref_ptr<osg::Switch> node = new osg::Switch;

	grid = nullptr;
	rectilinearScalar = false;
	flatGrid = false;
	bool hasCellScalar = false;
	auto* dataSource = dynamic_cast<DataSourceUnstructuredMesh*>(dataItem);
	auto* scalarSource = dynamic_cast<DataSourceVtkScalar*>(dataItem);
	if (dataSource != nullptr)
	{
		grid = dataSource->GetVtkGrid();
		hasCellScalar = dataSource->GetHasCellScalar();
	}
	else if (scalarSource != nullptr)
	{
		auto* rectilinearGrid = scalarSource->GetVtkGrid();
		grid = rectilinearGrid;
		hasCellScalar = scalarSource->GetHasCellScalar();
		rectilinearScalar = true;
		const int* dims = rectilinearGrid->GetDimensions();
		flatGrid = dims[0] == 1 || dims[1] == 1 || dims[2] == 1;
	}

	if (grid != nullptr)
	{
		vtkNew<vtkCellDataToPointData> cellToPoint;

		dataConnection = nullptr;

		if (visData->GetSelectedVisType() == PropertiesVisUnstructuredScalar::VisualizationType::Contour3D)
		{
			vtkSmartPointer<vtkPolyData> surface;
			if (dataSource != nullptr)
			{
				if (contourBody != ot::invalidUID && m_application != nullptr && contourEntity != nullptr)
				{
					surface = dataSource->GetElectrostaticSurface(*m_application, *contourEntity);
					if (surface == nullptr) surface = loadPotentialSurface(*m_application, *contourEntity);
				}
				if (surface == nullptr)
				{
					surface = dataSource->GetContourSurface(m_application, contourBody);
				}
			}
			else if (scalarSource != nullptr && m_application != nullptr && contourEntity != nullptr && !flatGrid)
			{
				surface = scalarSource->getSurfaceContour(*m_application, *contourEntity);
			}
			if (surface != nullptr && surface->GetNumberOfPolys() > 0)
			{
				vtkNew<vtkTrivialProducer> boundary;
				boundary->SetOutput(surface);
				scalarRange = surface->GetScalarRange();

				const double color[] = {visData->GetColor2dIsolinesR(), visData->GetColor2dIsolinesG(), visData->GetColor2dIsolinesB()};
				AddSurfaceContourNode(boundary->GetOutputPort(), node.get(), visData->GetShow2dIsolines(), color);
			}
		}
		else
		{
			if (hasCellScalar)
			{
				cellToPoint->SetInputData(grid);
				cellToPoint->ProcessAllArraysOn();
				cellToPoint->Update();

				scalarRange = cellToPoint->GetOutput()->GetScalarRange();

				dataConnection = cellToPoint->GetOutputPort();
			}
			else
			{
				scalarRange = grid->GetScalarRange();
			}

			if (visData->GetSelectedVisType() == PropertiesVisUnstructuredScalar::VisualizationType::Isosurface
				|| visData->GetSelectedVisType() == PropertiesVisUnstructuredScalar::VisualizationType::Points)
			{
				Assemble3DNode(node.get());
			}
			else
			{
				Assemble2DNode(node.get());
			}
		}

		getColorRampData(colorRamp);

		// The scalar VTK range comes from the full grid. Keep the user's manual range intact.
		if (!rectilinearScalar && scalarRange != nullptr)
		{
			CheckForModelUpdates();
		}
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
		osg::ref_ptr<osgDB::Options> options = new osgDB::Options("Compressor=zlib");
		readerWriter->writeNode(*node, dataOut, options.get());
	}

	reportTime("VTK data serialized", timer);

	return dataOut.str();
}

void VtkDriverUnstructuredScalarVolume::SetPlaneProperties(vtkPlane* plane)
{
	assert(planeData != nullptr);
	assert(planeData->GetNormalDescription() != PlaneProperties::UNKNOWN);

	double normalX(0.), normalY(0.), normalZ(0.);

	if (planeData->GetNormalDescription() == PlaneProperties::X)
	{
		normalX = 1;
		normalY = 0;
		normalZ = 0;
	}
	else if (planeData->GetNormalDescription() == PlaneProperties::Y)
	{
		normalX = 0;
		normalY = 1;
		normalZ = 0;
	}
	else if (planeData->GetNormalDescription() == PlaneProperties::Z)
	{
		normalX = 0;
		normalY = 0;
		normalZ = 1;
	}
	else
	{
		normalX = planeData->GetNormalValueX();
		normalY = planeData->GetNormalValueY();
		normalZ = planeData->GetNormalValueZ();

		if (normalX == 0 && normalY == 0 && normalZ == 0)
		{
			normalX = 1;
			//ToDo: Message on UI
		}
	}

	plane->SetNormal(normalX, normalY, normalZ);
	const double* bounds = grid->GetBounds();
	double origin[] = { planeData->GetCenterValueX(), planeData->GetCenterValueY(), planeData->GetCenterValueZ() };
	for (int axis = 0; axis < 3; ++axis)
	{
		const double min = bounds[2 * axis];
		const double max = bounds[2 * axis + 1];
		origin[axis] = std::clamp(origin[axis], min, max);
	}

	// A cut exactly on the outer face can be empty, including at the default plane origin.
	if (rectilinearScalar && planeData->GetNormalDescription() != PlaneProperties::Free)
	{
		const int axis = normalX != 0.0 ? 0 : (normalY != 0.0 ? 1 : 2);
		const double min = bounds[2 * axis];
		const double max = bounds[2 * axis + 1];
		const double offset = (max - min) * 1.0e-8;
		origin[axis] = std::clamp(origin[axis], min + offset, max - offset);
	}
	plane->SetOrigin(origin);
}

vtkAlgorithmOutput* VtkDriverUnstructuredScalarVolume::ApplyCutplane(osg::Node* parent)
{
	vtkPolyDataAlgorithm* slice = nullptr;
	if (flatGrid)
	{
		// A planar dump already lies on the display plane. Cutting it would produce lines or no cells.
		slice = vtkGeometryFilter::New();
	}
	else
	{
		vtkNew<vtkPlane> plane;
		SetPlaneProperties(plane);
		auto* cutter = vtkCutter::New();
		cutter->SetCutFunction(plane);
		slice = cutter;
	}
	objectsToDelete.push_back(slice);

	if (dataConnection != nullptr) slice->SetInputConnection(dataConnection);
	else slice->SetInputData(grid);
	slice->Update();

	if (!rectilinearScalar)
	{
		scalarRange = slice->GetOutput()->GetScalarRange();
	}

	// Create the mesh visualization
	if (visData->GetShow2dMesh())
	{
		vtkNew<vtkFeatureEdges> edges;
		edges->SetInputConnection(slice->GetOutputPort());
		edges->BoundaryEdgesOn();
		edges->ColoringOff();

		vtkNew<vtkPolyDataMapper> planeMapper;
		planeMapper->SetInputConnection(edges->GetOutputPort());
		planeMapper->SetScalarModeToUseCellData();

		vtkNew<vtkActor> planeActor;
		planeActor->SetMapper(planeMapper);
		planeActor->GetProperty()->SetColor(visData->GetColor2dMeshR(), visData->GetColor2dMeshG(), visData->GetColor2dMeshB());

		osg::Node* planeNode = VTKActorToOSG(planeActor);
		dynamic_cast<osg::Switch*>(parent)->addChild(planeNode);
	}

	return slice->GetOutputPort();
}

vtkAlgorithmOutput* VtkDriverUnstructuredScalarVolume::GetPointSource(void)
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

void VtkDriverUnstructuredScalarVolume::Assemble3DNode(osg::Node* parent)
{
	if (visData->GetSelectedVisType() == PropertiesVisUnstructuredScalar::VisualizationType::Isosurface)
	{
		AddIsosurfaces(parent);
	}
	else if (visData->GetSelectedVisType() == PropertiesVisUnstructuredScalar::VisualizationType::Points)
	{
		AddNodePoints(parent);
	}
	else
	{
		assert(0); // Unknown type
	}
}

void VtkDriverUnstructuredScalarVolume::Assemble2DNode(osg::Node* parent)
{
	vtkAlgorithmOutput *scalar = ApplyCutplane(parent);

	if (rectilinearScalar)
	{
		auto* slice = vtkPolyDataAlgorithm::SafeDownCast(scalar->GetProducer())->GetOutput();
		double sliceRange[2];
		slice->GetScalarRange(sliceRange);
		if (sliceRange[0] == sliceRange[1] || slice->GetNumberOfPolys() == 0)
		{
			// A constant field or a line has no contour bands, but can still be colored.
			vtkNew<vtkPolyDataMapper> mapper;
			mapper->SetInputConnection(scalar);
			SetColouring(mapper);
			mapper->UseLookupTableScalarRangeOn();
			mapper->SetScalarModeToUsePointData();

			vtkNew<vtkActor> actor;
			actor->SetMapper(mapper);
			dynamic_cast<osg::Switch*>(parent)->addChild(VTKActorToOSG(actor));
			return;
		}
	}

	vtkNew<vtkBandedPolyDataContourFilter> bf;
	bf->SetInputConnection(scalar);
	bf->SetGenerateContourEdges(true);
	bf->SetScalarModeToValue();
	bf->GenerateValues(scalingData->GetColourResolution(), scalarRange);
	bf->Update();

	if (visData->GetShow2dIsolines())
	{
		vtkNew<vtkPolyDataMapper> edgeMapper;
		edgeMapper->SetInputData(bf->GetContourEdgesOutput());
		edgeMapper->SetResolveCoincidentTopologyToPolygonOffset();

		vtkNew<vtkActor> edgeActor;
		edgeActor->SetMapper(edgeMapper);
		edgeActor->GetProperty()->SetColor(visData->GetColor2dIsolinesR(), visData->GetColor2dIsolinesG(), visData->GetColor2dIsolinesB());

		osg::Node* edgeNode = VTKActorToOSG(edgeActor);
		dynamic_cast<osg::Switch*>(parent)->addChild(edgeNode);
	}

	vtkNew<vtkPolyDataMapper> scalarFieldMapper;
	scalarFieldMapper->SetInputConnection(bf->GetOutputPort());
	SetColouring(scalarFieldMapper);
	scalarFieldMapper->UseLookupTableScalarRangeOn();
	scalarFieldMapper->SetScalarModeToUseCellData();

	vtkNew<vtkActor> scalarFieldActor;
	scalarFieldActor->SetMapper(scalarFieldMapper);

	osg::Node* cutNode = VTKActorToOSG(scalarFieldActor);
	dynamic_cast<osg::Switch*>(parent)->addChild(cutNode);
}

void VtkDriverUnstructuredScalarVolume::AddNodePoints(osg::Node* parent)
{
	vtkNew<vtkMaskPoints> downSampling;

	if (dataConnection != nullptr) downSampling->SetInputConnection(dataConnection);
	else downSampling->SetInputData(grid);

	downSampling->SetMaximumNumberOfPoints(std::max(1, visData->GetMaxPoints()));
	downSampling->RandomModeOn();
	downSampling->SetRandomModeType(5);
	downSampling->Update();

	if (!rectilinearScalar)
	{
		scalarRange = downSampling->GetOutput()->GetScalarRange();
	}

	vtkNew<vtkPolyDataMapper> scalarFieldMapper;
	vtkNew<vtkGlyph3D> glyph;

	glyph->SetSourceConnection(GetPointSource());
	glyph->SetInputConnection(downSampling->GetOutputPort());
	glyph->ScalingOn();
	glyph->SetColorModeToColorByScalar();
	glyph->SetScaleModeToScaleByScalar();
	double normalization = std::abs(scalarRange[1]);

	const double* bounds = grid->GetBounds();
	double dx = bounds[1] - bounds[0];
	double dy = bounds[3] - bounds[2];
	double dz = bounds[5] - bounds[4];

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

void VtkDriverUnstructuredScalarVolume::AddIsosurfaces(osg::Node* parent)
{
	vtkNew<vtkContourFilter> contourFilter;

	if (dataConnection != nullptr) contourFilter->SetInputConnection(dataConnection);
	else contourFilter->SetInputData(grid);

	double minVal, maxVal;
	getMinMaxScaling(minVal, maxVal);

	if (visData->GetNumberIsosurfaces() == 1)
	{
		minVal = maxVal = 0.5 * (minVal + maxVal);
	}
	else
	{
		double delta = 0.01 * (maxVal - minVal);

		minVal += delta;
		maxVal -= delta;
	}

	contourFilter->GenerateValues(visData->GetNumberIsosurfaces(), minVal, maxVal); // (numContours, rangeStart, rangeEnd)

	vtkNew<vtkPolyDataNormals> normals;
	normals->SetInputConnection(contourFilter->GetOutputPort());
	normals->SetFeatureAngle(45);
	normals->AutoOrientNormalsOn();

	vtkNew<vtkPolyDataMapper> scalarFieldMapper;

	SetColouring(scalarFieldMapper);
	scalarFieldMapper->SetInputConnection(normals->GetOutputPort());
	scalarFieldMapper->UseLookupTableScalarRangeOn();
	scalarFieldMapper->ScalarVisibilityOn();
	scalarFieldMapper->SetScalarModeToUsePointData();

	vtkNew<vtkActor> scalarFieldActor;
	scalarFieldActor->GetProperty();
	scalarFieldActor->SetMapper(scalarFieldMapper);

	osg::Node* cutNode = VTKActorToOSG(scalarFieldActor);
	dynamic_cast<osg::Switch*>(parent)->addChild(cutNode);
}

void VtkDriverUnstructuredScalarVolume::setProperties(EntityVis2D3D* visEntity)
{
	DeletePropertyData();
	VtkDriverWithScaling::setProperties(visEntity);
	contourEntity = visEntity;
	contourBody = getSurfaceContourBody(*visEntity);
	planeData = new PropertyBundleDataHandlePlane(visEntity);
	visData = new PropertyBundleDataHandleVisUnstructuredScalar(visEntity);
}
