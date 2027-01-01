// @otlicense
// File: ModelBuilder.cpp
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

#include "ModelBuilder.h"
#include "MeshingRun.h"
#include <Message_ProgressIndicator.hxx>

#include "Properties.h"
#include "StepWidthManager.h"
#include "MaterialManager.h"
#include "Application.h"

#include "OTCADEntities/EntityGeometry.h"
#include "OTCADEntities/GeometryOperations.h"
#include "OTModelEntities/Database.h"
#include "OTModelEntities/EntityMaterial.h"
#include "OTModelEntities/TemplateDefaultManager.h"
#include "OTModelEntities/EntityAnnotation.h"
#include "OTModelEntities/EntityAnnotationData.h"

#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/UiComponent.h"

#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepAlgoAPI_BuilderAlgo.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Curve.hxx>
#include <Geom_Surface.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>

#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>

#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>

#include <BRepCheck_Analyzer.hxx>
#include <BRepCheck_Result.hxx>
#include <BRepCheck_ListOfStatus.hxx>
#include <BRepCheck_ListIteratorOfListOfStatus.hxx>
#include <BRepCheck_Status.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <Poly_Triangulation.hxx>
#include <Poly_Triangle.hxx>
#include <TopLoc_Location.hxx>
#include <TopAbs_Orientation.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <Poly_Array1OfTriangle.hxx>
#include <Bnd_Box.hxx>
#include <NCollection_UBTreeFiller.hxx>
#include <OSD_Parallel.hxx>
#include <gp_Sphere.hxx>
#include <Precision.hxx>
#include <optional>
#include <atomic>
#include <mutex>
#include <BRepTools.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <TopAbs_State.hxx>
#include <BRepLProp_SLProps.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Face.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <limits>

namespace
{
	class MeshProgress : public Message_ProgressIndicator
	{
		Standard_Boolean UserBreak() override { return MeshingRun::cancelled(); }
		void Show(const Message_ProgressScope&, Standard_Boolean) override {}
	};
}

ModelBuilder::~ModelBuilder()
{
	// Delete all the geometry entities
	for (auto entity : modelEntities)
	{
		delete entity;
	}

	modelEntities.clear();
	meshPriorities.clear();
	parentShapeName.clear();
	allShapeOverlaps.clear();
}

void ModelBuilder::buildModel(const std::string &meshName, std::list<EntityGeometry *> &geometryEntities, Properties &properties, StepWidthManager &stepWidthManager, MaterialManager &materialManager)
{
	// Check for materials if necessary
	if (properties.getCheckMaterial())
	{
		std::string error = checkMaterialAssignmentForShapes(geometryEntities);
		if (!error.empty()) throw error;

		error = checkMaterialAssignmentForBoundingSphere(properties);
		if (!error.empty()) throw error;
	}

	// Add bounding sphere if requested
	if (properties.getBoundingSphereRadius() > 0.0)
	{
		std::string error = addBoundingSphere(geometryEntities, properties, stepWidthManager);
		if (!error.empty()) throw error;
	}

	// Build the non-manifold model for meshing
	buildNonManifoldModel(meshName, geometryEntities, properties, materialManager, stepWidthManager);
}

std::string ModelBuilder::checkMaterialAssignmentForShapes(std::list<EntityGeometry *> &geometryEntities)
{
	std::string message;

	for (auto entity : geometryEntities)
	{
		MeshingRun::check();
		EntityPropertiesEntityList *material = dynamic_cast<EntityPropertiesEntityList*>(entity->getProperties().getProperty("Material"));

		bool materialError = (material == nullptr);

		if (!materialError)
		{
			if (application->getModelComponent()->getCurrentMaterialName(material).empty())
			{
				materialError = true;
			}
		}

		if (materialError)
		{
			message += "\n     " + entity->getName();
		}
	}

	if (!message.empty())
	{
		message = "\nERROR: No material has been defined for the following shapes:" + message + "\n";
	}

	return message;
}

std::string ModelBuilder::checkMaterialAssignmentForBoundingSphere(Properties &properties)
{
	std::string message;

	if (properties.getBoundingSphereRadius() > 0.0)
	{
		std::string material;

		if (properties.getBoundingSphereMaterial() != nullptr)
		{
			material = application->getModelComponent()->getCurrentMaterialName(properties.getBoundingSphereMaterial());
		}

		if (material.empty())
		{
			message = "\nERROR: No material has been assigned to the bounding sphere\n";
		}
	}

	return message;
}

std::string ModelBuilder::addBoundingSphere(std::list<EntityGeometry *> &geometryEntities, Properties &properties, StepWidthManager &stepWidthManager)
{
	std::string error;

	// Determine bounding box of geometry
	BoundingBox boundingBox = ot::GeometryOperations::getBoundingBox(geometryEntities);

	// Determine the sphere radius (consider whether the radius is specified in absolute or relative dimension)
	double sphereRadius = properties.getBoundingSphereRadius();

	if (!properties.getBoundingSphereAbsolute())
	{
		sphereRadius *= 0.5 * boundingBox.getDiagonal();
	}

	double minRadius = 1.1 * 0.5 * boundingBox.getDiagonal();  // The minimum radius is 10% larger than the bounding box radius

	if (sphereRadius < minRadius)
	{
		if (properties.getBoundingSphereAbsolute())
		{
			error = "ERROR: The radius of the bounding sphere is too small (minimum absolute radius is " + std::to_string(minRadius) + ")\n";
		}
		else
		{
			error = "ERROR: The radius of the bounding sphere is too small (minimum relative radius is " + std::to_string(2.0 * minRadius / boundingBox.getDiagonal()) + ")\n";
		}

		return error;
	}

	// Determine center of the sphere
	double xc{ 0.0 }, yc{ 0.0 }, zc{ 0.0 };
	boundingBox.getCenterPoint(xc, yc, zc);

	// Now we create the sphere 
	BRepPrimAPI_MakeSphere sphere(gp_Pnt(xc, yc, zc), sphereRadius);

	// Get the default color for the background sphere
	int valueR = TemplateDefaultManager::getTemplateDefaultManager()->getDefaultColor("Model", "Background sphere color", 0, 204);
	int valueG = TemplateDefaultManager::getTemplateDefaultManager()->getDefaultColor("Model", "Background sphere color", 1, 204);
	int valueB = TemplateDefaultManager::getTemplateDefaultManager()->getDefaultColor("Model", "Background sphere color", 2, 204);

	// Build the geometry entity
	EntityGeometry *backgroundSphere = new EntityGeometry(0, nullptr, nullptr, nullptr);

	backgroundSphere->setName("Geometry/Background");
	backgroundSphere->setBrep(sphere.Shape());

	EntityPropertiesDouble::createProperty( "Mesh",		"Mesh priority",											  -1e30, "", backgroundSphere->getProperties());
	EntityPropertiesDouble::createProperty( "Mesh",		"Maximum edge length", stepWidthManager.getBoundingSphereMeshStep(), "", backgroundSphere->getProperties());
	EntityPropertiesBoolean::createProperty("Mesh",		"Curvature refinement",										  false, "", backgroundSphere->getProperties());
	EntityPropertiesColor::createProperty(  "Appearance", "Color",								 { valueR, valueG, valueB }, "", backgroundSphere->getProperties());

	if (properties.getBoundingSphereMaterial() != nullptr)
	{
		EntityPropertiesEntityList *material = new EntityPropertiesEntityList(*properties.getBoundingSphereMaterial());
		material->setName("Material");

		backgroundSphere->getProperties().createProperty(material, "Solver");
	}

	EntityPropertiesSelection::createProperty("Mesh", "Mesh refinement", { "Global setting", "Local setting" }, "Local setting", "", backgroundSphere->getProperties());

	geometryEntities.push_back(backgroundSphere);

	return error;
}

