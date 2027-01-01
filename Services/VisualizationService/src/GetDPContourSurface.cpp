// @otlicense
// File: GetDPContourSurface.cpp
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

#include "DataSourceUnstructuredMesh.h"
#include "VtkSurfaceContourSampling.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityMeshTetData.h"
#include "OTModelEntities/EntityMeshTetFace.h"
#include "OTModelEntities/EntityMeshTetFaceData.h"
#include "OTModelEntities/EntityMeshTetItem.h"
#include "OTModelEntities/EntityMeshTetNodes.h"
#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesDouble.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesEntityList.h"
#include "OTServiceFoundation/ApplicationBase.h"
#include "OTServiceFoundation/UiComponent.h"

#include <vtkCellData.h>
#include <vtkMath.h>
#include <vtkCellDataToPointData.h>
#include <vtkCleanPolyData.h>
#include <vtkDoubleArray.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkStaticPointLocator.h>
#include <vtkTriangle.h>
#include <vtkUnsignedCharArray.h>

#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace {

constexpr const char* prescribedPotential = "Electrostatic Potential";
constexpr const char* conductorContact = "ConductorContact";

// Gmsh orders triangle nodes by corners, oriented edges (01, 12, 20), then interior.
std::array<double, 10> triangleWeights(int order, double a, double b, double c)
{
	if (order == 1) return {a, b, c};
	if (order == 2) return {a*(2*a-1), b*(2*b-1), c*(2*c-1), 4*a*b, 4*b*c, 4*c*a};
	const auto corner = [](double x) { return x * (3*x-1) * (3*x-2) / 2; };
	const auto edge = [](double x, double y) { return 4.5 * x * y * (3*x-1); };
	return {corner(a), corner(b), corner(c), edge(a,b), edge(b,a), edge(b,c), edge(c,b),
		edge(c,a), edge(a,c), 27*a*b*c};
}

vtkIdType adjacentCell(vtkUnstructuredGrid& grid, vtkIdList& face, vtkIdList& cells)
{
	grid.GetCellNeighbors(-1, &face, &cells);
	// A PEC boundary has only an exterior cell. PEC-to-PEC contacts have none.
	if (cells.GetNumberOfIds() == 1) return cells.GetId(0);
	if (cells.GetNumberOfIds() != 2) return -1;

	// At a material interface use the cell inside the selected body.
	double a[3], b[3], c[3], normal[3];
	grid.GetPoint(face.GetId(0), a);
	grid.GetPoint(face.GetId(1), b);
	grid.GetPoint(face.GetId(2), c);
	vtkTriangle::ComputeNormal(a, b, c, normal);
	for (int i = 0; i < 2; ++i)
	{
		const auto id = cells.GetId(i);
		vtkIdType count;
		const vtkIdType* ids;
		grid.GetCellPoints(id, count, ids);
		for (vtkIdType j = 0; j < count; ++j)
		{
			if (face.IsId(ids[j]) >= 0) continue;
			double point[3];
			grid.GetPoint(ids[j], point);
			vtkMath::Subtract(point, a, point);
			if (vtkMath::Dot(normal, point) < 0.) return id;
		}
	}
	return -1;
}

} // namespace

void appendGetDPFace(vtkPolyData& body, EntityMeshTetTriangle& triangle, EntityMeshTetNodes& nodes, bool reverse)
{
	const int count = triangle.getNumberOfNodes();
	const int order = count == 3 ? 1 : count == 6 ? 2 : count == 10 ? 3 : 0;
	if (!order) return;

	// GetDP Depth starts at 1 and bisects each edge at every subsequent level.
	const int divisions = 1 << (order - 1);
	vtkIdType ids[5][5];
	for (int i = 0; i <= divisions; ++i)
	{
		for (int j = 0; j <= divisions - i; ++j)
		{
			const double b = double(i) / divisions;
			const double c = double(j) / divisions;
			const auto weights = triangleWeights(order, 1. - b - c, b, c);
			double point[3] = {};
			for (int k = 0; k < count; ++k)
			{
				const auto node = triangle.getNode(k);
				point[0] += weights[k] * nodes.getNodeCoordX(node);
				point[1] += weights[k] * nodes.getNodeCoordY(node);
				point[2] += weights[k] * nodes.getNodeCoordZ(node);
			}
			ids[i][j] = body.GetPoints()->InsertNextPoint(point);
		}
	}
	auto add = [&](vtkIdType a, vtkIdType b, vtkIdType c) {
		const vtkIdType face[] = {a, reverse ? c : b, reverse ? b : c};
		body.GetPolys()->InsertNextCell(3, face);
	};
	for (int i = 0; i < divisions; ++i)
	{
		for (int j = 0; j < divisions - i; ++j)
		{
			add(ids[i][j], ids[i+1][j], ids[i][j+1]);
			if (i+j+1 < divisions) add(ids[i+1][j], ids[i+1][j+1], ids[i][j+1]);
		}
	}
}

