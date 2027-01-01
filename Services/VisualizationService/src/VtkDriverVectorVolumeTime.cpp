// @otlicense
// File: VtkDriverVectorVolumeTime.cpp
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

#include "VtkDriverVectorVolumeTime.h"
#include "VtkSurfaceContourSampling.h"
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
#include <vtkRectilinearGrid.h>
#include <vtkCutter.h>
#include <vtkArrowSource.h>
#include <vtkGlyph3D.h>
#include <vtkInformation.h>
#include <vtkLookupTable.h>
#include <vtkExtractRectilinearGrid.h>
#include <vtkDoubleArray.h>
#include <vtkRectilinearGridGeometryFilter.h>
#include <vtkCellData.h>
#include <vtkFeatureEdges.h>
#include <vtkExtractVectorComponents.h>
#include <vtkVectorNorm.h>
#include <vtkMaskPoints.h>
#include <vtkBandedPolyDataContourFilter.h>
#include <vtkGeometryFilter.h>
#include <vtkPolyDataNormals.h>
#include <vtkPlaneCutter.h>
#include <vtkHedgeHog.h>
#include <vtkTransform.h>
#include <vtkTransformFilter.h>
#include <vtkMergeArrays.h>
#include <vtkArrayCalculator.h>

VtkDriverVectorVolumeTime::VtkDriverVectorVolumeTime() : dataSource(nullptr), dataConnection(nullptr) {}

VtkDriverVectorVolumeTime::~VtkDriverVectorVolumeTime() 
{
	DeletePropertyData();
}