void ModelBuilder::buildNonManifoldModel(const std::string &meshName, std::list<EntityGeometry *> &geometryEntities, Properties &properties, MaterialManager &materialManager, StepWidthManager& stepWidthManager)
{
	// First of all, perform a non-reg unite operation on all shapes
	TopTools_ListOfShape inputs;
	for (auto entity : geometryEntities)
	{
		inputs.Append(entity->getBrep());
	}

	BRepAlgoAPI_BuilderAlgo booleanOperation;

	booleanOperation.SetRunParallel(Standard_True);
	if (properties.getTolerance() > 0.0) booleanOperation.SetFuzzyValue(properties.getTolerance());

	auto start = std::chrono::steady_clock::now();
	auto reportPhase = [&](const std::string& phase) {
		if (!properties.getVerbose()) return;
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - start);
		application->getUiComponent()->displayMessage("\tTime: " + phase + ": " +
			std::to_string(elapsed.count()) + " ms\n");
		start = std::chrono::steady_clock::now();
	};

	booleanOperation.SetArguments(inputs);
	Handle(Message_ProgressIndicator) progress = new MeshProgress;
	MeshingRun::check();
	booleanOperation.Build(progress->Start());
	MeshingRun::check();
	reportPhase("CAD boolean operation");

	// Next, create geometry entities for all new (merged) shapes

	for (auto ent : geometryEntities)
	{
		MeshingRun::check();
		if (!booleanOperation.IsDeleted(ent->getBrep()))
		{
			// This shape still exists after the unite operation

			// Determine the mesh priority of the shape
			double meshPriority = getMeshPriority(ent, materialManager);

			createAllShapes(booleanOperation, meshName, ent, meshPriority);
		}
	}

	// Analyze shape overlaps
	analyzeOverlaps();

	// Resolve overlaps according to priorities
	if (properties.getUsePriorities())
	{
		resolveOverlaps();

		// Now, the entity list contains all shapes which are still present in the model where potential 
		// overlaps have been resolved according to the priorities.
		if (properties.getMergeShapes())
		{
			mergeShapesOfSameParent();
		}

		// Finally, we check whether a shape has one child only. In this case, the name of the shape is reset to the original parent name
		removeUnnecessaryHierarchies();
	}

	reportPhase("Shape creation, overlap resolution and merging");

	// Check all shapes for their ability to be meshed (e.g. check for near conincident faces)
	checkShapesForMeshing(meshName, stepWidthManager.getMaximumEdgeLength() * 0.1, properties.getVerbose());
	reportPhase("Geometry checks");

	// Now store all the newly created mesh model entities
	if (storeGeometry)
	{
		storeEntities();
	}

	// Check whether any unresolved overlaps are remaining
	if (allShapeOverlaps.size() > 0)
	{
		std::string message = "ERROR: Unresolved shape overlaps detected: \n";

		// Warn for shape overlaps
		for (auto overlap : allShapeOverlaps)
		{
			std::string line;
			for (auto shape : overlap)
			{
				if (!line.empty()) line += ", ";
				line += shape;
			}
			message += "  " + line + "\n";
		}

		throw message;
	}
}

void ModelBuilder::checkShapesForMeshing(const std::string& meshName, double minimumMeshSize, bool verbose)
{
	CheckTimes times;
	double warnings = 0.;
	double slowest = 0.;
	std::string slowestName;
	for (auto geometryEntity : modelEntities)
	{
		MeshingRun::check();
		double minEdgeLength = 1.0e-9;
		double minFaceArea = 1.0e-18;
		double minVolume = 1.0e-27;

		const auto start = std::chrono::steady_clock::now();
		auto report = checkShapeForVolumeMeshing(geometryEntity->getBrep(), minEdgeLength, minFaceArea,
			minVolume, minimumMeshSize, true, verbose ? &times : nullptr);
		const auto checked = std::chrono::steady_clock::now();
		if (verbose)
		{
			const double elapsed = std::chrono::duration<double, std::milli>(checked - start).count();
			if (elapsed > slowest)
			{
				slowest = elapsed;
				slowestName = geometryEntity->getName();
			}
		}
		std::cout << report.toString() << std::endl;

		if (!report.meshable)
		{
			EntityAnnotation* annotation = new EntityAnnotation(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

			for (const auto& p : report.diagnosticPoints)
			{
				const gp_Pnt& q = p.point;

				annotation->addPoint(q.X(), q.Y(), q.Z(), 1.0, 0.0, 0.0);
			}

			for (const auto& pair : report.coincidentFaces)
			{
				extractFaceTriangles(pair.first, annotation, 1.0, 0.0, 0.0);
				extractFaceTriangles(pair.second, annotation, 1.0, 0.5, 0.0);
			}

			visualizeThinGapFaces(report, annotation);

			annotation->setName(meshName + "/Mesh Warnings/" + geometryEntity->getName());
			annotation->setInitiallyHidden(true);

			annotation->storeToDataBase();
			application->getModelComponent()->addNewTopologyEntity(annotation->getEntityID(), annotation->getEntityStorageVersion(), true);
			application->getModelComponent()->addNewDataEntity(annotation->getAnnotationData()->getEntityID(), annotation->getAnnotationData()->getEntityStorageVersion(), annotation->getEntityID());

			ot::StyledTextBuilder message;
			message << "\n[" << ot::StyledText::Warning << ot::StyledText::Bold << "WARNING" << ot::StyledText::ClearStyle << "] "
				<< geometryEntity->getName() << ":\n";
			
			for (auto msg : report.messages)
			{
				message << msg << "\n";
			}

			Application::instance()->getUiComponent()->displayStyledMessage(message);
		}
		if (verbose) warnings += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - checked).count();
	}

	if (verbose)
	{
		std::ostringstream output;
		output << std::fixed << std::setprecision(1)
			<< "\tGeometry checks for " << modelEntities.size() << " shapes:\n"
			<< "\t  OpenCASCADE validity: " << times.validity << " ms\n"
			<< "\t  Edge incidence: " << times.incidence << " ms\n"
			<< "\t  Degenerate and short edges: " << times.edges << " ms\n"
			<< "\t  Small faces: " << times.faces << " ms\n"
			<< "\t  Solids and volumes: " << times.volumes << " ms\n"
			<< "\t  Coincident faces: " << times.coincident << " ms\n"
			<< "\t    Pairs sampled: " << times.coincidenceSamples
			<< ", exact distances: " << times.coincidenceDistances << "\n"
			<< "\t  Thin curved gaps: " << times.gaps << " ms\n"
			<< "\t    Face selection and setup: " << times.gaps - times.gapDistance - times.gapSampling << " ms\n"
			<< "\t    Sampling (" << times.sampledPairs << " pairs): " << times.gapSampling << " ms\n"
			<< "\t    Minimum distance (" << times.distancePairs << " pairs): " << times.gapDistance << " ms\n"
			<< "\t  Diagnostic points: " << times.diagnostics << " ms\n"
			<< "\t  Reports and warning annotations: " << warnings << " ms\n";
		if (!slowestName.empty()) output << "\t  Slowest shape check: " << slowestName << " (" << slowest << " ms)\n";
		application->getUiComponent()->displayMessage(output.str());
	}
}

double ModelBuilder::getMeshPriority(EntityBase *entity, MaterialManager &materialManager)
{
	double meshPriority = 0.0;

	// First consider the shape property
	EntityPropertiesDouble *meshPriorityProperty = dynamic_cast<EntityPropertiesDouble*>(entity->getProperties().getProperty("Mesh priority"));
	if (meshPriorityProperty != nullptr) meshPriority = meshPriorityProperty->getValue();

	// Now we add the material priority (if any)
	EntityPropertiesEntityList *materialProperty = dynamic_cast<EntityPropertiesEntityList*>(entity->getProperties().getProperty("Material"));
	if (materialProperty != nullptr)
	{
		EntityMaterial *material = materialManager.getMaterial(application->getModelComponent()->getCurrentMaterialName(materialProperty));
		if (material != nullptr)
		{
			EntityPropertiesDouble *meshMaterialPriorityProperty = dynamic_cast<EntityPropertiesDouble*>(material->getProperties().getProperty("Mesh priority"));
			if (meshMaterialPriorityProperty != nullptr)
			{
				meshPriority += meshMaterialPriorityProperty->getValue();
			}
		}
	}

	return meshPriority;
}

void ModelBuilder::createAllShapes(BRepAlgoAPI_BuilderAlgo &booleanOperation, const std::string &meshName, EntityGeometry *entity, double meshPriority)
{

	// The shape still exists -> Build a list of all shapes which belong to the current shape
	TopTools_ListOfShape allShapes;

	TopTools_ListOfShape generatedShapes = booleanOperation.Generated(entity->getBrep());
	TopTools_ListOfShape modifiedShapes  = booleanOperation.Modified(entity->getBrep());

	ot::PropertyGridCfg cfg;

	entity->getProperties().addToConfiguration(nullptr, false, cfg);

	allShapes.Append(generatedShapes);

	if (modifiedShapes.Size() > 0)
	{
		allShapes.Append(modifiedShapes);
	}
	else
	{
		allShapes.Append(entity->getBrep());
	}

	if (allShapes.Size() > 1)
	{
		int count = 1;

		for (auto body : allShapes)
		{
			MeshingRun::check();
			std::string shapeName = meshName + "/" + entity->getName() + "/" + std::to_string(count);
			count++;

			modelEntities.push_back(createGeometryEntity(shapeName, body, cfg));

			meshPriorities[shapeName] = meshPriority;
			parentShapeName[shapeName] = meshName + "/" + entity->getName();
		}
	}
	else
	{
		std::string shapeName = meshName + "/" + entity->getName();

		modelEntities.push_back(createGeometryEntity(shapeName, allShapes.First(), cfg));

		meshPriorities[shapeName] = meshPriority;
		parentShapeName[shapeName] = shapeName;
	}
}

EntityGeometry *ModelBuilder::createGeometryEntity(const std::string &name, TopoDS_Shape &shape, const ot::PropertyGridCfg& shapeProperties)
{
	EntityGeometry *entityGeom = new EntityGeometry(0, nullptr, nullptr, nullptr);

	entityGeom->setName(name);
	entityGeom->setTreeItemEditable(true);
	entityGeom->setBrep(shape);
	entityGeom->setInitiallyHidden(true);
	entityGeom->registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify,
		application->getServiceName()
	);

	entityGeom->getProperties().buildFromConfiguration(shapeProperties, nullptr, EntityProperties::All);
	entityGeom->getProperties().forceResetUpdateForAllProperties();

	entityGeom->getProperties().setAllPropertiesReadOnly();

	return entityGeom;
}