vtkSmartPointer<vtkPolyData> sampleGetDPSurface(vtkUnstructuredGrid& grid, vtkPolyData& body)
{
	auto surface = vtkSmartPointer<vtkPolyData>::New();
	auto* potential = grid.GetPointData()->GetScalars();
	auto* field = grid.GetCellData()->GetVectors();
	// A prescribed potential also applies to contacts between conductors,
	// even where no field tetrahedron exists. Merge the per-face vertices
	// so the contour renderer can compute normals across shared edges.
	auto* boundaryValue = body.GetFieldData()->GetArray(prescribedPotential);
	if (potential && !field && boundaryValue)
	{
		vtkNew<vtkCleanPolyData> clean;
		clean->SetInputData(&body);
		clean->SetTolerance(0.);
		clean->Update();
		surface = clean->GetOutput();
		vtkNew<vtkDoubleArray> values;
		values->SetName("PointScalar");
		values->SetNumberOfTuples(surface->GetNumberOfPoints());
		values->FillComponent(0, boundaryValue->GetTuple1(0));
		surface->GetPointData()->SetScalars(values);
		return surface;
	}
	if ((!potential && !field) || !grid.GetNumberOfPoints()) return surface;

	vtkNew<vtkPoints> points;
	vtkNew<vtkCellArray> triangles;
	surface->SetPoints(points);
	surface->SetPolys(triangles);
	vtkNew<vtkDoubleArray> values;
	values->SetName("PointScalar");
	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("CellVector");
	vectors->SetNumberOfComponents(3);
	vtkNew<vtkStaticPointLocator> locator;
	locator->SetDataSet(&grid);
	locator->BuildLocator();
	// The visualization grid uses float coordinates. Require a matching face,
	// never interpolate across a gap or substitute a nearby tetrahedron.
	const double tolerance = grid.GetLength() * std::numeric_limits<float>::epsilon();
	std::unordered_map<vtkIdType, vtkIdType> pointMap;
	// Contact vertices must not participate in averaging the exterior field.
	std::map<std::array<float, 3>, vtkIdType> contactPoints;
	auto* contacts = body.GetCellData()->GetArray(conductorContact);
	vtkIdType triangle = 0;
	vtkNew<vtkIdList> face, cells;
	vtkIdType count;
	const vtkIdType* ids;
	auto* polys = body.GetPolys();
	for (polys->InitTraversal(); polys->GetNextCell(count, ids); ++triangle)
	{
		if (count != 3) continue;
		face->Reset();
		for (int i = 0; i < 3; ++i)
		{
			double point[3], distance2;
			body.GetPoint(ids[i], point);
			const auto id = locator->FindClosestPointWithinRadius(tolerance, point, distance2);
			if (id < 0 || face->IsId(id) >= 0) break;
			face->InsertNextId(id);
		}
		const auto cell = face->GetNumberOfIds() == 3 ? adjacentCell(grid, *face, *cells) : -1;
		vtkIdType corners[3];
		if (cell < 0)
		{
			if (!field || potential || !contacts || !contacts->GetTuple1(triangle)) continue;
			for (int i = 0; i < 3; ++i)
			{
				double p[3];
				body.GetPoint(ids[i], p);
				const std::array<float, 3> key = {float(p[0]), float(p[1]), float(p[2])};
				auto [it, inserted] = contactPoints.emplace(key, points->GetNumberOfPoints());
				if (inserted) points->InsertNextPoint(p);
				corners[i] = it->second;
			}
			triangles->InsertNextCell(3, corners);
			vectors->InsertNextTuple3(0., 0., 0.);
			continue;
		}
		for (int i = 0; i < 3; ++i)
		{
			const auto id = face->GetId(i);
			auto [it, inserted] = pointMap.emplace(id, points->GetNumberOfPoints());
			if (inserted)
			{
				points->InsertNextPoint(grid.GetPoint(id));
				if (potential) values->InsertNextValue(potential->GetTuple1(id));
			}
			corners[i] = it->second;
		}
		triangles->InsertNextCell(3, corners);
		if (field) vectors->InsertNextTuple(field->GetTuple(cell));
	}
	if (potential) surface->GetPointData()->SetScalars(values);
	if (!field || !triangles->GetNumberOfCells()) return surface;

	// Average only the selected boundary samples for the point-based contour renderer.
	surface->GetCellData()->SetVectors(vectors);
	vtkNew<vtkCellDataToPointData> toPoints;
	toPoints->SetInputData(surface);
	toPoints->Update();
	return vtkPolyData::SafeDownCast(toPoints->GetOutput());
}

