// @otlicense
// File: VtkSurfaceContourSampling.cpp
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

#include "VtkSurfaceContourSampling.h"

#include "OTCADEntities/EntityGeometry.h"
#include "OTCommunication/ActionTypes.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityMeshCartesian.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntitySolverOpenEMS.h"
#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesEntityList.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"
#include "OTServiceFoundation/ApplicationBase.h"
#include "OTServiceFoundation/ModelComponent.h"

#include <vtkAdaptiveSubdivisionFilter.h>
#include <vtkAlgorithm.h>
#include <vtkAlgorithmOutput.h>
#include <vtkCellArray.h>
#include <vtkCellDataToPointData.h>
#include <vtkClipPolyData.h>
#include <vtkCleanPolyData.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkDataSet.h>
#include <vtkPointData.h>
#include <vtkGeometryFilter.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkProbeFilter.h>
#include <vtkRectilinearGrid.h>
#include <vtkThreshold.h>
#include <vtkTriangleFilter.h>
#include <vtkTrivialProducer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numeric>
#include <set>

namespace {

std::vector<std::pair<ot::UID, ot::UID>> getVersions(const std::list<ot::EntityInformation>& entities)
{
	std::vector<std::pair<ot::UID, ot::UID>> versions;
	versions.reserve(entities.size());
	for (const auto& item : entities)
	{
		versions.emplace_back(item.getEntityID(), item.getEntityVersion());
	}
	std::sort(versions.begin(), versions.end());
	return versions;
}

ot::UIDList getFacetIDs(ot::ApplicationBase& application, const std::list<ot::EntityInformation>& geometryInfo)
{
	application.prefetchDocumentsFromStorage(geometryInfo);

	ot::UIDList facetIDs;
	for (const auto& item : geometryInfo)
	{
		std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(item.getEntityID(), item.getEntityVersion()));
		auto* geometry = dynamic_cast<EntityGeometry*>(entity.get());
		if (geometry != nullptr)
		{
			geometry->addPrefetchingRequirementsForFacets(facetIDs);
		}
	}
	return facetIDs;
}

void appendBodyFacets(ot::ApplicationBase& application, const std::list<ot::EntityInformation>& facetInfo, vtkPolyData& surface)
{
	application.prefetchDocumentsFromStorage(facetInfo);

	for (const auto& item : facetInfo)
	{
		if (item.getEntityID() == ot::invalidUID || item.getEntityVersion() == ot::invalidUID)
		{
			continue;
		}

		std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(item.getEntityID(), item.getEntityVersion()));
		auto* facets = dynamic_cast<EntityFacetData*>(entity.get());
		if (facets == nullptr)
		{
			continue;
		}

		auto& nodes = facets->getNodeVector();
		const vtkIdType offset = surface.GetNumberOfPoints();
		for (auto& node : nodes)
		{
			surface.GetPoints()->InsertNextPoint(node.getCoord(0), node.getCoord(1), node.getCoord(2));
		}

		for (auto& triangle : facets->getTriangleList())
		{
			const auto a = triangle.getNode(0);
			const auto b = triangle.getNode(1);
			const auto c = triangle.getNode(2);
			if (a < nodes.size() && b < nodes.size() && c < nodes.size())
			{
				const vtkIdType ids[] = {offset + static_cast<vtkIdType>(a), offset + static_cast<vtkIdType>(b), offset + static_cast<vtkIdType>(c)};
				surface.GetPolys()->InsertNextCell(3, ids);
			}
		}
	}
}

vtkSmartPointer<vtkPolyData> removeDuplicateFacets(vtkPolyData& surface)
{
	vtkNew<vtkCleanPolyData> clean;
	clean->SetInputData(&surface);
	clean->ConvertPolysToLinesOff();
	clean->ConvertLinesToPointsOff();
	clean->Update();

	auto* mesh = clean->GetOutput();
	auto* triangles = mesh->GetPolys();
	vtkNew<vtkCellArray> uniqueFacets;
	std::set<std::array<vtkIdType, 3>> seen;
	vtkIdType count;
	const vtkIdType* ids;
	for (triangles->InitTraversal(); triangles->GetNextCell(count, ids);)
	{
		if (count != 3)
		{
			continue;
		}

		std::array<vtkIdType, 3> key = {ids[0], ids[1], ids[2]};
		std::sort(key.begin(), key.end());
		if (key[0] != key[1] && key[1] != key[2] && seen.insert(key).second)
		{
			uniqueFacets->InsertNextCell(count, ids);
		}
	}

	auto result = vtkSmartPointer<vtkPolyData>::New();
	result->SetPoints(mesh->GetPoints());
	result->SetPolys(uniqueFacets);
	return result;
}