void ModelBuilder::storeEntities(void)
{
	DataBase::instance().setWritingQueueEnabled(true);

	for (auto geometryEntity : modelEntities)
	{
		MeshingRun::check();
		application->getModelComponent()->facetAndStoreGeometryEntity(geometryEntity, false);
	}

	DataBase::instance().setWritingQueueEnabled(false);
}

void ModelBuilder::analyzeOverlaps(void)
{
	// Analyze overlaps
	std::map<std::string, std::vector<std::string>> allShapeFaces;

	for (auto entity : modelEntities)
	{
		TopoDS_Shape &shape = entity->getBrep();

		std::vector<TopoDS_TShape*> tFaceList;

		for (TopExp_Explorer aExpFace(shape, TopAbs_FACE); aExpFace.More(); aExpFace.Next())
		{
			const TopoDS_Face &aFace = TopoDS::Face(aExpFace.Current());
			tFaceList.push_back(aFace.TShape().get());
		}

		// Now sort the vector
		std::sort(tFaceList.begin(), tFaceList.end());

		// And write everything into a string
		std::stringstream faceString;
		for (auto ptr : tFaceList) faceString << ptr << " ";

		// Build a string
		std::string key = faceString.str();

		// Store the result in the map
		std::vector<std::string> names;
		if (allShapeFaces.count(key) > 0) names = allShapeFaces[key];
		names.push_back(entity->getName());
		allShapeFaces[key] = names;
	}

	for (std::map<std::string, std::vector<std::string>>::iterator it = allShapeFaces.begin(); it != allShapeFaces.end(); it++)
	{
		if (it->second.size() > 1)
		{
			allShapeOverlaps.push_back(it->second);
		}
	}
}

void ModelBuilder::resolveOverlaps(void)
{
	std::list<std::vector<std::string>> remainingOverlaps;
	std::list<std::string> shapesToDelete;

	for (auto overlap : allShapeOverlaps)
	{
		// Search for the maximum priority
		double maxPrio = meshPriorities[overlap.front()];
		for (auto shape : overlap) if (meshPriorities[shape] > maxPrio) maxPrio = meshPriorities[shape];

		// Mark all shapes with lower priority for delete
		std::vector<std::string> overlapShapes;

		for (auto shape : overlap)
		{
			if (meshPriorities[shape] < maxPrio)
			{
				// Mark shape for delete
				shapesToDelete.push_back(shape);
			}
			else
			{
				// Keep shape
				overlapShapes.push_back(shape);
			}
		}

		// If we still have an overlap, store it
		if (overlapShapes.size() > 1)
		{
			remainingOverlaps.push_back(overlapShapes);
		}
	}

	// Store the remaining overlaps
	allShapeOverlaps = remainingOverlaps;

	// Delete the shapes
	for (auto delShape : shapesToDelete)
	{
		MeshingRun::check();
		for (auto entity : modelEntities)
		{
			if (entity->getName() == delShape)
			{
				// we need to delete this entity
				modelEntities.remove(entity);
				delete entity;

				break;
			}
		}
	}
}

void ModelBuilder::removeUnnecessaryHierarchies(void)
{
	// Get a map with all shape names in the entitiy list
	std::map<std::string, EntityGeometry *> shapesInEntityList;
	for (auto entity : modelEntities) shapesInEntityList[entity->getName()] = entity;

	// Now we build a map with all parent shapes containg a list of their childs. Here we consider only children which are not 
	// involved in an overlap. The shapes in this list could then be potentially be merged together again.
	std::map<std::string, std::vector<std::string>> childrenList;

	for (std::map<std::string, std::string>::iterator it = parentShapeName.begin(); it != parentShapeName.end(); it++)
	{
		if (shapesInEntityList.count(it->first) > 0)
		{
			// The current shape is not involved in an overlap and still exists in the entityList
			childrenList[it->second].push_back(it->first);
		}
	}

	// Now loop through all entites and check whether there is an entity with only one child
	for (std::map<std::string, std::vector<std::string>>::iterator it = childrenList.begin(); it != childrenList.end(); it++)
	{
		if (it->second.size() == 1)
		{
			// In this case, we can rename the entity back to its parent name
			shapesInEntityList[it->second.front()]->setName(it->first);
		}
	}
}

void ModelBuilder::mergeShapesOfSameParent(void)
{
	// Get a map with all shape names in the entitiy list
	std::map<std::string, EntityGeometry *> shapesInEntityList;
	for (auto entity : modelEntities) shapesInEntityList[entity->getName()] = entity;

	// First, we get a map of all shapes which are involved in an overlap
	std::map<std::string, bool> shapeInvolvedInOverlap;
	for (auto &shapeList : allShapeOverlaps)
	{
		for (auto &shape : shapeList)
		{
			shapeInvolvedInOverlap[shape] = true;
		}
	}

	// Now we build a map with all parent shapes containg a list of their childs. Here we consider only children which are not 
	// involved in an overlap. The shapes in this list could then be potentially be merged together again.
	std::map<std::string, std::vector<std::string>> childrenList;

	for (std::map<std::string, std::string>::iterator it = parentShapeName.begin(); it != parentShapeName.end(); it++)
	{
		if (shapeInvolvedInOverlap.count(it->first) == 0 && shapesInEntityList.count(it->first) > 0)
		{
			// The current shape is not involved in an overlap and still exists in the entityList
			childrenList[it->second].push_back(it->first);
		}
	}

	// We now check whether children of a parent shape have a common TFACE. If so, these shapes are merged by using a general fuse operation.

	std::list<EntityGeometry *> remainingGeometryEntities;

	for (std::map<std::string, std::vector<std::string>>::iterator it = childrenList.begin(); it != childrenList.end(); it++)
	{
		MeshingRun::check();
		std::vector<std::string> childList = it->second;

		// Merge children pairwise as long as possible
		while (mergeChildren(childList, shapesInEntityList));

		// Now the child list is reduced and contains only the remaining children -> store them in the list of remaining entities
		it->second = childList;

		for (auto child : childList) remainingGeometryEntities.push_back(shapesInEntityList[child]);
	}

	// The shapes which are involved in an overlap have not been considered for the merging, but they are still in the model
	// Therefore, these overlap shapes need to be added to the list again

	for (std::map<std::string, bool>::iterator it = shapeInvolvedInOverlap.begin(); it != shapeInvolvedInOverlap.end(); it++)
	{
		MeshingRun::check();
		if (it->second)
		{
			remainingGeometryEntities.push_back(shapesInEntityList[it->first]);
		}
	}

	// Now update the list
	modelEntities = remainingGeometryEntities;
}

bool ModelBuilder::mergeChildren(std::vector<std::string> &childList, std::map<std::string, EntityGeometry *> &shapesInEntityList)
{
	if (childList.size() <= 1) return false;

	// We have more than one child. We first build a map of TFACE pointing to the list of entities which use them

	std::map< TopoDS_TShape*, std::list<std::string>> tFaceMap;

	for (auto child : childList)
	{
		MeshingRun::check();
		EntityGeometry *entity = shapesInEntityList[child];

		TopoDS_Shape &shape = entity->getBrep();

		for (TopExp_Explorer aExpFace(shape, TopAbs_FACE); aExpFace.More(); aExpFace.Next())
		{
			const TopoDS_Face &aFace = TopoDS::Face(aExpFace.Current());
			tFaceMap[aFace.TShape().get()].push_back(child);
		}
	}

	// Now check whether there is a TFACE shared between to shapes
	std::string name1, name2;

	for (std::map< TopoDS_TShape*, std::list<std::string>>::iterator it = tFaceMap.begin(); it != tFaceMap.end(); it++)
	{
		if (it->second.size() > 1)
		{
			// We have a shared TFACE
			assert(it->second.size() == 2);

			name1 = it->second.front();
			name2 = it->second.back();

			break;
		}
	}

	// Here we may hame names on name1, name2. If so, these shapes need to be merged
	bool mergePerformed = false;

	if (!name1.empty() && !name2.empty())
	{
		EntityGeometry *entity1 = shapesInEntityList[name1];
		EntityGeometry *entity2 = shapesInEntityList[name2];

		Handle(Message_ProgressIndicator) progress = new MeshProgress;
		BRepAlgoAPI_Fuse fuseOperation(entity1->getBrep(), entity2->getBrep(), progress->Start());
		MeshingRun::check();

		entity1->setBrep(fuseOperation.Shape());

		mergePerformed = true;
	}

	// Now we need to delete the shape with name2 from the childList, the shapesInEntityList and delete the item itself.
	if (!name2.empty())
	{
		EntityGeometry *entity = shapesInEntityList[name2];

		for (std::vector<std::string>::iterator it = childList.begin(); it != childList.end(); it++)
		{
			if (*it == name2)
			{
				childList.erase(it);
				break;
			}
		}

		// The destructor must also see a valid list if a later fuse is cancelled.
		modelEntities.remove(entity);
		delete entity;
		shapesInEntityList.erase(name2);
	}

	return mergePerformed;
}