bool collectGetDPGeometryItems(const std::string& meshName, const std::list<ot::EntityInformation>& children,
	TetMeshSnapshot& snapshot)
{
	const auto prefix = meshName + "/";
	bool hasBackground = false;
	for (const auto& child : children)
	{
		if (child.getEntityType() != "EntityMeshTetItem" || !child.getEntityName().starts_with(prefix)) continue;
		const auto path = child.getEntityName().substr(prefix.size());
		if (path == "Background" || path.starts_with("Background/"))
		{
			hasBackground = true;
			continue;
		}
		// Only the item references are needed for the combined boundary.
		snapshot.itemsByBody.emplace(child.getEntityID(), ot::UIDVersionPair{child.getEntityID(), child.getEntityVersion()});
	}
	return hasBackground && !snapshot.itemsByBody.empty();
}

namespace {

// Thermal and older electrostatic results have no stored mesh references.
bool resolveLegacyMesh(ot::ApplicationBase& application, EntityVis2D3D& result, TetMeshSnapshot& snapshot)
{
	const auto& name = result.getName();
	const auto bodyID = getSurfaceContourBody(result);
	const bool thermal = name.ends_with("/Results/Temperature/Volume") || name.ends_with("/Results/Heat Flow Density");
	if (!name.ends_with("/Results/Potential/Volume") && !name.ends_with("/Results/E-Field") &&
		!(thermal && bodyID == ot::invalidUID)) return false;
	ot::EntityInformation solverInfo;
	if (!ot::ModelServiceAPI::getEntityInformation(name.substr(0, name.rfind("/Results/")), solverInfo) ||
		solverInfo.getEntityType() != "EntitySolverGetDP") return false;

	std::unique_ptr<EntityBase> solver(ot::EntityAPI::readEntityFromEntityIDandVersion(solverInfo));
	if (!solver) return false;
	auto* mesh = dynamic_cast<EntityPropertiesEntityList*>(solver->getProperties().getProperty("Mesh"));
	if (!mesh) return false;

	const auto meshName = mesh->getValueName() + "/Mesh";
	ot::EntityInformation meshInfo;
	if (!ot::ModelServiceAPI::getEntityInformation(meshName, meshInfo)) return false;
	snapshot.mesh = {meshInfo.getEntityID(), meshInfo.getEntityVersion()};
	if (bodyID == ot::invalidUID)
	{
		std::list<ot::EntityInformation> children;
		ot::ModelServiceAPI::getEntityChildInformation(snapshot.mesh.first, children, true);
		if (!collectGetDPGeometryItems(meshName, children, snapshot)) return false;
	}
	else
	{
		ot::EntityInformation bodyInfo, itemInfo;
		if (!ot::ModelServiceAPI::getEntityInformation(bodyID, bodyInfo) ||
			!bodyInfo.getEntityName().starts_with("Geometry/") ||
			!ot::ModelServiceAPI::getEntityInformation(meshName + bodyInfo.getEntityName().substr(8), itemInfo)) return false;
		snapshot.itemsByBody.emplace(bodyID, ot::UIDVersionPair{itemInfo.getEntityID(), itemInfo.getEntityVersion()});
	}
	std::unique_ptr<EntityBase> meshEntity(ot::EntityAPI::readEntityFromEntityIDandVersion(meshInfo));
	auto* data = dynamic_cast<EntityMeshTetData*>(meshEntity.get());
	if (!data) return false;

	const ot::UID nodesID = data->getMeshNodesStorageId();
	const ot::UID facesID = data->getMeshFacesStorageId();
	application.prefetchDocumentsFromStorage(ot::UIDList{nodesID, facesID});
	snapshot.nodes = {nodesID, application.getPrefetchedEntityVersion(nodesID)};
	snapshot.faces = {facesID, application.getPrefetchedEntityVersion(facesID)};
	return true;
}

} // namespace