vtkSmartPointer<vtkPolyData> clipSurface(vtkPolyData& surface, const double bounds[6], const double tolerance[3])
{
	vtkSmartPointer<vtkPolyData> clipped = &surface;
	for (int axis = 0; axis < 3; ++axis)
	{
		for (int side = 0; side < 2; ++side)
		{
			double origin[3] = {};
			double normal[3] = {};
			origin[axis] = bounds[2 * axis + side] + (side == 0 ? -tolerance[axis] : tolerance[axis]);
			normal[axis] = side == 0 ? -1.0 : 1.0;

			vtkNew<vtkPlane> plane;
			plane->SetOrigin(origin);
			plane->SetNormal(normal);

			vtkNew<vtkClipPolyData> clip;
			clip->SetInputData(clipped);
			clip->SetClipFunction(plane);
			// Keep facets lying exactly on the boundary of the dump.
			clip->InsideOutOn();
			clip->Update();
			clipped = clip->GetOutput();
			if (clipped->GetNumberOfPolys() == 0)
			{
				return clipped;
			}
		}
	}
	return clipped;
}

ot::EntityInformation getSolverMeshInfo(const EntityVis2D3D& visEntity)
{
	const std::string resultFolder = "/Results/3D Results/";
	const auto folderPosition = visEntity.getName().rfind(resultFolder);
	if (folderPosition == std::string::npos)
	{
		return {};
	}

	ot::EntityInformation solverInfo;
	if (!ot::ModelServiceAPI::getEntityInformation(visEntity.getName().substr(0, folderPosition), solverInfo))
	{
		return {};
	}

	std::unique_ptr<EntityBase> solver(ot::EntityAPI::readEntityFromEntityIDandVersion(solverInfo.getEntityID(), solverInfo.getEntityVersion()));
	auto* openEMSSolver = dynamic_cast<EntitySolverOpenEMS*>(solver.get());
	if (openEMSSolver == nullptr)
	{
		return {};
	}

	auto* meshProperty = dynamic_cast<EntityPropertiesEntityList*>(openEMSSolver->getProperties().getProperty("Mesh"));
	ot::EntityInformation meshInfo;
	if (meshProperty == nullptr || !ot::ModelServiceAPI::getEntityInformation(meshProperty->getValueName(), meshInfo))
	{
		return {};
	}

	std::unique_ptr<EntityBase> mesh(ot::EntityAPI::readEntityFromEntityIDandVersion(meshInfo.getEntityID(), meshInfo.getEntityVersion()));
	auto* cartesianMesh = dynamic_cast<EntityMeshCartesian*>(mesh.get());
	ot::EntityInformation meshDataInfo;
	if (cartesianMesh == nullptr || !cartesianMesh->getMeshValid() ||
		!ot::ModelServiceAPI::getEntityInformation(cartesianMesh->getMeshDataStorageId(), meshDataInfo))
	{
		return {};
	}

	return meshDataInfo;
}

bool extendToMeshBoundary(const std::vector<double>& lines, vtkDataArray& coordinates, double scale,
	double tolerance, double bounds[2])
{
	if (lines.size() < 2)
	{
		return false;
	}

	// Verify that the dump coordinates are cell centres of this simulation mesh.
	// An older result can still exist after the solver's mesh has been changed.
	size_t cell = 0;
	for (vtkIdType i = 0; i < coordinates.GetNumberOfTuples(); ++i)
	{
		const double coordinate = coordinates.GetComponent(i, 0) * scale;
		while (cell + 1 < lines.size() && std::midpoint(lines[cell], lines[cell + 1]) < coordinate - tolerance)
		{
			++cell;
		}
		if (cell + 1 == lines.size() || std::abs(std::midpoint(lines[cell], lines[cell + 1]) - coordinate) > tolerance)
		{
			return false;
		}
	}

	// A cropped or subsampled dump may omit the outermost cell.
	if (std::abs(bounds[0] - std::midpoint(lines[0], lines[1])) <= tolerance)
	{
		bounds[0] = lines.front();
	}
	if (std::abs(bounds[1] - std::midpoint(lines[lines.size() - 2], lines.back())) <= tolerance)
	{
		bounds[1] = lines.back();
	}
	return true;
}