std::string ModelBuilder::ShapeCheckReport::toString() const
{
	std::ostringstream os;

	os << "Shape check report\n";
	os << "------------------\n";
	os << "OCC valid:        " << occValid << "\n";
	os << "Has solid:        " << hasSolid << "\n";
	os << "Positive volume:  " << hasPositiveVolume << "\n";
	os << "Closed:           " << closed << "\n";
	os << "Manifold:         " << manifold << "\n";
	os << "Meshable:         " << meshable << "\n";
	os << "Total volume:     " << totalVolume << "\n\n";

	os << "Invalid subshapes:       " << invalidSubShapes.size() << "\n";
	os << "Invalid faces:           " << invalidFaces.size() << "\n";
	os << "Invalid solids:          " << invalidSolids.size() << "\n";
	os << "Free edges:              " << freeEdges.size() << "\n";
	os << "Isolated edges:          " << isolatedEdges.size() << "\n";
	os << "Non-manifold edges:      " << nonManifoldEdges.size() << "\n";
	os << "Degenerated edges:       " << degeneratedEdges.size() << "\n";
	os << "Too short edges:         " << tooShortEdges.size() << "\n";
	os << "Too small faces:         " << tooSmallFaces.size() << "\n";
	os << "Zero/negative solids:    " << negativeOrZeroVolumeSolids.size() << "\n";

	for (const auto& msg : messages)
		os << "- " << msg << "\n";

	return os.str();
}

ModelBuilder::ShapeCheckReport ModelBuilder::checkShapeForVolumeMeshing(
	const TopoDS_Shape& shape,
	double minEdgeLength,
	double minFaceArea,
	double minVolume,
	double minimumMeshSize,
	bool checkGeometry, CheckTimes* times) const
{
	MeshingRun::check();
	ShapeCheckReport report;
	auto start = std::chrono::steady_clock::now();
	auto record = [&](double CheckTimes::* phase) {
		const auto now = std::chrono::steady_clock::now();
		times->*phase += std::chrono::duration<double, std::milli>(now - start).count();
		start = now;
	};

	collectOccInvalidSubShapes(shape, report, checkGeometry);
	MeshingRun::check();
	if (times) record(&CheckTimes::validity);
	checkEdgeIncidence(shape, report);
	MeshingRun::check();
	if (times) record(&CheckTimes::incidence);
	checkDegeneratedAndSmallEdges(shape, report, minEdgeLength);
	MeshingRun::check();
	if (times) record(&CheckTimes::edges);
	checkSmallFaces(shape, report, minFaceArea);
	MeshingRun::check();
	if (times) record(&CheckTimes::faces);
	checkSolidsAndVolumes(shape, report, minVolume);
	MeshingRun::check();
	if (times) record(&CheckTimes::volumes);
	checkCoincidentFaces(
		shape,
		report,
		times,
		1e-8,     // distance tolerance
		1e-16,    // area tolerance
		5,        // samples per direction
		4);       // required interior hits
	MeshingRun::check();
	if (times) record(&CheckTimes::coincident);
	checkThinGaps(
		shape,
		report,
		minimumMeshSize,
		times,
		0.5,   // Gap tolerance is 50% of minimum mesh size
		0.05,  // Gap must be below 5% of the local face size
		0.5,   // Face size must be at least 50% of minimum mesh size
		9,     // Samples per direction
		0.30,  // Minimum hit ratio
		0.50); // Maximum relative standard deviation
	MeshingRun::check();
	if (times) record(&CheckTimes::gaps);

	report.meshable =
		report.occValid &&
		report.hasSolid &&
		report.hasPositiveVolume &&
		report.closed &&
		report.manifold &&
		report.freeEdges.empty() &&
		report.isolatedEdges.empty() &&
		report.nonManifoldEdges.empty() &&
		report.invalidFaces.empty() &&
		report.invalidSolids.empty() &&
		report.negativeOrZeroVolumeSolids.empty() &&
		report.coincidentFaces.empty() &&
		report.thinGapFaces.empty();

	if (!report.occValid)
		report.messages.push_back("Shape is not valid according to BRepCheck_Analyzer.");

	if (!report.closed)
		report.messages.push_back("Shape is not closed. Free or isolated edges were found.");

	if (!report.manifold)
		report.messages.push_back("Shape is non-manifold. At least one edge has more than two adjacent faces.");

	if (!report.hasSolid)
		report.messages.push_back("Shape does not contain any solid.");

	if (!report.hasPositiveVolume)
		report.messages.push_back("Shape has no positive volume.");

	collectDiagnosticPoints(report);
	if (times) record(&CheckTimes::diagnostics);

	return report;
}

void ModelBuilder::collectOccInvalidSubShapes(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	bool checkGeometry) const
{
	BRepCheck_Analyzer analyzer(shape, checkGeometry);
	report.occValid = analyzer.IsValid();
	if (report.occValid) return;

	const TopAbs_ShapeEnum types[] = {
		TopAbs_VERTEX,
		TopAbs_EDGE,
		TopAbs_WIRE,
		TopAbs_FACE,
		TopAbs_SHELL,
		TopAbs_SOLID,
		TopAbs_COMPSOLID,
		TopAbs_COMPOUND
	};

	for (TopAbs_ShapeEnum type : types)
	{
		for (TopExp_Explorer ex(shape, type); ex.More(); ex.Next())
		{
			const TopoDS_Shape& subShape = ex.Current();

			if (analyzer.IsValid(subShape))
				continue;

			report.invalidSubShapes.push_back(subShape);

			if (type == TopAbs_FACE)
				report.invalidFaces.push_back(TopoDS::Face(subShape));

			if (type == TopAbs_SOLID)
				report.invalidSolids.push_back(TopoDS::Solid(subShape));

			Handle(BRepCheck_Result) result = analyzer.Result(subShape);

			if (!result.IsNull())
			{
				const BRepCheck_ListOfStatus& statuses = result->Status();

				for (BRepCheck_ListIteratorOfListOfStatus it(statuses); it.More(); it.Next())
				{
					std::string statusName = brepCheckStatusToString(static_cast<int>(it.Value()));

					if (statusName != "NoError")
						report.messages.push_back("OCC check: " + statusName);
				}
			}
		}
	}
}

void ModelBuilder::checkEdgeIncidence(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report) const
{
	TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
	TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);

	for (int i = 1; i <= edgeToFaces.Extent(); ++i)
	{
		const TopoDS_Edge& edge = TopoDS::Edge(edgeToFaces.FindKey(i));
		const TopTools_ListOfShape& faces = edgeToFaces.FindFromIndex(i);

		const int numberOfAdjacentFaces = faces.Extent();
		const bool isDegenerated = BRep_Tool::Degenerated(edge);

		if (numberOfAdjacentFaces == 0)
		{
			if (isDegenerated)
			{
				// Degenerated pole edges can appear on spherical, conical, or periodic surfaces.
				// They do not necessarily indicate an open boundary.
				continue;
			}

			report.isolatedEdges.push_back(edge);
			report.closed = false;
			report.manifold = false;
		}
		else if (numberOfAdjacentFaces == 1)
		{
			if (isDegenerated)
			{
				// A degenerated edge with one adjacent face is usually a collapsed parametric boundary.
				// Do not classify it as a free edge.
				continue;
			}

			report.freeEdges.push_back(edge);
			report.closed = false;
		}
		else if (numberOfAdjacentFaces > 2)
		{
			if (isDegenerated)
			{
				// Degenerated edges may have unusual topological incidence.
				// Treat them as tolerated unless you want a strict B-Rep check mode.
				continue;
			}

			if (isToleratedTouchingEdge(edge, faces))
			{
				// Two solids touch along this edge.
				// This is non-manifold in a strict sense, but accepted for this workflow.
				continue;
			}

			report.nonManifoldEdges.push_back(edge);
			report.manifold = false;
		}
	}
}

void ModelBuilder::checkDegeneratedAndSmallEdges(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	double minEdgeLength) const
{
	for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next())
	{
		const TopoDS_Edge& edge = TopoDS::Edge(ex.Current());

		if (BRep_Tool::Degenerated(edge))
		{
			// Degenerated edges are common and valid on spherical or conical poles.
			// Keep them out of the error list.
			//
			// Optional:
			// report.toleratedDegeneratedEdges.push_back(edge);
			continue;
		}

		const double length = edgeLength(edge);

		if (length > 0.0 && length < minEdgeLength)
			report.tooShortEdges.push_back(edge);
	}
}

void ModelBuilder::checkSmallFaces(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	double minFaceArea) const
{
	for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next())
	{
		const TopoDS_Face& face = TopoDS::Face(ex.Current());
		const double area = faceArea(face);

		if (area > 0.0 && area < minFaceArea)
			report.tooSmallFaces.push_back(face);
	}
}

void ModelBuilder::checkSolidsAndVolumes(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	double minVolume) const
{
	TopTools_IndexedMapOfShape solids;
	TopExp::MapShapes(shape, TopAbs_SOLID, solids);

	report.hasSolid = solids.Extent() > 0;

	double totalVolume = 0.0;

	for (int i = 1; i <= solids.Extent(); ++i)
	{
		const TopoDS_Solid& solid = TopoDS::Solid(solids(i));
		const double volume = solidVolume(solid);

		totalVolume += volume;

		if (volume <= minVolume)
			report.negativeOrZeroVolumeSolids.push_back(solid);
	}

	report.totalVolume = totalVolume;
	report.hasPositiveVolume = totalVolume > minVolume;
}