vtkSmartPointer<vtkPolyData> loadGetDPBody(const TetMeshSnapshot& snapshot, ot::UID bodyID,
	const std::function<std::unique_ptr<EntityBase>(ot::UIDVersionPair)>& read,
	const std::function<void(const ot::UIDVersionPairList&)>& prefetch,
	const ot::UIDVersionPairList& otherItems)
{
	// The GetDP snapshot contains geometry items only. For the root selection
	// use their union, excluding shared interfaces by unsigned mesh face ID.
	const bool allBodies = bodyID == ot::invalidUID;
	ot::UIDVersionPairList items;
	if (allBodies)
	{
		for (const auto& [id, ref] : snapshot.itemsByBody) items.push_back(ref);
	}
	else if (const auto found = snapshot.itemsByBody.find(bodyID); found != snapshot.itemsByBody.end())
	{
		items.push_back(found->second);
	}
	if (items.empty()) return nullptr;

	auto refs = items;
	refs.push_back(snapshot.nodes);
	refs.push_back(snapshot.faces);
	prefetch(refs);
	std::vector<int> faceIDs;
	std::map<int, int> exterior;
	std::optional<double> potential;
	for (const auto& ref : items)
	{
		auto entity = read(ref);
		auto* item = dynamic_cast<EntityMeshTetItem*>(entity.get());
		if (!item) return nullptr;
		if (!allBodies)
		{
			auto* value = dynamic_cast<EntityPropertiesDouble*>(item->getProperties().getProperty(prescribedPotential, "Solver"));
			if (value) potential = value->getValue();
		}
		for (size_t i = 0; i < item->getNumberFaces(); ++i)
		{
			const int face = item->getFaceId(i);
			if (!allBodies) faceIDs.push_back(face);
			else if (!exterior.emplace(std::abs(face), face).second) exterior[std::abs(face)] = 0;
		}
	}
	for (const auto& [id, face] : exterior)
		if (face != 0) faceIDs.push_back(face);

	auto nodeEntity = read(snapshot.nodes);
	auto faceEntity = read(snapshot.faces);
	auto* nodes = dynamic_cast<EntityMeshTetNodes*>(nodeEntity.get());
	auto* faces = dynamic_cast<EntityMeshTetFaceData*>(faceEntity.get());
	if (!nodes || !faces) return nullptr;

	// Older results have no stored contact list. Only those need a neighbour lookup.
	std::set<int> legacyContacts;
	if (!snapshot.pecContactFaces && potential && !otherItems.empty())
	{
		// Shared face IDs identify contacts even when some vertices are absent
		// from the field mesh. Never fill unrelated gaps in the solver output.
		prefetch(otherItems);
		for (const auto& ref : otherItems)
		{
			auto entity = read(ref);
			auto* other = dynamic_cast<EntityMeshTetItem*>(entity.get());
			if (!other) continue;
			auto* value = dynamic_cast<EntityPropertiesDouble*>(other->getProperties().getProperty(prescribedPotential, "Solver"));
			if (!value || value->getValue() != *potential) continue;
			for (size_t j = 0; j < other->getNumberFaces(); ++j)
				legacyContacts.insert(std::abs(other->getFaceId(j)));
		}
	}
	const auto& contactFaces = snapshot.pecContactFaces ? *snapshot.pecContactFaces : legacyContacts;

	// Fetch only the faces of the selected mesh item, using their stored versions.
	const auto& index = faces->getMeshFaceStorageIds();
	ot::UIDVersionPairList selected;
	for (int face : faceIDs)
	{
		auto it = index.find(std::abs(face));
		if (it == index.end()) return nullptr;
		selected.push_back(it->second);
	}
	prefetch(selected);
	auto body = vtkSmartPointer<vtkPolyData>::New();
	vtkNew<vtkPoints> points;
	points->SetDataTypeToDouble();
	vtkNew<vtkCellArray> triangles;
	body->SetPoints(points);
	body->SetPolys(triangles);
	vtkNew<vtkUnsignedCharArray> contacts;
	contacts->SetName(conductorContact);
	size_t i = 0;
	for (const auto& [id, version] : selected)
	{
		auto entity = read({id, version});
		auto* face = dynamic_cast<EntityMeshTetFace*>(entity.get());
		if (!face) return nullptr;
		const bool reverse = faceIDs[i] < 0;
		const bool contact = contactFaces.contains(std::abs(faceIDs[i]));
		++i;
		for (size_t j = 0; j < face->getNumberTriangles(); ++j)
			appendGetDPFace(*body, face->getTriangle(j), *nodes, reverse);
		if (!contactFaces.empty())
			while (contacts->GetNumberOfTuples() < triangles->GetNumberOfCells()) contacts->InsertNextValue(contact);
	}
	if (!contactFaces.empty()) body->GetCellData()->AddArray(contacts);
	// Read the boundary condition from the same mesh item version as its faces.
	if (potential)
	{
		vtkNew<vtkDoubleArray> value;
		value->SetName(prescribedPotential);
		value->InsertNextValue(*potential);
		body->GetFieldData()->AddArray(value);
	}
	return body;
}