void VtkDriverVectorVolumeTime::CheckForModelUpdates()
{
	if (scalarRange == nullptr) return;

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

void VtkDriverVectorVolumeTime::DeletePropertyData(void)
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

std::string VtkDriverVectorVolumeTime::buildSceneNode(DataSourceManagerItem *dataItem, std::string& colorRamp)
{
	objectsToDelete.clear();

	updateTopoEntityID.clear();
	updateTopoEntityVersion.clear();

	std::time_t timer = time(nullptr);
	reportTime("VTK image creation started", timer);

	osg::Node *node = new osg::Switch;
	
	dataSource = dynamic_cast<DataSourceVtkTime*>(dataItem);

	if (dataSource != nullptr)
	{
		dataSource->ensureDataLoaded(visData->GetTime());
		vtkNew<vtkCellDataToPointData> cellToPoint;
		dataConnection = nullptr;

		if (visData->GetSelectedVisType() != PropertiesVisCartesianVector::VisualizationType::Contour3D)
		{
			prepareTimeData();

			if (dataSource->GetHasCellScalar() || dataSource->GetHasCellVector())
			{
				cellToPoint->SetInputConnection(dataConnection);
				cellToPoint->ProcessAllArraysOn();
				cellToPoint->Update();

				dataConnection = cellToPoint->GetOutputPort();
			}
		}

		if (visData->GetSelectedVisType() == PropertiesVisCartesianVector::VisualizationType::Arrows3D)
		{
			Assemble3DNode(node);
		}
		else
		{
			AssembleSectionNode(node);
		}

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

void VtkDriverVectorVolumeTime::prepareTimeData()
{
	// First, set correct names for the input data arrays (magnitude and phase)
	auto grid = dataSource->GetVtkGrid();

	vtkDataSetAttributes* attrs = dataSource->GetHasCellVector()
		? static_cast<vtkDataSetAttributes*>(grid->GetCellData())
		: static_cast<vtkDataSetAttributes*>(grid->GetPointData());

	auto arr = attrs->GetVectors();

	if (!arr)
	{
		assert(0);
		return;
	}

	arr->SetName("Values");

	// Scale the data according to the geometry scale. Attention: This will also scale the values, so we need to divide later
	auto transform = vtkTransform::New();
	objectsToDelete.push_back(transform);
	transform->Scale(dataSource->getScaleFactor(), dataSource->getScaleFactor(), dataSource->getScaleFactor());

	// TransformFilter
	auto transformFilter = vtkTransformFilter::New();
	objectsToDelete.push_back(transformFilter);
	transformFilter->TransformAllInputVectorsOn();
	transformFilter->SetTransform(transform);
	transformFilter->SetInputData(grid);

	transformFilter->Update();

	// And calculate the combination
	auto calcFilter = vtkArrayCalculator::New();
	objectsToDelete.push_back(calcFilter);
	calcFilter->SetInputConnection(transformFilter->GetOutputPort());

	if (dataSource->GetHasCellVector())
	{
		calcFilter->SetAttributeTypeToCellData();
	}
	else
	{
		calcFilter->SetAttributeTypeToPointData();
	}

	calcFilter->AddVectorVariable("V", "Values");

	calcFilter->SetResultArrayName("DisplayField");

	calcFilter->AddScalarVariable("Vx", "Values", 0);
	calcFilter->AddScalarVariable("Vy", "Values", 1);
	calcFilter->AddScalarVariable("Vz", "Values", 2);

	std::string sScale = std::to_string(1.0 / dataSource->getScaleFactor());

	calcFilter->SetFunction(("(Vx * iHat + Vy * jHat + Vz * kHat) * " + sScale).c_str());
	calcFilter->Update();

	dataConnection = calcFilter->GetOutputPort();
}

vtkAlgorithmOutput * VtkDriverVectorVolumeTime::ApplyCutplane(osg::Node * parent)
{
	if (getDataDimension(dataConnection) == 2)
	{
		// Here we handle the special case that the grid is degenerated, e.h. just a plane. Here we do not cut the plane, but
		// convert it into poly data right away.

		auto geometryFilter = vtkGeometryFilter::New();
		objectsToDelete.push_back(geometryFilter);

		geometryFilter->SetInputConnection(dataConnection);

		return dataConnection = geometryFilter->GetOutputPort();
	}

	// The grid is indeed a volume, so we need to apply a cutplane
	assert(planeData != nullptr);
	assert(planeData->GetNormalDescription() != PlaneProperties::UNKNOWN);
	
	double normalX(0.), normalY(0.), normalZ(0.);

	if (planeData->GetNormalDescription() == PlaneProperties::X)
	{
		normalX = 1;
		normalY = 0;
		normalZ = 0;
	}
	else if(planeData->GetNormalDescription() == PlaneProperties::Y)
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

	vtkNew<vtkPlane> plane;
	plane->SetNormal(normalX, normalY,normalZ);
	double x(0), y(0), z(0);

	planeData->GetCenterValueX() < dataSource->GetXMinCoordinate() ? x = dataSource->GetXMinCoordinate() :
		planeData->GetCenterValueX() > dataSource->GetXMaxCoordinate() ? x = dataSource->GetXMaxCoordinate() :
		x = planeData->GetCenterValueX();
	planeData->GetCenterValueY() < dataSource->GetYMinCoordinate() ? y = dataSource->GetYMinCoordinate() :
		planeData->GetCenterValueY() > dataSource->GetYMaxCoordinate() ? y = dataSource->GetYMaxCoordinate() :
		y = planeData->GetCenterValueY();
	planeData->GetCenterValueZ() < dataSource->GetZMinCoordinate() ? z = dataSource->GetZMinCoordinate() :
		planeData->GetCenterValueZ() > dataSource->GetZMaxCoordinate() ? z = dataSource->GetZMaxCoordinate() :
		z = planeData->GetCenterValueZ();

	plane->SetOrigin(x,y,z);

	vtkCutter* planeCut = vtkCutter::New();
	objectsToDelete.push_back(planeCut);

	if (dataConnection != nullptr) planeCut->SetInputConnection(dataConnection);
	else planeCut->SetInputData(dataSource->GetVtkGrid());

	planeCut->SetCutFunction(plane);
	planeCut->Update();

	// Create the mesh visualization
	if (visData->GetShow2dMesh())
	{
		vtkNew<vtkFeatureEdges> edges;
		edges->SetInputConnection(planeCut->GetOutputPort());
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

	return planeCut->GetOutputPort();
}

vtkAlgorithmOutput* VtkDriverVectorVolumeTime::GetArrowSource(void)
{
	if (visData->GetSelectedArrowType() == PropertiesVisCartesianVector::VisualizationArrowType::ARROW_FLAT)
	{
		vtkArrowSource *arrow = vtkArrowSource::New();
		objectsToDelete.push_back(arrow);

		arrow->SetTipResolution(6);
		arrow->SetTipRadius(0.1);
		arrow->SetTipLength(0.35);
		arrow->SetShaftResolution(6);
		arrow->SetShaftRadius(0.03);

		return arrow->GetOutputPort();
	}
	else if (visData->GetSelectedArrowType() == PropertiesVisCartesianVector::VisualizationArrowType::ARROW_SHADED)
	{
		vtkNew<vtkArrowSource> arrow;

		arrow->SetTipResolution(6);
		arrow->SetTipRadius(0.1);
		arrow->SetTipLength(0.35);
		arrow->SetShaftResolution(6);
		arrow->SetShaftRadius(0.03);

		vtkPolyDataNormals *shadedArrow = vtkPolyDataNormals::New();
		objectsToDelete.push_back(shadedArrow);

		shadedArrow->SetInputConnection(arrow->GetOutputPort());
		shadedArrow->SetFeatureAngle(80.0);
		shadedArrow->FlipNormalsOff();
		shadedArrow->Update();

		return shadedArrow->GetOutputPort();
	}
	else
	{
		assert(0); // Unknown arrow type
	}

	return nullptr;
}

void VtkDriverVectorVolumeTime::Assemble3DNode(osg::Node* parent)
{
	vtkAlgorithmOutput* data = SetScalarValues();

	if (scalarRange[0] > scalarRange[1]) return; // Empty data

	AddNodeVectors(data, parent);
}

void VtkDriverVectorVolumeTime::AssembleSectionNode(osg::Node *parent)
{
	const auto type = visData->GetSelectedVisType();
	const bool contour3D = type == PropertiesVisCartesianVector::VisualizationType::Contour3D;
	vtkNew<vtkTrivialProducer> surface;
	if (contour3D)
	{
		if (m_application == nullptr || contourEntity == nullptr)
		{
			return;
		}

		auto samples = dataSource->getSurfaceContour(*m_application, *contourEntity);
		surface->SetOutput(samples);
		dataConnection = surface->GetOutputPort();
	}
	else
	{
		dataConnection = ApplyCutplane(parent);
	}

	// Check whether the section contains valid samples.
	vtkAlgorithm* producer = dataConnection->GetProducer();
	int outPort = dataConnection->GetIndex();

	producer->Update();

	vtkDataObject* obj = producer->GetOutputDataObject(outPort);
	vtkDataSet* ds = vtkDataSet::SafeDownCast(obj);

	if (ds == nullptr)
	{
		// We have no data set (maybe cutplane is outside valid region)
		return;
	}

	if (ds->GetNumberOfPoints() == 0 || ds->GetNumberOfCells() == 0)
	{
		// We have no data set (maybe cutplane is outside valid region)
		return;
	}


	// Now we are sure to have data, process it according to the visualization settings
	if (visData->GetSelectedVisType() == PropertiesVisCartesianVector::VisualizationType::Arrows2D)
	{
		vtkAlgorithmOutput* data = SetScalarValues();

		if (scalarRange[0] > scalarRange[1]) return; // Empty data

		AddNodeVectors(data, parent);
	}
	else if (type == PropertiesVisCartesianVector::VisualizationType::Contour2D || contour3D)
	{
		vtkAlgorithmOutput* scalar = SetScalarValues();

		if (scalarRange[0] > scalarRange[1]) return; // Empty data

		if (contour3D)
		{
			const double isolineColor[] = {visData->GetColor2dIsolinesR(), visData->GetColor2dIsolinesG(), visData->GetColor2dIsolinesB()};
			auto* samples = vtkPolyData::SafeDownCast(scalar->GetProducer()->GetOutputDataObject(scalar->GetIndex()));
			if (samples == nullptr) return;
			vtkNew<vtkTrivialProducer> display;
			display->SetOutput(smoothSurfaceContour(*samples, *dataSource->GetVtkGrid(), dataSource->getScaleFactor(), *contourEntity));
			AddSurfaceContourNode(display->GetOutputPort(), parent, visData->GetShow2dIsolines(), isolineColor);
			return;
		}

		vtkNew<vtkBandedPolyDataContourFilter> bf;
		bf->SetInputConnection(scalar);
		bf->SetGenerateContourEdges(visData->GetShow2dIsolines());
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

		vtkNew<vtkPolyDataMapper> vectorFieldMapper;
		vectorFieldMapper->SetInputConnection(bf->GetOutputPort());
		SetColouring(vectorFieldMapper);
		vectorFieldMapper->UseLookupTableScalarRangeOn();
		vectorFieldMapper->SetScalarModeToUseCellData();

		vtkNew<vtkActor> vectorFieldActor;
		vectorFieldActor->SetMapper(vectorFieldMapper);

		osg::Node* cutNode = VTKActorToOSG(vectorFieldActor);
		dynamic_cast<osg::Switch*>(parent)->addChild(cutNode);
	}
	else if (visData->GetSelectedVisType() == PropertiesVisCartesianVector::VisualizationType::UNKNOWN)
	{
		throw std::invalid_argument("Unsuported vector visualization type");
	}
}

vtkAlgorithmOutput * VtkDriverVectorVolumeTime::SetScalarValues()
{
	const auto type = visData->GetSelectedVisType();
	if (   (type != PropertiesVisCartesianVector::VisualizationType::Contour2D &&
			type != PropertiesVisCartesianVector::VisualizationType::Contour3D)
		|| visData->GetSelectedVisComp() == PropertiesVisCartesianVector::VisualizationComponent::Abs)
	{
		vtkVectorNorm * vectorNorm = vtkVectorNorm::New();
		objectsToDelete.push_back(vectorNorm);
		
		if (dataConnection != nullptr) vectorNorm->SetInputConnection(dataConnection);
		else vectorNorm->SetInputData(dataSource->GetVtkGrid());

		vectorNorm->SetNormalize(false);
		vectorNorm->Update();
		scalarRange = vectorNorm->GetOutput()->GetScalarRange();
		return vectorNorm->GetOutputPort();
	}
	else if (visData->GetSelectedVisComp() == PropertiesVisCartesianVector::VisualizationComponent::UNKNOWN)
	{
		throw std::invalid_argument("Unsupported visualization component");
	}
	else
	{
		vtkExtractVectorComponents* vectorComponent = vtkExtractVectorComponents::New();
		objectsToDelete.push_back(vectorComponent);

		if (dataConnection != nullptr) vectorComponent->SetInputConnection(dataConnection);
		else vectorComponent->SetInputData(dataSource->GetVtkGrid());

		vectorComponent->SetExtractToFieldData(false);
		vectorComponent->Update();

		if (visData->GetSelectedVisComp() == PropertiesVisCartesianVector::VisualizationComponent::X)
		{
			scalarRange = vectorComponent->GetOutput(0)->GetScalarRange();
			return vectorComponent->GetOutputPort(0);
		}
		else if (visData->GetSelectedVisComp() == PropertiesVisCartesianVector::VisualizationComponent::Y)
		{
			scalarRange = vectorComponent->GetOutput(1)->GetScalarRange();
			return vectorComponent->GetOutputPort(1);
		}
		else
		{
			scalarRange = vectorComponent->GetOutput(2)->GetScalarRange();
			return vectorComponent->GetOutputPort(2);
		}
	}
	return nullptr;
}

void VtkDriverVectorVolumeTime::AddNodeVectors(vtkAlgorithmOutput *input, osg::Node* parent)
{
	vtkNew<vtkMaskPoints> downSampling;
	downSampling->SetInputConnection(input);
	downSampling->SetMaximumNumberOfPoints(std::max(1, visData->getMaxArrows()));
	downSampling->RandomModeOn();
	downSampling->SetRandomModeType(5);
	downSampling->Update();

	vtkNew<vtkPolyDataMapper> vectorFieldMapper;
	vtkNew<vtkGlyph3D> glyph;
	vtkNew<vtkHedgeHog> hedgehog;

	if (   visData->GetSelectedArrowType() == PropertiesVisCartesianVector::VisualizationArrowType::ARROW_FLAT
		|| visData->GetSelectedArrowType() == PropertiesVisCartesianVector::VisualizationArrowType::ARROW_SHADED)
	{
		glyph->SetSourceConnection(GetArrowSource());
		glyph->SetInputConnection(downSampling->GetOutputPort());
		glyph->ScalingOn();
		glyph->SetColorModeToColorByScalar();
		glyph->SetScaleModeToScaleByScalar();
		glyph->SetVectorModeToUseVector();
		double normalization = std::abs(scalarRange[1]);

		double dx = dataSource->GetVtkGrid()->GetBounds()[1] - dataSource->GetVtkGrid()->GetBounds()[0];
		double dy = dataSource->GetVtkGrid()->GetBounds()[3] - dataSource->GetVtkGrid()->GetBounds()[2];
		double dz = dataSource->GetVtkGrid()->GetBounds()[5] - dataSource->GetVtkGrid()->GetBounds()[4];

		double pointRadius = 0.1 * sqrt(dx * dx + dy * dy + dz * dz);

		if (normalization != 0)
		{
			glyph->SetScaleFactor(pointRadius * visData->GetArrowScale() * dataSource->getScaleFactor() / normalization);
		}
		else
		{
			glyph->SetScaleFactor(pointRadius * visData->GetArrowScale() * dataSource->getScaleFactor());
		}
		glyph->OrientOn();
		glyph->Update();

		vectorFieldMapper->SetInputConnection(glyph->GetOutputPort());
	}
	else if (visData->GetSelectedArrowType() == PropertiesVisCartesianVector::VisualizationArrowType::HEDGHEHOG)
	{
		hedgehog->SetInputConnection(downSampling->GetOutputPort());
		hedgehog->SetVectorModeToUseVector();
		double normalization = std::abs(scalarRange[1]);

		double dx = dataSource->GetVtkGrid()->GetBounds()[1] - dataSource->GetVtkGrid()->GetBounds()[0];
		double dy = dataSource->GetVtkGrid()->GetBounds()[3] - dataSource->GetVtkGrid()->GetBounds()[2];
		double dz = dataSource->GetVtkGrid()->GetBounds()[5] - dataSource->GetVtkGrid()->GetBounds()[4];

		double pointRadius = 0.1 * sqrt(dx * dx + dy * dy + dz * dz);

		if (normalization != 0)
		{
			hedgehog->SetScaleFactor(pointRadius * visData->GetArrowScale() * dataSource->getScaleFactor() / normalization);
		}
		else
		{
			hedgehog->SetScaleFactor(pointRadius * visData->GetArrowScale() * dataSource->getScaleFactor());
		}
		hedgehog->Update();

		vectorFieldMapper->SetInputConnection(hedgehog->GetOutputPort());
	}
	else
	{
		assert(0); // Unknown arrow type
	}

	SetColouring(vectorFieldMapper);
	vectorFieldMapper->UseLookupTableScalarRangeOn();
	vectorFieldMapper->SetScalarModeToUsePointData();
	vectorFieldMapper->SetColorModeToMapScalars();

	vtkNew<vtkActor> vectorFieldActor;
	vectorFieldActor->SetMapper(vectorFieldMapper);

	osg::Node* cutNode = VTKActorToOSG(vectorFieldActor);
	dynamic_cast<osg::Switch*>(parent)->addChild(cutNode);
}

void VtkDriverVectorVolumeTime::setProperties(EntityVis2D3D *visEntity) 
{
	DeletePropertyData();
	VtkDriverWithScaling::setProperties(visEntity);
	contourEntity = visEntity;
	planeData = new PropertyBundleDataHandlePlane(visEntity);
	visData = new PropertyBundleDataHandleVisVectorVolumeTime(visEntity);
}

int VtkDriverVectorVolumeTime::getDataDimension(vtkAlgorithmOutput* connection)
{
	if (!connection || !connection->GetProducer())
	{
		return -1;
	}

	vtkAlgorithm* producer = connection->GetProducer();
	producer->Update();

	vtkDataObject* dataObject =
		producer->GetOutputDataObject(connection->GetIndex());

	vtkDataSet* dataSet = vtkDataSet::SafeDownCast(dataObject);

	if (!dataSet || dataSet->GetNumberOfCells() == 0)
	{
		return -1;
	}

	return dataSet->GetCell(0)->GetCellDimension();
}