namespace
{
	// Adjacent faces sharing a topological vertex have zero minimum distance.
	// Build the lookup lazily and reuse it for the other candidates of this face.
	bool shareVertex(const TopoDS_Face& a, const TopoDS_Face& b, TopTools_IndexedMapOfShape& vertices)
	{
		if (vertices.IsEmpty()) TopExp::MapShapes(a, TopAbs_VERTEX, vertices);
		for (TopExp_Explorer vertex(b, TopAbs_VERTEX); vertex.More(); vertex.Next())
		{
			if (vertices.Contains(vertex.Current())) return true;
		}
		return false;
	}

	// Workers only write to their own slots. Append findings in the original
	// pair order and limit temporary storage for dense geometry.
	constexpr std::size_t batchSize = 1024;
	template <typename Candidate, typename Result, typename Check>
	void checkFaceBatch(std::vector<Candidate>& batch, std::vector<Result>& findings, const Check& check)
	{
		if (batch.empty()) return;
		std::vector<std::optional<Result>> results(batch.size());
		OSD_Parallel::For(0, static_cast<int>(batch.size()), [&](int index) {
			if (!MeshingRun::cancelled()) check(batch[index], results[index]);
		}, batch.size() < 4);
		MeshingRun::check();

		for (auto& result : results)
		{
			if (result) findings.push_back(std::move(*result));
		}
		batch.clear();
	}

	using FaceTree = NCollection_UBTree<std::size_t, Bnd_Box>;

	// Use the same enlarged boxes as the pairwise tests. Keep the original
	// face order so the diagnostics are independent of tree traversal order.
	class FacePairs : private FaceTree::Selector
	{
	public:
		FacePairs(const std::vector<TopoDS_Face>& faces, double tolerance)
		{
			boxes.reserve(faces.size());
			for (const auto& face : faces)
			{
				Bnd_Box box;
				BRepBndLib::Add(face, box);
				box.Enlarge(tolerance);
				boxes.push_back(box);
			}

			if (faces.size() < 32) return;
			NCollection_UBTreeFiller<std::size_t, Bnd_Box> filler(tree);
			for (std::size_t i = 0; i < boxes.size(); ++i)
			{
				if (!boxes[i].IsVoid()) filler.Add(i, boxes[i]);
			}
			filler.Fill();
		}

		// A background sphere's box overlaps every enclosed object. If even
		// the farthest corner is well inside, the whole face is too far away.
		bool insideSphere(std::size_t index, const gp_Sphere& sphere, double tolerance) const
		{
			const auto& box = boxes[index];
			if (box.IsVoid() || box.IsOpen() || sphere.Radius() <= tolerance) return false;

			const gp_Pnt low = box.CornerMin();
			const gp_Pnt high = box.CornerMax();
			const gp_Pnt centre = sphere.Location();
			double farthestSquared = 0.;
			for (int axis = 1; axis <= 3; ++axis)
			{
				const double offset = std::max(std::abs(low.Coord(axis) - centre.Coord(axis)),
					std::abs(high.Coord(axis) - centre.Coord(axis)));
				farthestSquared += offset * offset;
			}
			const double limit = sphere.Radius() - tolerance;
			return farthestSquared < limit * limit;
		}

		const Bnd_Box& bounds(std::size_t index) const { return boxes[index]; }

		const std::vector<std::size_t>& overlapping(std::size_t index)
		{
			current = index;
			matches.clear();
			if (boxes[current].IsVoid()) return matches;
			if (tree.IsEmpty())
			{
				for (std::size_t j = current + 1; j < boxes.size(); ++j)
				{
					if (!Reject(boxes[j])) matches.push_back(j);
				}
			}
			else
			{
				tree.Select(*this);
				std::sort(matches.begin(), matches.end());
			}
			return matches;
		}

	private:
		Standard_Boolean Reject(const Bnd_Box& box) const override { return boxes[current].IsOut(box); }
		Standard_Boolean Accept(const std::size_t& index) override
		{
			if (index <= current) return false;
			matches.push_back(index);
			return true;
		}

		FaceTree tree;
		std::vector<Bnd_Box> boxes;
		std::vector<std::size_t> matches;
		std::size_t current = 0;
	};
}

void ModelBuilder::checkCoincidentFaces(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	CheckTimes* times,
	double distanceTolerance,
	double areaTolerance,
	int samplesPerDirection,
	int minInteriorHits) const
{
	bool found = false;

	for (TopExp_Explorer solidEx(shape, TopAbs_SOLID); solidEx.More(); solidEx.Next())
	{
		MeshingRun::check();
		const TopoDS_Solid solid = TopoDS::Solid(solidEx.Current());

		std::vector<TopoDS_Face> faces;

		for (TopExp_Explorer shellEx(solid, TopAbs_SHELL); shellEx.More(); shellEx.Next())
		{
			const TopoDS_Shell shell = TopoDS::Shell(shellEx.Current());

			for (TopExp_Explorer faceEx(shell, TopAbs_FACE); faceEx.More(); faceEx.Next())
			{
				TopoDS_Face face = TopoDS::Face(faceEx.Current());

				if (face.Orientation() == TopAbs_FORWARD ||
					face.Orientation() == TopAbs_REVERSED)
				{
					faces.push_back(face);
				}
			}
		}

		const std::size_t oldCount = report.coincidentFaces.size();

		checkCoincidentFacesInList(
			faces,
			report,
			times,
			distanceTolerance,
			areaTolerance,
			samplesPerDirection,
			minInteriorHits);

		if (report.coincidentFaces.size() > oldCount)
			found = true;
	}

	if (found)
	{
		report.messages.push_back(
			"Coincident or nearly coincident boundary faces were found. "
			"The topology may be valid, but the model can contain zero-thickness regions.");
	}
}

void ModelBuilder::checkCoincidentFacesInList(
	const std::vector<TopoDS_Face>& faces,
	ShapeCheckReport& report,
	CheckTimes* times,
	double distanceTolerance,
	double areaTolerance,
	int samplesPerDirection,
	int minInteriorHits) const
{
	if (faces.size() < 2) return;
	FacePairs pairs(faces, distanceTolerance);
	std::atomic<std::size_t> exactDistances{ 0 };
	std::vector<double> areas;
	areas.reserve(faces.size());
	for (const auto& face : faces) areas.push_back(faceArea(face));

	struct Candidate
	{
		std::size_t first, second;
		bool sharedVertex;
	};
	std::vector<Candidate> batch;
	auto check = [&](const Candidate& pair, std::optional<CoincidentFacePair>& result) {
		const auto& a = faces[pair.first];
		const auto& b = faces[pair.second];
		// Reject non-coincident faces before computing exact extrema. Interior
		// samples must match in both directions, including at a shared vertex.
		if (!areFacesCoincidentBySampling(a, b, pairs.bounds(pair.second), distanceTolerance, samplesPerDirection, minInteriorHits) ||
			!areFacesCoincidentBySampling(b, a, pairs.bounds(pair.first), distanceTolerance, samplesPerDirection, minInteriorHits))
			return;

		double distance = 0.;
		if (!pair.sharedVertex)
		{
			if (times) ++exactDistances;
			Handle(Message_ProgressIndicator) progress = new MeshProgress;
			BRepExtrema_DistShapeShape dist(a, b, Extrema_ExtFlag_MINMAX, Extrema_ExtAlgo_Grad, progress->Start());
			if (!dist.IsDone() || dist.Value() > distanceTolerance) return;
			distance = dist.Value();
		}

		result = CoincidentFacePair{ a, b, distance };
	};

	for (std::size_t i = 0; i < faces.size(); ++i)
	{
		MeshingRun::check();
		TopTools_IndexedMapOfShape vertices;
		for (std::size_t j : pairs.overlapping(i))
		{
			const double areaA = areas[i];
			const double areaB = areas[j];
			if (areaA <= areaTolerance || areaB <= areaTolerance) continue;
			if (std::abs(areaA - areaB) > 0.05 * std::max(areaA, areaB)) continue;

			if (times) ++times->coincidenceSamples;
			batch.push_back({ i, j, shareVertex(faces[i], faces[j], vertices) });
			if (batch.size() == batchSize) checkFaceBatch(batch, report.coincidentFaces, check);
		}
	}
	checkFaceBatch(batch, report.coincidentFaces, check);
	if (times) times->coincidenceDistances += exactDistances.load();
}