vtkPolyData* DataSourceUnstructuredMesh::GetSolverSurface(ot::ApplicationBase& application, EntityVis2D3D& result)
{
	const auto bodyID = getSurfaceContourBody(result);
	TetMeshSnapshot legacy;
	const auto* snapshot = &tetMeshSnapshot;
	if (snapshot->mesh == ot::invalidUIDVersion)
	{
		if (!resolveLegacyMesh(application, result, legacy)) return nullptr;
		snapshot = &legacy;
	}

	const auto item = snapshot->itemsByBody.find(bodyID);
	const bool allBodies = bodyID == ot::invalidUID;
	if (allBodies && snapshot->itemsByBody.empty()) return nullptr;
	const auto version = allBodies ? snapshot->mesh :
		(item == snapshot->itemsByBody.end() ? ot::invalidUIDVersion : item->second);
	if (version != ot::invalidUIDVersion && solverSurface &&
		snapshot->mesh == solverMeshVersion && version == solverSelectionVersion)
		return solverSurface;

	ot::UIDVersionPairList otherItems;
	if (hasCellVector && !snapshot->pecContactFaces && item != snapshot->itemsByBody.end())
	{
		if (snapshot == &legacy)
		{
			std::list<ot::EntityInformation> children;
			ot::ModelServiceAPI::getEntityChildInformation(snapshot->mesh.first, children, true);
			for (const auto& child : children)
				if (child.getEntityType() == "EntityMeshTetItem" && child.getEntityID() != item->second.first)
					otherItems.emplace_back(child.getEntityID(), child.getEntityVersion());
		}
		else
		{
			for (const auto& [id, ref] : snapshot->itemsByBody)
				if (id != bodyID) otherItems.push_back(ref);
		}
	}
	auto body = loadGetDPBody(*snapshot, bodyID, [](ot::UIDVersionPair ref) {
		return std::unique_ptr<EntityBase>(ot::EntityAPI::readEntityFromEntityIDandVersion(ref.first, ref.second));
	}, [](const ot::UIDVersionPairList& refs) {
		DataBase::instance().prefetchDocumentsFromStorage(refs);
	}, otherItems);
	if (!body)
	{
		if (snapshot == &legacy) return nullptr;
		// An empty surface prevents the drivers from falling back to current geometry.
		if (auto* ui = application.getUiComponent())
			ui->displayMessage("3D Contour: the selected body is unavailable in the original result mesh.\n");
		solverSurface = vtkSmartPointer<vtkPolyData>::New();
		solverSelectionVersion = ot::invalidUIDVersion;
		return solverSurface;
	}

	solverSurface = sampleGetDPSurface(*vtkGrid, *body);
	if (snapshot == &legacy && allBodies && !solverSurface->GetNumberOfPolys())
	{
		solverSurface = nullptr;
		return nullptr;
	}
	if (allBodies && solverSurface->GetNumberOfPolys() > 0)
	{
		// Keep the indexed contour renderer available for the combined surface.
		vtkNew<vtkPolyDataNormals> normals;
		normals->SetInputData(solverSurface);
		normals->ComputePointNormalsOn();
		normals->SplittingOn();
		normals->SetFeatureAngle(30.);
		normals->ConsistencyOff();
		normals->Update();
		solverSurface = normals->GetOutput();
	}
	solverMeshVersion = snapshot->mesh;
	solverSelectionVersion = version;
	return solverSurface;
}