vtkSmartPointer<vtkPolyData> subdivideSurface(vtkPolyData& surface, double edgeLength)
{
	vtkNew<vtkTriangleFilter> triangulate;
	triangulate->SetInputData(&surface);
	triangulate->Update();

	auto refined = vtkSmartPointer<vtkPolyData>(triangulate->GetOutput());
	constexpr vtkIdType triangleBudget = 500000;

	// VTK can stop splitting a triangle halfway through when its triangle
	// limit is reached. Run only passes that can fit even if every triangle
	// is split into four, so every pass preserves the whole surface.
	while (refined->GetNumberOfPolys() > 0 && refined->GetNumberOfPolys() <= triangleBudget / 4)
	{
		vtkNew<vtkAdaptiveSubdivisionFilter> subdivide;
		subdivide->SetInputData(refined);
		subdivide->SetMaximumEdgeLength(edgeLength);
		subdivide->SetMaximumNumberOfPasses(1);
		subdivide->Update();

		auto next = vtkSmartPointer<vtkPolyData>(subdivide->GetOutput());
		if (next->GetNumberOfPolys() <= refined->GetNumberOfPolys())
		{
			break;
		}
		refined = next;
	}
	return refined;
}

} // namespace

ot::UID getSurfaceContourBody(EntityVis2D3D& visEntity)
{
	PropertiesVisCartesianVector properties;
	auto* body = dynamic_cast<EntityPropertiesEntityList*>(visEntity.getProperties().getProperty(properties.GetNameContourBody(), "Contour"));
	return body == nullptr || body->getValueName() == body->getEntityContainerName() ? ot::invalidUID : body->getValueID();
}

vtkSmartPointer<vtkPolyData> loadContourBodyFacets(ot::ApplicationBase& application, const ot::EntityInformation& body)
{
	auto surface = vtkSmartPointer<vtkPolyData>::New();
	vtkNew<vtkPoints> points;
	points->SetDataTypeToDouble();
	surface->SetPoints(points);
	vtkNew<vtkCellArray> triangles;
	surface->SetPolys(triangles);

	const auto facetIDs = getFacetIDs(application, {body});
	if (!facetIDs.empty())
	{
		std::list<ot::EntityInformation> facetInfo;
		ot::ModelServiceAPI::getEntityInformation(facetIDs, facetInfo);
		appendBodyFacets(application, facetInfo, *surface);
	}
	return surface;
}

void SurfaceContourCache::clear()
{
	m_geometryVersions.clear();
	m_facetIDs.clear();
	m_facetVersions.clear();
	m_meshVersion = {ot::invalidUID, ot::invalidUID};
	m_surface = nullptr;
	invalidateSamples();
}

void SurfaceContourCache::invalidateSamples()
{
	m_samples = nullptr;
}

vtkSmartPointer<vtkDataSet> prepareSurfaceContourField(vtkRectilinearGrid& grid, double scale, bool cellData)
{
	auto field = vtkSmartPointer<vtkRectilinearGrid>::New();
	field->ShallowCopy(&grid);
	vtkDataArray* axes[] = {grid.GetXCoordinates(), grid.GetYCoordinates(), grid.GetZCoordinates()};
	for (int axis = 0; axis < 3; ++axis)
	{
		vtkNew<vtkDoubleArray> coordinates;
		coordinates->SetNumberOfValues(axes[axis]->GetNumberOfTuples());
		for (vtkIdType i = 0; i < coordinates->GetNumberOfValues(); ++i)
		{
			coordinates->SetValue(i, axes[axis]->GetComponent(i, 0) * scale);
		}
		if (axis == 0) field->SetXCoordinates(coordinates);
		else if (axis == 1) field->SetYCoordinates(coordinates);
		else field->SetZCoordinates(coordinates);
	}

	if (cellData)
	{
		vtkNew<vtkCellDataToPointData> cellToPoint;
		cellToPoint->SetInputData(field);
		cellToPoint->Update();
		return vtkDataSet::SafeDownCast(cellToPoint->GetOutput());
	}
	return field.GetPointer();
}