bool ModelBuilder::areFacesCoincidentBySampling(
	const TopoDS_Face& a,
	const TopoDS_Face& b,
	const Bnd_Box& targetBounds,
	double distanceTolerance,
	int samplesPerDirection,
	int minInteriorHits) const
{
	Standard_Real uMin = 0.0;
	Standard_Real uMax = 0.0;
	Standard_Real vMin = 0.0;
	Standard_Real vMax = 0.0;

	BRepTools::UVBounds(a, uMin, uMax, vMin, vMax);

	if (uMax <= uMin || vMax <= vMin)
		return false;

	BRepAdaptor_Surface adaptorA(a);

	// Keep the CAD bounding tolerance and allow for the sample projection distance.
	Bnd_Box bounds = targetBounds;
	bounds.SetGap(bounds.GetGap() + distanceTolerance);
	int interiorHits = 0;

	for (int iu = 1; iu <= samplesPerDirection; ++iu)
	{
		if (MeshingRun::cancelled()) return false;
		const double u =
			uMin + (uMax - uMin) * static_cast<double>(iu) /
			static_cast<double>(samplesPerDirection + 1);

		for (int iv = 1; iv <= samplesPerDirection; ++iv)
		{
			const double v =
				vMin + (vMax - vMin) * static_cast<double>(iv) /
				static_cast<double>(samplesPerDirection + 1);

			gp_Pnt p = adaptorA.Value(u, v);
			if (bounds.IsOut(p)) continue;

			// Most samples miss the other surface. Only classify the source
			// for points strictly inside the trimmed target face.
			if (!isPointStrictlyInsideFaceUV(b, p, distanceTolerance) ||
				!isPointStrictlyInsideFaceUV(a, p, distanceTolerance))
				continue;

			++interiorHits;

			if (interiorHits >= minInteriorHits)
				return true;
		}
	}

	return false;
}

bool ModelBuilder::samplePointOnFace(
	const TopoDS_Face& face,
	double u,
	double v,
	gp_Pnt& point) const
{
	BRepAdaptor_Surface adaptor(face);
	Handle(Geom_Surface) surface = adaptor.Surface().Surface();

	if (surface.IsNull())
		return false;

	point = surface->Value(u, v);
	return true;
}

bool ModelBuilder::isPointStrictlyInsideFaceUV(
	const TopoDS_Face& face,
	const gp_Pnt& point,
	double tolerance) const
{
	BRepAdaptor_Surface adaptor(face);
	Handle(Geom_Surface) surface = adaptor.Surface().Surface();

	if (surface.IsNull())
		return false;

	GeomAPI_ProjectPointOnSurf projector(point, surface);

	if (projector.NbPoints() < 1)
		return false;

	Standard_Real u = 0.0;
	Standard_Real v = 0.0;
	projector.LowerDistanceParameters(u, v);

	gp_Pnt projected = surface->Value(u, v);

	if (point.Distance(projected) > tolerance)
		return false;

	BRepClass_FaceClassifier classifier;
	classifier.Perform(face, gp_Pnt2d(u, v), tolerance);

	return classifier.State() == TopAbs_IN;
}

double ModelBuilder::edgeLength(const TopoDS_Edge& edge) const
{
	GProp_GProps props;
	BRepGProp::LinearProperties(edge, props);
	return props.Mass();
}

double ModelBuilder::faceArea(const TopoDS_Face& face) const
{
	GProp_GProps props;
	BRepGProp::SurfaceProperties(face, props);
	return props.Mass();
}

double ModelBuilder::solidVolume(const TopoDS_Solid& solid) const
{
	GProp_GProps props;
	BRepGProp::VolumeProperties(solid, props);
	return props.Mass();
}

std::string ModelBuilder::brepCheckStatusToString(int status) const
{
	switch (static_cast<BRepCheck_Status>(status))
	{
	case BRepCheck_NoError: return "NoError";
	case BRepCheck_InvalidPointOnCurve: return "InvalidPointOnCurve";
	case BRepCheck_InvalidPointOnCurveOnSurface: return "InvalidPointOnCurveOnSurface";
	case BRepCheck_InvalidPointOnSurface: return "InvalidPointOnSurface";
	case BRepCheck_No3DCurve: return "No3DCurve";
	case BRepCheck_Multiple3DCurve: return "Multiple3DCurve";
	case BRepCheck_Invalid3DCurve: return "Invalid3DCurve";
	case BRepCheck_NoCurveOnSurface: return "NoCurveOnSurface";
	case BRepCheck_InvalidCurveOnSurface: return "InvalidCurveOnSurface";
	case BRepCheck_InvalidCurveOnClosedSurface: return "InvalidCurveOnClosedSurface";
	case BRepCheck_InvalidSameRangeFlag: return "InvalidSameRangeFlag";
	case BRepCheck_InvalidSameParameterFlag: return "InvalidSameParameterFlag";
	case BRepCheck_InvalidDegeneratedFlag: return "InvalidDegeneratedFlag";
	case BRepCheck_FreeEdge: return "FreeEdge";
	case BRepCheck_InvalidMultiConnexity: return "InvalidMultiConnexity";
	case BRepCheck_InvalidRange: return "InvalidRange";
	case BRepCheck_EmptyWire: return "EmptyWire";
	case BRepCheck_RedundantEdge: return "RedundantEdge";
	case BRepCheck_SelfIntersectingWire: return "SelfIntersectingWire";
	case BRepCheck_NoSurface: return "NoSurface";
	case BRepCheck_InvalidWire: return "InvalidWire";
	case BRepCheck_RedundantWire: return "RedundantWire";
	case BRepCheck_IntersectingWires: return "IntersectingWires";
	case BRepCheck_InvalidImbricationOfWires: return "InvalidImbricationOfWires";
	case BRepCheck_EmptyShell: return "EmptyShell";
	case BRepCheck_RedundantFace: return "RedundantFace";
	case BRepCheck_UnorientableShape: return "UnorientableShape";
	case BRepCheck_NotClosed: return "NotClosed";
	case BRepCheck_NotConnected: return "NotConnected";
	case BRepCheck_SubshapeNotInShape: return "SubshapeNotInShape";
	case BRepCheck_BadOrientation: return "BadOrientation";
	case BRepCheck_BadOrientationOfSubshape: return "BadOrientationOfSubshape";
	case BRepCheck_InvalidToleranceValue: return "InvalidToleranceValue";
	case BRepCheck_CheckFail: return "CheckFail";
	default: return "Unknown";
	}
}

gp_Pnt ModelBuilder::computeEdgeMidPoint(const TopoDS_Edge& edge) const
{
	Standard_Real first = 0.0;
	Standard_Real last = 0.0;

	Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, first, last);

	if (!curve.IsNull())
	{
		const Standard_Real mid = 0.5 * (first + last);
		return curve->Value(mid);
	}

	GProp_GProps props;
	BRepGProp::LinearProperties(edge, props);
	return props.CentreOfMass();
}

gp_Pnt ModelBuilder::computeFaceCenterPoint(const TopoDS_Face& face) const
{
	Standard_Real uMin = 0.0;
	Standard_Real uMax = 0.0;
	Standard_Real vMin = 0.0;
	Standard_Real vMax = 0.0;

	BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);

	BRepAdaptor_Surface adaptor(face);

	const double tolerance = 1.0e-7;

	// Try the parametric center first.
	{
		const Standard_Real u = 0.5 * (uMin + uMax);
		const Standard_Real v = 0.5 * (vMin + vMax);

		gp_Pnt p = adaptor.Value(u, v);

		if (isPointStrictlyInsideFace(face, p, tolerance))
			return p;
	}

	// Search a valid inner sample point in UV space.
	const int samples = 15;

	for (int iu = 1; iu <= samples; ++iu)
	{
		const Standard_Real u =
			uMin + (uMax - uMin) * static_cast<double>(iu) /
			static_cast<double>(samples + 1);

		for (int iv = 1; iv <= samples; ++iv)
		{
			const Standard_Real v =
				vMin + (vMax - vMin) * static_cast<double>(iv) /
				static_cast<double>(samples + 1);

			gp_Pnt p = adaptor.Value(u, v);

			if (isPointStrictlyInsideFace(face, p, tolerance))
				return p;
		}
	}

	// Fallback: use the surface center of mass only as last resort.
	// This point is not guaranteed to lie on curved faces such as cylinders.
	GProp_GProps props;
	BRepGProp::SurfaceProperties(face, props);
	gp_Pnt center = props.CentreOfMass();

	return center;
}

bool ModelBuilder::isPointStrictlyInsideFace(
	const TopoDS_Face& face,
	const gp_Pnt& point,
	double tolerance) const
{
	BRepClass_FaceClassifier classifier(face, point, tolerance);

	// Strictly require IN.
	// ON would also be true for edge contacts, which should not be considered.
	return classifier.State() == TopAbs_IN;
}

void ModelBuilder::collectDiagnosticPoints(ShapeCheckReport& report) const
{
	auto addEdgePoint = [&](const TopoDS_Edge& edge, const std::string& reason)
		{
			ShapeDiagnosticPoint p;
			p.point = computeEdgeMidPoint(edge);
			p.sourceShape = edge;
			p.reason = reason;
			report.diagnosticPoints.push_back(p);
		};

	auto addFacePoint = [&](const TopoDS_Face& face, const std::string& reason)
		{
			ShapeDiagnosticPoint p;
			p.point = computeFaceCenterPoint(face);
			p.sourceShape = face;
			p.reason = reason;
			report.diagnosticPoints.push_back(p);
		};

	for (const auto& edge : report.freeEdges)
		addEdgePoint(edge, "Free edge");

	for (const auto& edge : report.nonManifoldEdges)
		addEdgePoint(edge, "Non-manifold edge");

	for (const auto& edge : report.isolatedEdges)
		addEdgePoint(edge, "Isolated edge");

	for (const auto& edge : report.degeneratedEdges)
		addEdgePoint(edge, "Degenerated edge");

	for (const auto& edge : report.tooShortEdges)
		addEdgePoint(edge, "Too short edge");

	for (const auto& face : report.invalidFaces)
		addFacePoint(face, "Invalid face");

	for (const auto& face : report.tooSmallFaces)
		addFacePoint(face, "Too small face");

	for (const auto& pair : report.coincidentFaces)
	{
		addFacePoint(pair.first, "Coincident face pair");
	}
}