vtkSmartPointer<vtkPolyData> SurfaceContourCache::getSamples(ot::ApplicationBase& application, EntityVis2D3D& visEntity,
	vtkRectilinearGrid& grid, const std::function<vtkSmartPointer<vtkDataSet>()>& prepareField)
{
	if (grid.GetDataDimension() != 3)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	const ot::UID bodyID = getSurfaceContourBody(visEntity);
	ot::UIDList bodyIDs;
	if (bodyID != ot::invalidUID)
	{
		bodyIDs.push_back(bodyID);
	}
	else
	{
		ot::JsonDocument request;
		request.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_GetAllGeometryEntities, request.GetAllocator()), request.GetAllocator());

		std::string response;
		application.getModelComponent()->sendMessage(false, request, response);
		ot::JsonDocument result;
		result.fromJson(response);
		bodyIDs = ot::json::getUInt64List(result, OT_ACTION_PARAM_MODEL_EntityIDList);
	}

	if (bodyIDs.empty())
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	std::list<ot::EntityInformation> geometryInfo;
	ot::ModelServiceAPI::getEntityInformation(bodyIDs, geometryInfo);
	auto geometryVersions = getVersions(geometryInfo);
	if (geometryVersions != m_geometryVersions)
	{
		m_facetIDs = getFacetIDs(application, geometryInfo);
		m_geometryVersions = std::move(geometryVersions);
		m_surface = nullptr;
		invalidateSamples();
	}

	std::list<ot::EntityInformation> facetInfo;
	if (!m_facetIDs.empty())
	{
		ot::ModelServiceAPI::getEntityInformation(m_facetIDs, facetInfo);
	}
	auto facetVersions = getVersions(facetInfo);
	if (m_surface == nullptr || m_facetVersions != facetVersions)
	{
		vtkNew<vtkPoints> points;
		points->SetDataTypeToDouble();
		vtkNew<vtkCellArray> triangles;
		m_surface = vtkSmartPointer<vtkPolyData>::New();
		m_surface->SetPoints(points);
		m_surface->SetPolys(triangles);
		appendBodyFacets(application, facetInfo, *m_surface);
		m_facetVersions = std::move(facetVersions);
		invalidateSamples();
	}
	if (m_surface->GetNumberOfPolys() == 0)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	const auto meshInfo = getSolverMeshInfo(visEntity);
	const auto meshVersion = std::make_pair(meshInfo.getEntityID(), meshInfo.getEntityVersion());
	if (m_samples != nullptr && m_meshVersion == meshVersion)
	{
		return m_samples;
	}

	auto preparedField = prepareField();
	if (preparedField == nullptr)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	std::unique_ptr<EntityBase> mesh;
	if (meshVersion.first != ot::invalidUID && meshVersion.second != ot::invalidUID)
	{
		mesh.reset(ot::EntityAPI::readEntityFromEntityIDandVersion(meshVersion.first, meshVersion.second));
	}

	vtkNew<vtkTrivialProducer> field;
	field->SetOutput(preparedField);
	auto samples = sampleSurfaceContour(*m_surface, field->GetOutputPort(), grid, dynamic_cast<EntityMeshCartesianData*>(mesh.get()));
	if (samples->GetNumberOfPolys() > 0)
	{
		vtkNew<vtkPolyDataNormals> normals;
		normals->SetInputData(samples);
		normals->ComputePointNormalsOn();
		normals->SplittingOn();
		normals->SetFeatureAngle(30.0);
		normals->ConsistencyOff();
		normals->Update();
		samples = normals->GetOutput();
	}
	m_meshVersion = meshVersion;
	m_samples = samples;
	return samples;
}

vtkSmartPointer<vtkPolyData> sampleSurfaceContour(vtkPolyData& surface, vtkAlgorithmOutput* field,
	vtkRectilinearGrid& grid, EntityMeshCartesianData* mesh)
{
	if (surface.GetNumberOfPolys() == 0 || grid.GetDataDimension() != 3)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	auto* producer = field->GetProducer();
	producer->Update();
	auto* fieldData = vtkDataSet::SafeDownCast(producer->GetOutputDataObject(field->GetIndex()));
	if (fieldData == nullptr || fieldData->GetNumberOfCells() == 0 ||
		fieldData->GetNumberOfPoints() != grid.GetNumberOfPoints())
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	double bounds[6];
	fieldData->GetBounds(bounds);
	int dimensions[3];
	grid.GetDimensions(dimensions);
	double edgeLength = std::numeric_limits<double>::max();
	double tolerance[3];
	double samplingInset[3];
	vtkDataArray* coordinates[] = {grid.GetXCoordinates(), grid.GetYCoordinates(), grid.GetZCoordinates()};
	for (int axis = 0; axis < 3; ++axis)
	{
		const double extent = bounds[2 * axis + 1] - bounds[2 * axis];
		edgeLength = std::min(edgeLength, extent / (dimensions[axis] - 1));
		const double magnitude = std::max({std::abs(bounds[2 * axis]), std::abs(bounds[2 * axis + 1]), extent});
		samplingInset[axis] = std::min(extent * 0.25, 16.0 * std::numeric_limits<double>::epsilon() * magnitude);
		// Coordinates stored as floats can round a nominally coincident CAD face outside the dump.
		const double storedPrecision = coordinates[axis]->GetDataType() == VTK_FLOAT
			? 2.0 * std::numeric_limits<float>::epsilon() * magnitude : samplingInset[axis];
		tolerance[axis] = std::min(extent * 0.25, storedPrecision);
	}

	double clipBounds[6];
	std::copy_n(bounds, 6, clipBounds);
	double gridBounds[6];
	grid.GetBounds(gridBounds);
	for (int axis = 0; axis < 3; ++axis)
	{
		const int min = 2 * axis;
		const std::vector<double>* meshLines = nullptr;
		if (mesh != nullptr)
		{
			const std::vector<double>* axes[] = {&mesh->getMeshLinesX(), &mesh->getMeshLinesY(), &mesh->getMeshLinesZ()};
			meshLines = axes[axis];
		}

		if (meshLines != nullptr && meshLines->size() >= 2)
		{
			const double scale = (bounds[min + 1] - bounds[min]) / (gridBounds[min + 1] - gridBounds[min]);
			// openEMS receives mesh lines as decimal numbers with 12 significant digits.
			const double meshMagnitude = std::max(std::abs(meshLines->front()), std::abs(meshLines->back()));
			const double meshTolerance = std::max(tolerance[axis], 1e-11 * meshMagnitude);
			if (extendToMeshBoundary(*meshLines, *coordinates[axis], scale, meshTolerance, clipBounds + min))
			{
				tolerance[axis] = meshTolerance;
			}
		}
	}

	auto uniqueSurface = removeDuplicateFacets(surface);
	auto clipped = clipSurface(*uniqueSurface, clipBounds, tolerance);
	if (clipped->GetNumberOfPolys() == 0)
	{
		return clipped;
	}

	auto displaySurface = subdivideSurface(*clipped, edgeLength);

	// The prepared field has the original rectilinear grid's point order.
	// Sample its point data in dump coordinates with the rectilinear locator.
	vtkNew<vtkRectilinearGrid> sampleField;
	sampleField->CopyStructure(&grid);
	sampleField->GetPointData()->ShallowCopy(fieldData->GetPointData());

	// Keep the CAD positions for rendering. Move query points on the edge
	// just inside the dump, since the upper grid boundary is excluded.
	vtkNew<vtkPoints> samplePoints;
	samplePoints->SetDataTypeToDouble();
	samplePoints->SetNumberOfPoints(displaySurface->GetNumberOfPoints());
	for (vtkIdType i = 0; i < displaySurface->GetNumberOfPoints(); ++i)
	{
		double point[3];
		displaySurface->GetPoint(i, point);
		for (int axis = 0; axis < 3; ++axis)
		{
			const int min = 2 * axis;
			const double fraction = (point[axis] - bounds[min]) / (bounds[min + 1] - bounds[min]);
			const double position = std::lerp(gridBounds[min], gridBounds[min + 1], fraction);
			point[axis] = std::clamp(position, std::nextafter(gridBounds[min], gridBounds[min + 1]),
				std::nextafter(gridBounds[min + 1], gridBounds[min]));
		}
		samplePoints->SetPoint(i, point);
	}
	vtkNew<vtkPolyData> samplingSurface;
	samplingSurface->CopyStructure(displaySurface);
	samplingSurface->SetPoints(samplePoints);

	vtkNew<vtkProbeFilter> probe;
	probe->SetInputData(samplingSurface);
	probe->SetSourceData(sampleField);
	probe->Update();

	vtkNew<vtkPolyData> samples;
	samples->ShallowCopy(probe->GetOutput());
	samples->SetPoints(displaySurface->GetPoints());

	vtkNew<vtkThreshold> validSamples;
	validSamples->SetInputData(samples);
	validSamples->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, "vtkValidPointMask");
	validSamples->ThresholdByUpper(1.0);
	validSamples->AllScalarsOn();

	vtkNew<vtkGeometryFilter> geometry;
	geometry->SetInputConnection(validSamples->GetOutputPort());
	geometry->Update();

	return geometry->GetOutput();
}