void ModelBuilder::extractFaceTriangles(
	const TopoDS_Face& face,
	EntityAnnotation* annotation,
	double r,
	double g,
	double b,
	double linearDeflection,
	double angularDeflection) const
{
	if (annotation == nullptr)
		return;

	BRepMesh_IncrementalMesh mesher(
		face,
		linearDeflection,
		Standard_False,
		angularDeflection,
		Standard_True);

	TopLoc_Location location;
	Handle(Poly_Triangulation) triangulation =
		BRep_Tool::Triangulation(face, location);

	if (triangulation.IsNull())
		return;

	const gp_Trsf transform = location.Transformation();

	for (int i = 1; i <= triangulation->NbTriangles(); ++i)
	{
		int n1, n2, n3;
		triangulation->Triangle(i).Get(n1, n2, n3);

		gp_Pnt p1 = triangulation->Node(n1);
		gp_Pnt p2 = triangulation->Node(n2);
		gp_Pnt p3 = triangulation->Node(n3);

		p1.Transform(transform);
		p2.Transform(transform);
		p3.Transform(transform);

		if (face.Orientation() == TopAbs_REVERSED)
		{
			annotation->addTriangle(
				p1.X(), p1.Y(), p1.Z(),
				p3.X(), p3.Y(), p3.Z(),
				p2.X(), p2.Y(), p2.Z(),
				r, g, b);
		}
		else
		{
			annotation->addTriangle(
				p1.X(), p1.Y(), p1.Z(),
				p2.X(), p2.Y(), p2.Z(),
				p3.X(), p3.Y(), p3.Z(),
				r, g, b);
		}
	}
}

bool ModelBuilder::computeFaceNormalAtUV(
	const TopoDS_Face& face,
	double u,
	double v,
	gp_Vec& normal) const
{
	BRepAdaptor_Surface adaptor(face);
	BRepLProp_SLProps props(adaptor, u, v, 1, 1.0e-9);

	if (!props.IsNormalDefined())
		return false;

	gp_Dir n = props.Normal();

	if (face.Orientation() == TopAbs_REVERSED)
		n.Reverse();

	normal = gp_Vec(n);
	return true;
}

std::vector<ModelBuilder::GapSample> ModelBuilder::sampleGapFace(const TopoDS_Face& a, int samplesPerDirection) const
{
	const double classifierTolerance = 1.0e-7;
	std::vector<GapSample> samples;
	Standard_Real uMin = 0.0;
	Standard_Real uMax = 0.0;
	Standard_Real vMin = 0.0;
	Standard_Real vMax = 0.0;

	BRepTools::UVBounds(a, uMin, uMax, vMin, vMax);

	if (uMax <= uMin || vMax <= vMin)
		return {};

	BRepAdaptor_Surface adaptorA(a);
	// Avoid samples close to trimmed face boundaries.
	const double innerMin = 0.20;
	const double innerMax = 0.80;

	for (int iu = 0; iu < samplesPerDirection; ++iu)
	{
		if (MeshingRun::cancelled()) return {};
		const double tu =
			innerMin +
			(innerMax - innerMin) *
			static_cast<double>(iu) /
			static_cast<double>(
				std::max(1, samplesPerDirection - 1));

		const double u =
			uMin + (uMax - uMin) * tu;

		for (int iv = 0; iv < samplesPerDirection; ++iv)
		{
			const double tv =
				innerMin +
				(innerMax - innerMin) *
				static_cast<double>(iv) /
				static_cast<double>(
					std::max(1, samplesPerDirection - 1));

			const double v =
				vMin + (vMax - vMin) * tv;

			const gp_Pnt p = adaptorA.Value(u, v);

			if (!isPointStrictlyInsideFaceUV(
				a,
				p,
				classifierTolerance))
			{
				continue;
			}

			// A point without a defined normal still counts in the hit ratio denominator.
			GapSample sample{ p, gp_Vec(0., 0., 0.) };
			computeFaceNormalAtUV(a, u, v, sample.normal);
			samples.push_back(sample);
		}
	}
	return samples;
}

bool ModelBuilder::analyzeThinGapBySampling(
	const TopoDS_Face& a,
	const TopoDS_Face& b,
	ThinGapFacePair& result,
	double minimumMeshSize,
	double gapFactor,
	double maxRelativeGap,
	double characteristicLength,
	const std::vector<GapSample>& samples,
	double minHitRatio,
	double maxRelativeStdDev) const
{
	const double classifierTolerance = 1.0e-7;
	const double projectionTolerance = 1.0e-9;

	const double gapTolerance =
		gapFactor * minimumMeshSize;

	if (samples.empty()) return false;
	BRepAdaptor_Surface adaptorB(b);

	Handle(Geom_Surface) surfaceB =
		adaptorB.Surface().Surface();

	if (surfaceB.IsNull())
		return false;

	// Reuse the target surface projection setup for the entire sample grid.
	GeomAPI_ProjectPointOnSurf projector;
	double firstU, lastU, firstV, lastV;
	surfaceB->Bounds(firstU, lastU, firstV, lastV);
	projector.Init(surfaceB, firstU, lastU, firstV, lastV);

	std::vector<double> distances;
	std::vector<gp_Pnt> diagnosticPoints;

	const std::size_t validSamples = samples.size();
	double sumDistance = 0.;
	const double meanLimit = std::min(gapTolerance, maxRelativeGap * characteristicLength);
	for (std::size_t i = 0; i < validSamples; ++i)
	{
		if (MeshingRun::cancelled()) return false;
		// Stop if even all remaining samples cannot reach the required hit ratio.
		const std::size_t possibleHits = distances.size() + validSamples - i;
		if (static_cast<double>(possibleHits) / validSamples < minHitRatio) return false;

		const auto& p = samples[i].point;
		gp_Vec normalA = samples[i].normal;
		if (normalA.SquareMagnitude() <= 0.) continue;
		projector.Perform(p);
		if (projector.NbPoints() < 1) continue;

		Standard_Real ub = 0., vb = 0.;
		projector.LowerDistanceParameters(ub, vb);
		const gp_Pnt q = surfaceB->Value(ub, vb);
		const double distance = p.Distance(q);
		if (distance <= projectionTolerance) continue;

		gp_Vec normalB;
		if (!computeFaceNormalAtUV(b, ub, vb, normalB) || normalB.SquareMagnitude() <= 0.) continue;
		normalA.Normalize();
		normalB.Normalize();
		if (normalA.Dot(normalB) > -0.7) continue;
		if (!isPointStrictlyInsideFaceUV(b, q, classifierTolerance)) continue;

		sumDistance += distance;
		if (sumDistance > (meanLimit + Precision::Confusion()) * possibleHits) return false;
		distances.push_back(distance);
		diagnosticPoints.push_back(p);
	}

	if (distances.empty()) return false;

	const double hitRatio =
		static_cast<double>(distances.size()) /
		static_cast<double>(validSamples);

	if (hitRatio < minHitRatio)
		return false;

	double minDistance =
		std::numeric_limits<double>::max();

	double maxDistance = 0.0;

	for (const double distance : distances)
	{
		minDistance =
			std::min(minDistance, distance);

		maxDistance =
			std::max(maxDistance, distance);

	}

	const double meanDistance =
		sumDistance /
		static_cast<double>(distances.size());

	double variance = 0.0;

	for (const double distance : distances)
	{
		const double difference =
			distance - meanDistance;

		variance += difference * difference;
	}

	variance /=
		static_cast<double>(distances.size());

	const double standardDeviation =
		std::sqrt(variance);

	const double relativeStandardDeviation =
		meanDistance > 0.0
		? standardDeviation / meanDistance
		: std::numeric_limits<double>::max();

	// Absolute mesh-related condition.
	if (meanDistance > gapTolerance)
		return false;

	// Relative geometry condition.
	// This prevents small faces from being reported merely because
	// the global mesh-dependent tolerance is large.
	const double relativeGap =
		meanDistance / characteristicLength;

	if (relativeGap > maxRelativeGap)
		return false;

	// Reject wedge-like configurations.
	if (relativeStandardDeviation > maxRelativeStdDev)
		return false;

	result.first = a;
	result.second = b;

	result.minDistance = minDistance;
	result.meanDistance = meanDistance;
	result.maxDistance = maxDistance;

	result.hitRatio = hitRatio;
	result.characteristicLength = characteristicLength;
	result.relativeGap = relativeGap;

	result.diagnosticPoints =
		std::move(diagnosticPoints);

	return true;
}

void ModelBuilder::checkThinGapsInList(
	const std::vector<TopoDS_Face>& faces,
	ShapeCheckReport& report,
	CheckTimes* times,
	double minimumMeshSize,
	double gapFactor,
	double maxRelativeGap,
	double minRelevantFaceSizeFactor,
	int samplesPerDirection,
	double minHitRatio,
	double maxRelativeStdDev) const
{
	const double gapTolerance =
		gapFactor * minimumMeshSize;

	if (faces.size() < 2) return;
	FacePairs pairs(faces, gapTolerance);
	std::vector<double> areas;
	std::vector<std::optional<gp_Sphere>> spheres(faces.size());
	areas.reserve(faces.size());
	for (std::size_t i = 0; i < faces.size(); ++i)
	{
		areas.push_back(faceArea(faces[i]));
		BRepAdaptor_Surface surface(faces[i], Standard_False);
		if (surface.GetType() == GeomAbs_Sphere) spheres[i] = surface.Sphere();
	}

	struct Candidate
	{
		std::size_t first, second;
		double length;
	};
	// Keep the input order for the OCCT distance check even if sampling
	// succeeded only in the reverse direction.
	struct SampledPair
	{
		Candidate pair;
		ThinGapFacePair gap;
	};

	// Multiple workers can request the same grid. Build it once per source face.
	std::vector<std::once_flag> ready(faces.size());
	std::vector<std::vector<GapSample>> grids(faces.size());
	auto sample = [&](const Candidate& pair, std::optional<SampledPair>& result) {
		ThinGapFacePair gap;
		auto checkDirection = [&](std::size_t source, std::size_t target) {
			std::call_once(ready[source], [&]() {
				grids[source] = sampleGapFace(faces[source], samplesPerDirection);
			});
			return analyzeThinGapBySampling(faces[source], faces[target], gap, minimumMeshSize, gapFactor,
				maxRelativeGap, pair.length, grids[source], minHitRatio, maxRelativeStdDev);
		};
		if (checkDirection(pair.first, pair.second) || checkDirection(pair.second, pair.first))
			result = SampledPair{ pair, std::move(gap) };
	};

	std::vector<Candidate> batch;
	std::vector<SampledPair> possibleGaps;
	auto checkBatch = [&]() {
		if (batch.empty()) return;
		const auto start = std::chrono::steady_clock::now();
		if (times) times->sampledPairs += batch.size();
		checkFaceBatch(batch, possibleGaps, sample);
		const auto sampled = std::chrono::steady_clock::now();
		if (times)
		{
			times->gapSampling += std::chrono::duration<double, std::milli>(sampled - start).count();
			times->distancePairs += possibleGaps.size();
		}

		// Sampling and minimum distance must both pass. Only pay for the exact
		// extrema calculation when the sampled gap meets all other criteria.
		checkFaceBatch(possibleGaps, report.thinGapFaces, [&](SampledPair& candidate, std::optional<ThinGapFacePair>& result) {
			const auto& pair = candidate.pair;
			Handle(Message_ProgressIndicator) progress = new MeshProgress;
			BRepExtrema_DistShapeShape distanceCheck(faces[pair.first], faces[pair.second],
				Extrema_ExtFlag_MINMAX, Extrema_ExtAlgo_Grad, progress->Start());
			if (!distanceCheck.IsDone()) return;
			const double minimum = distanceCheck.Value();
			if (minimum > 0. && minimum <= gapTolerance) result = std::move(candidate.gap);
		});
		if (times) times->gapDistance += std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - sampled).count();
	};

	for (std::size_t i = 0; i < faces.size(); ++i)
	{
		TopTools_IndexedMapOfShape vertices;
		for (std::size_t j : pairs.overlapping(i))
		{
			MeshingRun::check();
			if (areas[i] <= 0.0 || areas[j] <= 0.0) continue;
			const double length = std::sqrt(std::min(areas[i], areas[j]));
			if (length < minRelevantFaceSizeFactor * minimumMeshSize) continue;
			if (spheres[i] && pairs.insideSphere(j, *spheres[i], gapTolerance)) continue;
			if (spheres[j] && pairs.insideSphere(i, *spheres[j], gapTolerance)) continue;
			if (shareVertex(faces[i], faces[j], vertices)) continue;

			batch.push_back({ i, j, length });
			if (batch.size() == batchSize) checkBatch();
		}
	}
	checkBatch();
}

void ModelBuilder::checkThinGaps(
	const TopoDS_Shape& shape,
	ShapeCheckReport& report,
	double minimumMeshSize,
	CheckTimes* times,
	double gapFactor,
	double maxRelativeGap,
	double minRelevantFaceSizeFactor,
	int samplesPerDirection,
	double minHitRatio,
	double maxRelativeStdDev) const
{
	const std::size_t initialCount =
		report.thinGapFaces.size();

	for (TopExp_Explorer solidEx(
		shape,
		TopAbs_SOLID);
		solidEx.More();
		solidEx.Next())
	{
		MeshingRun::check();
		const TopoDS_Solid solid =
			TopoDS::Solid(solidEx.Current());

		std::vector<TopoDS_Face> faces;

		for (TopExp_Explorer shellEx(
			solid,
			TopAbs_SHELL);
			shellEx.More();
			shellEx.Next())
		{
			const TopoDS_Shell shell =
				TopoDS::Shell(shellEx.Current());

			for (TopExp_Explorer faceEx(
				shell,
				TopAbs_FACE);
				faceEx.More();
				faceEx.Next())
			{
				const TopoDS_Face face =
					TopoDS::Face(faceEx.Current());

				if (face.Orientation() != TopAbs_FORWARD &&
					face.Orientation() != TopAbs_REVERSED)
				{
					continue;
				}

				// Keep the existing exclusion for planar faces.
				if (isPlanarFace(face))
					continue;

				faces.push_back(face);
			}
		}

		checkThinGapsInList(
			faces,
			report,
			times,
			minimumMeshSize,
			gapFactor,
			maxRelativeGap,
			minRelevantFaceSizeFactor,
			samplesPerDirection,
			minHitRatio,
			maxRelativeStdDev);
	}

	if (report.thinGapFaces.size() > initialCount)
	{
		report.messages.push_back(
			"Thin curved gaps were found relative to the "
			"configured minimum mesh size.");
	}
}

void ModelBuilder::visualizeThinGapFaces(
	const ShapeCheckReport& report,
	EntityAnnotation* annotation,
	double linearDeflection,
	double angularDeflection) const
{
	if (annotation == nullptr)
		return;

	for (const auto& gap : report.thinGapFaces)
	{
		// First face (red)
		extractFaceTriangles(
			gap.first,
			annotation,
			1.0, 0.0, 0.0,
			linearDeflection,
			angularDeflection);

		// Second face (orange)
		extractFaceTriangles(
			gap.second,
			annotation,
			1.0, 0.5, 0.0,
			linearDeflection,
			angularDeflection);
	}
}

bool ModelBuilder::isPlanarFace(const TopoDS_Face& face) const
{
	BRepAdaptor_Surface adaptor(face);
	return adaptor.GetType() == GeomAbs_Plane;
}

bool ModelBuilder::isToleratedTouchingEdge(
	const TopoDS_Edge& edge,
	const TopTools_ListOfShape& adjacentFaces,
	double angleTolerance) const
{
	std::vector<TopoDS_Face> faces;

	for (TopTools_ListIteratorOfListOfShape it(adjacentFaces); it.More(); it.Next())
		faces.push_back(TopoDS::Face(it.Value()));

	if (faces.size() != 4)
		return false;

	std::vector<gp_Vec> normals;

	for (const auto& face : faces)
	{
		gp_Vec n;

		if (!computeFaceNormalNearEdge(face, edge, n))
			return false;

		if (n.Magnitude() <= 0.0)
			return false;

		n.Normalize();
		normals.push_back(n);
	}

	std::vector<bool> used(4, false);
	int oppositePairs = 0;

	for (int i = 0; i < 4; ++i)
	{
		if (used[i])
			continue;

		int bestJ = -1;
		double bestDot = 1.0;

		for (int j = i + 1; j < 4; ++j)
		{
			if (used[j])
				continue;

			const double dot = normals[i].Dot(normals[j]);

			if (dot < bestDot)
			{
				bestDot = dot;
				bestJ = j;
			}
		}

		if (bestJ < 0)
			return false;

		// Opposite normals indicate two faces belonging to two different touching sheets.
		if (bestDot > -1.0 + angleTolerance)
			return false;

		used[i] = true;
		used[bestJ] = true;
		++oppositePairs;
	}

	return oppositePairs == 2;
}

bool ModelBuilder::computeFaceNormalNearEdge(
	const TopoDS_Face& face,
	const TopoDS_Edge& edge,
	gp_Vec& normal) const
{
	Standard_Real first = 0.0;
	Standard_Real last = 0.0;

	Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, first, last);

	if (curve.IsNull())
		return false;

	const gp_Pnt edgePoint = curve->Value(0.5 * (first + last));

	BRepAdaptor_Surface adaptor(face);
	Handle(Geom_Surface) surface = adaptor.Surface().Surface();

	if (surface.IsNull())
		return false;

	GeomAPI_ProjectPointOnSurf projector(edgePoint, surface);

	if (projector.NbPoints() < 1)
		return false;

	Standard_Real u = 0.0;
	Standard_Real v = 0.0;
	projector.LowerDistanceParameters(u, v);

	BRepLProp_SLProps props(adaptor, u, v, 1, 1.0e-9);

	if (!props.IsNormalDefined())
		return false;

	gp_Dir dir = props.Normal();

	if (face.Orientation() == TopAbs_REVERSED)
		dir.Reverse();

	normal = gp_Vec(dir);
	return true;
}

