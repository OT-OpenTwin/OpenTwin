// @otlicense
// File: GmshMeshCreation.cpp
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


#define _USE_MATH_DEFINES

#include "GmshMeshCreation.h"
#include "MeshingRun.h"
#include "Properties.h"
#include "StepWidthManager.h"
#include "ModelBuilder.h"
#include "MaterialManager.h"
#include "FaceAnnotationsManager.h"
#include "ObjectManager.h"
#include "ProgressLogger.h"
#include "ProximityMeshing.h"
#include "MeshWriter.h"
#include "PhysicalGroupsManager.h"

#include "OTModelAPI/ModelServiceAPI.h"

#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityMeshTet.h"
#include "OTModelEntities/EntityMaterial.h"
#include "OTModelEntities/EntityAnnotation.h"
#include "OTModelEntities/EntityAnnotationData.h"
#include "OTModelEntities/EntityMeshTetFace.h"
#include "OTModelEntities/EntityMeshTetItem.h"
#include "OTModelEntities/EntityMeshTetInfo.h"
#include "OTModelEntities/EntityMeshTetData.h"
#include "OTModelEntities/EntityMeshTetFaceData.h"
#include "OTModelEntities/TemplateDefaultManager.h"

#include "OTCADEntities/EntityGeometry.h"
#include "OTCADEntities/EntityFaceAnnotation.h"
#include "OTCADEntities/GeometryOperations.h"
#include "SelfIntersectionCheck.h"
#include "Application.h"

#include <set>
#include <unordered_map>
#include <algorithm>
#include <limits>
#include <cmath>
#include <cassert>

#include <gmsh.h_cwrap>

#include "BRepBuilderAPI_Copy.hxx"
#include "BRepBuilderAPI_MakeSolid.hxx"
#include "TopoDS_Solid.hxx"
#include "TopoDS_Shape.hxx"
#include "TopoDS_TShape.hxx"
#include "TopoDS.hxx"
#include "BRepAlgoAPI_Check.hxx"
#include "BRepPrimAPI_MakeBox.hxx"
#include "BRepAlgoAPI_Cut.hxx"
#include "TopExp_Explorer.hxx"
#include "BRepAdaptor_Surface.hxx"
#include "BRepLProp_SLProps.hxx"
#include "Standard_Handle.hxx"
#include "BRepAlgoAPI_Fuse.hxx"
#include "BRepPrimAPI_MakeSphere.hxx"

#include <chrono>
#include <thread>	

#include "OTCommunication/Msg.h"
#include "OTCommunication/ActionTypes.h"
#include "OTServiceFoundation/UiComponent.h"
#include "OTServiceFoundation/ModelComponent.h"


GmshMeshCreation::GmshMeshCreation(Application *app) : 
	application(app),
	entityMesh(nullptr),
	loggerRunning(false)
{

}

GmshMeshCreation::~GmshMeshCreation()
{

}

void GmshMeshCreation::updateMesh(EntityMeshTet *mesh)
{
	setUILock(true, MODEL_CHANGE);
	setProgressInformation("Preparing tetrahedral mesh", true);

	assert(mesh != nullptr);
	setEntityMesh(mesh);

	application->getModelComponent()->clearNewEntityList();

	// Get information about the materials folder
	std::string materialsFolder = "Materials";

	std::list<std::string> entityList{ materialsFolder };
	std::list<ot::EntityInformation> entityInfo;

	ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);

	assert(entityInfo.size() == 1);
	assert(entityInfo.front().getEntityName() == materialsFolder);

	ot::UID materialsFolderID = entityInfo.front().getEntityID();

	std::time_t totalTimer = time(nullptr);
	std::time_t timer = time(nullptr);
	
	reportTime("Time: Meshing started", timer, false);

	// Initialize the gmsh component
	gmsh::initialize();

	DataBase::instance().setWritingQueueEnabled(true);
	ot::ModelServiceAPI::enableMessageQueueing(true);

	bool completed = false;
	bool replaceMesh = false;
	Properties properties;
	ModelBuilder meshModelBuilder(application);		
	StepWidthManager stepWidthManager(application);
	FaceAnnotationsManager annotationsManager(application);
	ObjectManager objectManager(application);
	MeshWriter meshWriter(application, getEntityMesh());
	BoundingBox boundingBox;
	ProximityMeshing proximityMeshing(application);
	PhysicalGroupsManager groupsManager(application);

	std::list<std::pair<ot::UID, ot::UID>> inputDependencyList;
	std::list<std::pair<ot::UID, ot::UID>> outputDependencyList;

	try
	{
		// -----------------------------------------------------------------------------------------
		// In a first step, we load all necessary data for the meshing process 
		// (this will also create the input dependency list)
		// -----------------------------------------------------------------------------------------

		inputDependencyList.push_back(std::pair<ot::UID, ot::UID>(mesh->getEntityID(), mesh->getEntityStorageVersion()));  // Add ourselves to the dependency list (because of the properties)

		// Now create a list of all geometry entities in the model
		std::list<ot::UID> geometryEntitiesID = getAllGeometryEntitiesForMeshing();

		std::list<EntityGeometry *> geometryEntities = loadGeometryEntitiesAndBreps(geometryEntitiesID, inputDependencyList);

		properties.readSettings(getEntityMesh());

		meshModelBuilder.setStoreGeometry(properties.getStoreGeometry());

		MaterialManager materialManager(application);
		MeshingRun::check();
		materialManager.loadNecessaryMaterials(geometryEntities, properties, inputDependencyList);

		annotationsManager.loadAllFaceAnnotations(inputDependencyList);

		// -----------------------------------------------------------------------------------------
		// Check whether the mesh is up-to-date and does not need updating
		// -----------------------------------------------------------------------------------------
		
		inputDependencyList.sort();
		inputDependencyList.unique();

		MeshingRun::check();
		if (!meshNeedsUpdating(mesh, inputDependencyList) && MeshingRun::beginCommit())
		{
			// Nothing to do here. Stop the meshing process
			displayMessage("____________________________________________________________\n\nThe mesh is already up-to-date.\n\n");

			gmsh::finalize();

			closeProgressInformation();

			DataBase::instance().setWritingQueueEnabled(false);
			ot::ModelServiceAPI::enableMessageQueueing(false);

			setUILock(false, MODEL_CHANGE);
			return;
		}

		// Detach only the local copy. Keep the published mesh until commit.
		MeshingRun::check();
		getEntityMesh()->deleteMeshData();
		replaceMesh = true;

		// Create a new emtpy mesh data entity
		getEntityMesh()->setModified();
		getEntityMesh()->getMeshData()->setName(getEntityMesh()->getName() + "/Mesh");
		getEntityMesh()->getMeshData()->setEntityID(application->getModelComponent()->createEntityUID());

		// -----------------------------------------------------------------------------------------
		// Prepare the model for the meshing process
		// -----------------------------------------------------------------------------------------

		if (geometryEntities.empty())
		{
			throw std::string("ERROR: Mesh cannot be created, because no shapes are selected for meshing.\n\n");
		}

		boundingBox = ot::GeometryOperations::getBoundingBox(geometryEntities);

		stepWidthManager.determineBaseStepWidths(boundingBox, properties);

		gmsh::model::add("model");

		gmsh::option::setNumber("Mesh.Optimize",					properties.getMeshOptimization() ? 1 : 0);
		gmsh::option::setNumber("Mesh.Algorithm",					properties.getMeshAlg2D());
		gmsh::option::setNumber("Mesh.Algorithm3D",					properties.getMeshAlg3D());
		gmsh::option::setNumber("Mesh.MeshSizeExtendFromBoundary",	0);
		gmsh::option::setNumber("Mesh.MinimumCircleNodes",			3);

		displayMessage("____________________________________________________________\n\n"
					   "Tetrahedral mesh generation started.\n\n"
					   "1/3: Building mesh geometry model\n");

		reportTime("\tTime: Meshing preparation completed", timer, properties.getVerbose());

		setProgressInformation("Step 1/3 : Building mesh model", true);

		MeshingRun::check();
		meshModelBuilder.buildModel(getEntityMesh()->getName(), geometryEntities, properties, stepWidthManager, materialManager);

		reportTime("\tTime: Meshing geometry model build completed", timer, properties.getVerbose());

		annotationsManager.buildEntityNameToAnnotationsMap();

		for (auto entity : meshModelBuilder.getModelEntities())
		{
			MeshingRun::check();
			const TopoDS_Shape *shape = &((entity->getBrep()));
			std::string entityName    = entity->getName().substr(getEntityMesh()->getName().size() + 1);

			annotationsManager.buildFaceToAnnotationMap(entityName, entity->getBrepEntity());
			annotationsManager.buildIndexedFaceToAnnotationVector(shape);

			stepWidthManager.buildIndexedFaceToStepSizeVector(entity, shape, properties);

			gmsh::vectorpair output;
			gmsh::model::occ::importShapesNativePointer((const void *)shape, output, false);

			annotationsManager.buildTagToAnnotationMap(output);
			stepWidthManager.buildTagToAnnotationMap(output);

			objectManager.storeMeshElementsForEntity(entity, output);
		}

		if (!objectManager.hasAnyVolumes())
		{
			throw std::string("\nERROR: Topology error - no volumes coud be built for the model. Meshing failed.\n");
		}
		else
		{
			if (properties.getVerbose()) displayMessage("\tInfo: Mesh geometry model successfully built.\n");
		}

		// Build the internal mesh model represenation in gmsh
		MeshingRun::check();
		gmsh::model::occ::synchronize();

		MeshingRun::check();
		groupsManager.applyGroups(getEntityMesh(), & meshModelBuilder, &objectManager, &materialManager, &annotationsManager);

		reportTime("\tTime: Gmsh model build completed", timer, properties.getVerbose());

		// -----------------------------------------------------------------------------------------
		// Apply the step with settings for the meshing
		// -----------------------------------------------------------------------------------------

		// Apply the basic volumetric mesh step settings if needed (either local for the shape or global)
		for (auto entity : meshModelBuilder.getModelEntities())
		{		
			stepWidthManager.applyVolumeMeshStepWidthToEntity(entity, objectManager, properties);
		}

		// Now we apply the curvature refinement to all faces
		stepWidthManager.applyCurvatureMeshStepWidthToEntities();

		// Now apply the user defined refinements for individual faces and refinement points
		stepWidthManager.applyUserDefinedRefinmentsToFacesAndPoints(properties.getRefinementStep(), properties.getRefinementList());

		if (stepWidthManager.hasAnyRefinementPoints())
		{
			// If we have refinement points, then we need to switch to the MeshAdapt algorithm
			gmsh::option::setNumber("Mesh.Algorithm", 1);
		}

		// Finally, we need to set all refinements for volumes, faces, edges and points in the mesh generator
		MeshingRun::check();
		stepWidthManager.apply2DRefinementsToMesher(properties.getRefinementStep(), properties.getRefinementRadius());
		reportTime("\tTime: Gmsh mesh refinement settings completed", timer, properties.getVerbose());

		displayMessage("2/3: Generating surface mesh\n");
		setProgressInformation("Step 2/3: Generating surface mesh", false);
		setProgress(0);

		// -----------------------------------------------------------------------------------------
		// Perform the actual mesh generation
		// -----------------------------------------------------------------------------------------

		// Perform the 2D mesh generation 
		ProgressLogger logger(application);
		logger.startLogger2D(properties.getVerbose());

		try
		{
			gmsh::model::mesh::generate(2);
		}
		catch (int ierr)
		{
			throw std::string("ERROR in surface mesh generation. Error code: " + std::to_string(ierr) + "\n");
		}
		catch (std::string error)
		{
			throw std::string("ERROR in surface mesh generation. Error code: " + error + "\n");
		}
		catch (...)
		{
			throw std::string("ERROR in surface mesh generation. Error code: unknown\n");
		}

		MeshingRun::check();
		logger.stopLogger2D();
		reportTime("\tTime: Gmsh surface meshing completed", timer, properties.getVerbose());

		// No we perform proximity meshing if active
		bool surfaceMeshIsValid = true;
		if (properties.getProximityMeshing() != 0)
		{
			surfaceMeshIsValid = proximityMeshing.fixMeshIntersections(getEntityMesh()->getName(), properties.getProximityMeshing(), &logger, &stepWidthManager, properties.getVerbose());
			reportTime("\tProximits meshing completed", timer,  properties.getVerbose());
		}

		bool volumeMeshGenerated = false;
		if (surfaceMeshIsValid)
		{
			// Now we apply the volumetric refinements
			MeshingRun::check();
			stepWidthManager.apply3DRefinementsToMesher(properties.getUseDistanceForVolumeMeshRefinement(), properties.getRefinementStep(), properties.getRefinementRadius());

			// Now we generate the volume mesh
			displayMessage("3/3: Generating volume mesh\n");

			if (properties.getMeshAlg3D() == 10 || properties.getMeshAlg3D() == 11)
			{
				// Parallel meshers do not report the conventional Delaunay progress.
				setProgressInformation("Step 3/3: Generating volume mesh", true);
			}
			else
			{
				// Use a conventional mesher (progress information available)
				setProgressInformation("Step 3/3: Generating volume mesh", false);
				setProgress(0);
			}

			logger.startLogger3D(properties.getVerbose());

			try
			{
				gmsh::model::mesh::generate(3);

				MeshingRun::check();
				// Now we apply the element curvature
				if (properties.getElementOrder() > 1)
				{
					gmsh::model::mesh::setOrder(properties.getElementOrder());
				}
				volumeMeshGenerated = true;
			}
			catch (const MeshingRun::Cancelled&) { throw; }
			catch (int ierr)
			{
				displayMessage("ERROR in volume mesh generation. Error code: " + std::to_string(ierr) + "\n");
				logger.showLogMessages(false);
			}
			catch (std::string error)
			{
				if (properties.getMeshAlg3D() == 10) error += " - please consider refining the mesh or switching to the Delauney type volume mesher.";

				displayMessage("ERROR in volume mesh generation: " + error + "\n");
				logger.showLogMessages(false);
			}
			catch (...)
			{
				displayMessage("ERROR in volume mesh generation. Error code: unknown\n");
				logger.showLogMessages(false);
			}

			MeshingRun::check();
			logger.stopLogger3D();

			reportTime("\tTime: Gmsh volume meshing completed", timer, properties.getVerbose());
		}

		// -----------------------------------------------------------------------------------------
		// Convert and store the results
		// -----------------------------------------------------------------------------------------

		setProgressInformation("Checking and storing mesh", true);

		// Correct the Gmsh nodes before copying coordinates or exporting the mesh.
		std::vector<size_t> triangles, tetrahedra, degenerateTriangles, degenerateTetrahedra;
		if (volumeMeshGenerated)
		{
			triangles = findNegativeJacobians(2, &degenerateTriangles);
			tetrahedra = findNegativeJacobians(3, &degenerateTetrahedra);
			const size_t initialErrors = triangles.size() + tetrahedra.size();
			if (initialErrors && properties.getElementOrder() > 1)
			{
				setProgressInformation("Reducing curvature at inverted elements", true);
				displayMessage("Local curvature correction: " + std::to_string(initialErrors) + " inverted elements.\n");
				size_t beforeExpansion = initialErrors;
				const int reduction = reduceCurvature(triangles, tetrahedra,
					[this, &beforeExpansion](int pass, size_t corrected, size_t remaining) {
						beforeExpansion = remaining;
						displayMessage("  Pass " + std::to_string(pass) + ": " + std::to_string(corrected) +
							" corrected, " + std::to_string(remaining) + " remaining.\n");
					});
				if (beforeExpansion)
				{
					const size_t remaining = triangles.size() + tetrahedra.size();
					displayMessage("  Local patch expansion: " + std::to_string(beforeExpansion - remaining) +
						" corrected, " + std::to_string(remaining) + " remaining.\n");
				}
				displayMessage("  Maximum curvature reduction: " + std::to_string(reduction) + "%.\n");
				setProgressInformation("Checking and storing mesh", true);
				// Moving shared nodes can also change the quality of adjacent elements.
				triangles = findNegativeJacobians(2, &degenerateTriangles);
				tetrahedra = findNegativeJacobians(3, &degenerateTetrahedra);
			}
		}

		// We now convert the mesh data from gmsh into internal data structures
		// First we convert the nodes and store them in the mesh entity
		MeshingRun::check();
		meshWriter.convertAndStoreNodes();

		// In a next step, we convert all mesh faces and store them as triangle lists in the mesh entity
		MeshingRun::check();
		meshWriter.convertFaces();

		reportTime("\tTime: Mesh nodes and faces converted", timer, properties.getVerbose());

		// In a next step, process each mesh entity and create a corresponding mesh item to store the surface mesh and volume mesh
		objectManager.writeMeshEntities(&meshWriter, &annotationsManager, &logger, entityMesh, materialsFolder, materialsFolderID);

		// Now store all mesh face entities
		MeshingRun::check();
		meshWriter.storeFaces();
		reportTime("\tTime: Entity mesh information converted (face lists and volume meshes)", timer, properties.getVerbose());

		// Next we write the gmsh mesh file into the database
		MeshingRun::check();
		meshWriter.storeMeshFile();

		// Now store potential error annotations from proximity meshing
		proximityMeshing.storeErrorAnnotations();

		if (!triangles.empty() || !tetrahedra.empty())
		{
			displayMessage("WARNING: Negative Jacobians in " + std::to_string(triangles.size()) +
				" triangles and " + std::to_string(tetrahedra.size()) +
				" tetrahedra. See Mesh Errors for their locations.\n");
			storeJacobianErrors(2, triangles);
			storeJacobianErrors(3, tetrahedra);
		}
		if (!degenerateTriangles.empty() || !degenerateTetrahedra.empty())
		{
			displayMessage("WARNING: Degenerate or nearly degenerate elements detected: " +
				std::to_string(degenerateTriangles.size()) + " triangles and " +
				std::to_string(degenerateTetrahedra.size()) + " tetrahedra. The solver may fail. "
				"See Mesh Errors for their locations.\n");
			storeJacobianErrors(2, degenerateTriangles, "Degenerate");
			storeJacobianErrors(3, degenerateTetrahedra, "Degenerate");
		}

		// Now we analyze the error points and determine which faces they belong to
		MeshingRun::check();
		meshWriter.analyzeErrorPoints(&boundingBox);

		entityMesh->setMeshValid(true);

		completed = true;
	}
	catch (const MeshingRun::Cancelled&)
	{
		// The progress logger has joined its worker before Gmsh is finalized.
	}
	catch (std::string &error)
	{
		if (!MeshingRun::cancelled()) displayMessage(error);
	}
	catch (...)
	{
		if (!MeshingRun::cancelled()) displayMessage("ERROR: Unknown error occurred\n");
	}

	// Terminate the gmsh component
	gmsh::finalize();

	auto discardMesh = [&]() {
		application->getModelComponent()->clearNewEntityList();
		DataBase::instance().setWritingQueueEnabled(false);
		ot::ModelServiceAPI::enableMessageQueueing(false);
		if (replaceMesh && getEntityMesh()->hasMeshDataLoaded())
		{
			// deleteMeshData only detaches the pointer. This unpublished copy is ours.
			auto* data = getEntityMesh()->getMeshData();
			getEntityMesh()->deleteMeshData();
			delete data;
		}
		displayMessage("\nTetrahedral meshing aborted by user.\n");
		closeProgressInformation();
		setUILock(false, MODEL_CHANGE);
	};
	if (MeshingRun::cancelled()) return discardMesh();

	if (getEntityMesh()->hasMeshDataLoaded())
	{
		// Write the properties of the mesh data entity
		EntityPropertiesBoolean::createProperty("Mesh Visualization", "Show volume mesh", false, "", getEntityMesh()->getMeshData()->getProperties());

		EntityPropertiesString::createProperty("Mesh Dimensions", "Number of nodes", std::to_string(meshWriter.getNumberOfNodes()), "", getEntityMesh()->getMeshData()->getProperties());
		EntityPropertiesString::createProperty("Mesh Dimensions", "Number of triangles", std::to_string(meshWriter.getNumberOfTriangles()), "", getEntityMesh()->getMeshData()->getProperties());
		EntityPropertiesString::createProperty("Mesh Dimensions", "Number of tetrahedrons", std::to_string(meshWriter.getNumberOfTets()), "", getEntityMesh()->getMeshData()->getProperties());

		getEntityMesh()->getMeshData()->getProperties().getProperty("Number of nodes")->setReadOnly(true);
		getEntityMesh()->getMeshData()->getProperties().getProperty("Number of triangles")->setReadOnly(true);
		getEntityMesh()->getMeshData()->getProperties().getProperty("Number of tetrahedrons")->setReadOnly(true);

		// Store the mesh data entity
		getEntityMesh()->storeMeshData();
		application->getModelComponent()->addNewTopologyEntity(getEntityMesh()->getMeshData()->getEntityID(),
															   getEntityMesh()->getMeshData()->getEntityStorageVersion(),
															   false);
	}

	// Get the information of all newly created entities as output dependency
	application->getModelComponent()->getListOfNewEntities(outputDependencyList);

	getEntityMesh()->storeToDataBase();
	application->getModelComponent()->addNewTopologyEntity(getEntityMesh()->getEntityID(), 
														   getEntityMesh()->getEntityStorageVersion(), 
														   false);

	// We release the mesh data from memory (since it is already stored in the data base)
	getEntityMesh()->releaseMeshData(); 

	// Turn off the write queue (this will store all entities in the data base)
	DataBase::instance().setWritingQueueEnabled(false);
	if (!MeshingRun::beginCommit()) return discardMesh();

	// From here on the model service must finish replacing the old hierarchy.
	if (application->getUiComponent()) application->getUiComponent()->setProgressInformation("Publishing tetrahedral mesh", true);
	if (replaceMesh) deleteMesh();
	ot::ModelServiceAPI::enableMessageQueueing(false);
	if (completed)
	{
		displayMessage("\nTetrahedral mesh generation completed.\n\n"
					   "Mesh statistics:\n"
					   "  Number of nodes       :\t" + std::to_string(meshWriter.getNumberOfNodes()) + "\n"
					   "  Number of triangles   :\t" + std::to_string(meshWriter.getNumberOfTriangles()) + "\n"
					   "  Number of tetrahedrons:\t" + std::to_string(meshWriter.getNumberOfTets()) + "\n\n");

		meshWriter.displayShapesWithoutTets();

		hideAllOtherEntities(getEntityMesh());
	}

	reportTime("\tTime: Mesh items stored to data base", timer, properties.getVerbose());

	// Finally store newly created entities in the model. Due to building the hierarchy in the model service, this 
	// might update the entity versions. Therefore, we do not save the model here.
	application->getModelComponent()->storeNewEntities("", false, false);
	ot::ModelServiceAPI::storeAllEntitiesToDataBase();  // Make sure that the modeler writes all entities to update their save versions before we get them here

	// Now update the versions of the input and output depencencies according to the current state
	application->getModelComponent()->updateEntityVersions(inputDependencyList);
	application->getModelComponent()->updateEntityVersions(outputDependencyList);

	// Now the mesh entity was stored and potentially modified by the model service when saving. Therefore we need to load the
	// mesh entity again here and just add the dependency information
	ot::EntityInformation updatedMeshEntityInfo;
	ot::ModelServiceAPI::getEntityInformation(getEntityMesh()->getName(), updatedMeshEntityInfo);

	EntityMesh* updatedMeshEntity = dynamic_cast<EntityMesh*>(ot::EntityAPI::readEntityFromEntityIDandVersion(updatedMeshEntityInfo.getEntityID(), updatedMeshEntityInfo.getEntityVersion()));
	assert(updatedMeshEntity != nullptr);

	if (updatedMeshEntity != nullptr)
	{
		updatedMeshEntity->setInputDependency(inputDependencyList);		// The mesh entity is part of the input dependency, but will be updated to the latest version while saving automatically.
		updatedMeshEntity->setOutputDependency(outputDependencyList);
		updatedMeshEntity->storeToDataBase();

		// Finally store the new model state (and save the updated mesh entity)
		ot::UIDList topologyEntityIDs = { updatedMeshEntity->getEntityID() };
		ot::UIDList topologyEntityVersions = { updatedMeshEntity->getEntityStorageVersion() };
		ot::ModelServiceAPI::updateTopologyEntities(topologyEntityIDs, topologyEntityVersions, "update tetrahedral mesh: " + mesh->getName(), false, true);
	}
	else
	{
		// Just save the new state
		ot::ModelServiceAPI::modelChangeOperationCompleted("update tetrahedral mesh: " + mesh->getName());
	}

	closeProgressInformation();
	setUILock(false, MODEL_CHANGE);
}

std::vector<size_t> GmshMeshCreation::findNegativeJacobians(int dimension, std::vector<size_t>* degenerate)
{
	std::vector<size_t> invalid;
	if (degenerate) degenerate->clear();
	// Limit temporary connectivity data to one CAD face or volume at a time.
	gmsh::vectorpair entities;
	gmsh::model::getEntities(entities, dimension);
	for (const auto& entity : entities)
	{
		MeshingRun::check();
		std::vector<int> types;
		std::vector<std::vector<size_t>> elements, nodes;
		gmsh::model::mesh::getElements(types, elements, nodes, dimension, entity.second);
		for (const auto& tags : elements)
		{
			std::vector<double> determinants;
			gmsh::model::mesh::getElementQualities(tags, determinants, "minDetJac");
			std::vector<double> lengths;
			if (degenerate) gmsh::model::mesh::getElementQualities(tags, lengths, "maxEdge");
			for (size_t i = 0; i < determinants.size(); ++i)
			{
				if (determinants[i] < 0.) invalid.push_back(tags[i]);
				else if (degenerate)
				{
					// Scale the roundoff tolerance by the local area or volume, independent of model units.
					const double length = lengths[i];
					const double scale = length * length * (dimension == 3 ? length : 1.);
					const double tolerance = 64. * std::numeric_limits<double>::epsilon() * scale;
					// Gmsh returns DBL_MAX for a collapsed triangle without a defined normal.
					if (!std::isfinite(determinants[i]) || determinants[i] == std::numeric_limits<double>::max() || determinants[i] <= tolerance)
					{
						degenerate->push_back(tags[i]);
					}
				}
			}
		}
	}
	return invalid;
}

namespace
{
	struct CurvedNode
	{
		std::vector<double> original, linear, parameters;
		std::vector<size_t> neighbours;
		int reduction = 0;

		void move(size_t tag, int percent) const
		{
			std::vector<double> point(3);
			for (int k = 0; k < 3; ++k)
			{
				point[k] = std::lerp(original[k], linear[k], percent / 100.);
			}
			gmsh::model::mesh::setNode(tag, point, parameters);
		}
	};

	using CurvedNodes = std::unordered_map<size_t, CurvedNode>;

	std::vector<size_t> collectCurvedNodes(size_t element, CurvedNodes& candidates, const CurvedNodes* known = nullptr)
	{
		int type, dim, tag, order, count, corners;
		std::vector<size_t> nodes;
		gmsh::model::mesh::getElement(element, type, nodes, dim, tag);
		std::string name;
		std::vector<double> reference;
		gmsh::model::mesh::getElementProperties(type, name, dim, order, count, reference, corners);
		if (corners != dim + 1 || order < 2) return {};

		std::vector<double> vertices[4], parameters;
		int nodeDim, nodeTag;
		for (int i = 0; i < corners; ++i)
		{
			gmsh::model::mesh::getNode(nodes[i], vertices[i], parameters, nodeDim, nodeTag);
		}

		// Reference simplex coordinates also cover cubic edge and face nodes.
		for (int i = corners; i < count; ++i)
		{
			if (candidates.count(nodes[i]) || (known && known->count(nodes[i]))) continue;
			CurvedNode node;
			// Cubic elements can also have displaced nodes on internal faces.
			gmsh::model::mesh::getNode(nodes[i], node.original, node.parameters, nodeDim, nodeTag);
			node.linear = vertices[0];
			double offset = 0., scale = 0.;
			for (int k = 0; k < 3; ++k)
			{
				for (int j = 0; j < dim; ++j)
				{
					const double edge = vertices[j + 1][k] - vertices[0][k];
					node.linear[k] += reference[i * dim + j] * edge;
					scale = std::max(scale, std::abs(edge));
				}
				offset = std::max(offset, std::abs(node.original[k] - node.linear[k]));
				scale = std::max(scale, std::abs(node.original[k]));
			}
			if (offset > 64. * std::numeric_limits<double>::epsilon() * scale)
			{
				candidates.emplace(nodes[i], std::move(node));
			}
		}
		return nodes;
	}

	void collectNeighbours(CurvedNodes& candidates)
	{
		// Track all triangles and tetrahedra sharing a node we might move.
		gmsh::vectorpair entities;
		gmsh::model::getEntities(entities);
		for (const auto& [dim, tag] : entities)
		{
			MeshingRun::check();
			if (dim != 2 && dim != 3) continue;
			std::vector<int> types;
			std::vector<std::vector<size_t>> elements, nodes;
			gmsh::model::mesh::getElements(types, elements, nodes, dim, tag);
			for (size_t t = 0; t < types.size(); ++t)
			{
				if (elements[t].empty()) continue;
				const size_t stride = nodes[t].size() / elements[t].size();
				for (size_t i = 0; i < nodes[t].size(); ++i)
				{
					auto found = candidates.find(nodes[t][i]);
					if (found != candidates.end()) found->second.neighbours.push_back(elements[t][i / stride]);
				}
			}
		}
	}

	int correctElement(size_t element, CurvedNodes& candidates, bool includeInvertedNeighbours)
	{
		std::vector<double> quality;
		gmsh::model::mesh::getElementQualities({ element }, quality, "minDetJac");
		if (quality.front() >= 0.) return 0; // Already corrected through a shared node.

		std::set<size_t> movable, adjacent;
		auto include = [&](size_t current) {
			int type, dim, tag;
			std::vector<size_t> nodes;
			gmsh::model::mesh::getElement(current, type, nodes, dim, tag);
			for (size_t id : nodes)
			{
				auto found = candidates.find(id);
				if (found == candidates.end() || found->second.reduction == 100) continue;
				movable.insert(id);
				adjacent.insert(found->second.neighbours.begin(), found->second.neighbours.end());
			}
		};
		include(element);
		if (movable.empty()) return 0;

		// Inverted neighbours sharing curved nodes can require a coordinated move.
		if (includeInvertedNeighbours)
		{
			std::vector<size_t> ring(adjacent.begin(), adjacent.end());
			gmsh::model::mesh::getElementQualities(ring, quality, "minDetJac");
			for (size_t i = 0; i < ring.size(); ++i)
			{
				if (quality[i] < 0. && ring[i] != element) include(ring[i]);
			}
		}

		std::vector<size_t> neighbours(adjacent.begin(), adjacent.end());
		std::vector<double> before;
		gmsh::model::mesh::getElementQualities(neighbours, before, "minDetJac");
		for (int percent = 5; percent <= 100; percent += 5)
		{
			for (size_t id : movable)
			{
				const auto& node = candidates.at(id);
				if (percent > node.reduction) node.move(id, percent);
			}
			gmsh::model::mesh::getElementQualities({ element }, quality, "minDetJac");
			if (!(quality.front() > 0.)) continue;

			// A correction must not invert a neighbour or worsen a remaining defect.
			gmsh::model::mesh::getElementQualities(neighbours, quality, "minDetJac");
			bool safe = true;
			for (size_t i = 0; i < neighbours.size(); ++i)
			{
				const bool improvedDefect = quality[i] < 0. && quality[i] > before[i];
				if (!std::isfinite(quality[i]) || (quality[i] <= 0. && quality[i] != before[i] && !improvedDefect))
				{
					safe = false;
					break;
				}
			}
			if (!safe) continue;
			for (size_t id : movable)
			{
				auto& node = candidates.at(id);
				node.reduction = std::max(node.reduction, percent);
			}
			return percent;
		}

		for (size_t id : movable)
		{
			const auto& node = candidates.at(id);
			node.move(id, node.reduction);
		}
		return 0;
	}

	// Include only the newly invalid neighbours. Nodes already indexed retain
	// their original geometry and the reduction accepted by earlier passes.
	void extendPatch(const std::vector<size_t>& elements, CurvedNodes& candidates,
		std::set<size_t>& patch, int percent)
	{
		CurvedNodes extra;
		for (size_t element : elements)
		{
			MeshingRun::check();
			for (size_t id : collectCurvedNodes(element, extra, &candidates))
			{
				auto existing = candidates.find(id);
				if (existing != candidates.end() && existing->second.reduction < percent) patch.insert(id);
			}
		}
		if (!extra.empty())
		{
			collectNeighbours(extra);
			for (const auto& entry : extra) patch.insert(entry.first);
			candidates.merge(extra);
		}
	}

	int correctPatch(size_t element, CurvedNodes& candidates, int maxRings)
	{
		constexpr size_t maxNodes = 64;
		std::vector<double> quality;
		gmsh::model::mesh::getElementQualities({ element }, quality, "minDetJac");
		if (quality.front() >= 0.) return 0;

		// All curved nodes of the original inverted element are already indexed.
		int type, dim, tag;
		std::vector<size_t> nodes;
		gmsh::model::mesh::getElement(element, type, nodes, dim, tag);
		for (int percent = 5; percent <= 100; percent += 5)
		{
			std::set<size_t> patch, moved, adjacent;
			std::vector<size_t> invalid;
			for (size_t id : nodes)
			{
				auto found = candidates.find(id);
				if (found != candidates.end() && found->second.reduction < percent) patch.insert(id);
			}
			auto restore = [&]() {
				for (size_t id : moved)
				{
					const auto& node = candidates.at(id);
					node.move(id, node.reduction);
				}
			};

			try
			{
				for (int ring = 0; ring <= maxRings; ++ring)
				{
					if (ring > 0) extendPatch(invalid, candidates, patch, percent);
					if (patch.size() == moved.size() || patch.size() > maxNodes) break;
					for (size_t id : patch)
					{
						if (!moved.insert(id).second) continue;
						const auto& node = candidates.at(id);
						node.move(id, percent);
						adjacent.insert(node.neighbours.begin(), node.neighbours.end());
					}

					// Expanding to neighbours cannot further move the seed at this percentage.
					gmsh::model::mesh::getElementQualities({ element }, quality, "minDetJac");
					if (!(quality.front() > 0.)) break;

					std::vector<size_t> tags(adjacent.begin(), adjacent.end());
					gmsh::model::mesh::getElementQualities(tags, quality, "minDetJac");
					invalid.clear();
					for (size_t i = 0; i < tags.size(); ++i)
					{
						if (!(quality[i] > 0.) || !std::isfinite(quality[i])) invalid.push_back(tags[i]);
					}
					if (invalid.empty())
					{
						for (size_t id : moved) candidates.at(id).reduction = percent;
						return percent;
					}
				}
			}
			catch (...)
			{
				restore();
				throw;
			}
			restore();
		}
		return 0;
	}
}

int GmshMeshCreation::reduceCurvature(std::vector<size_t>& triangles, std::vector<size_t>& tetrahedra,
	const PassReporter& report, int maxRings)
{
	// Keep original coordinates and accepted reductions across all passes.
	CurvedNodes candidates;
	for (size_t tag : triangles) collectCurvedNodes(tag, candidates);
	for (size_t tag : tetrahedra) collectCurvedNodes(tag, candidates);
	if (candidates.empty()) return 0;

	collectNeighbours(candidates);
	int maximum = 0;
	constexpr int maxPasses = 5;
	for (int pass = 1; pass <= maxPasses; ++pass)
	{
		std::vector<size_t> pending(triangles);
		pending.insert(pending.end(), tetrahedra.begin(), tetrahedra.end());
		std::sort(pending.begin(), pending.end());
		for (size_t tag : pending)
		{
			MeshingRun::check();
			int reduction = correctElement(tag, candidates, false);
			if (!reduction) reduction = correctElement(tag, candidates, true);
			maximum = std::max(maximum, reduction);
		}

		triangles = findNegativeJacobians(2);
		tetrahedra = findNegativeJacobians(3);
		const size_t remaining = triangles.size() + tetrahedra.size();
		const size_t corrected = pending.size() - std::min(pending.size(), remaining);
		if (report) report(pass, corrected, remaining);
		if (!remaining || !corrected) break;
	}
	if (maxRings > 0 && (!triangles.empty() || !tetrahedra.empty()))
	{
		int patchMaximum = 0;
		for (size_t tag : triangles) patchMaximum = std::max(patchMaximum, correctPatch(tag, candidates, maxRings));
		for (size_t tag : tetrahedra) patchMaximum = std::max(patchMaximum, correctPatch(tag, candidates, maxRings));
		if (patchMaximum > 0)
		{
			maximum = std::max(maximum, patchMaximum);
			triangles = findNegativeJacobians(2);
			tetrahedra = findNegativeJacobians(3);
		}
	}
	return maximum;
}

void GmshMeshCreation::storeJacobianErrors(int dimension, const std::vector<size_t>& elements, const std::string& reason)
{
	if (elements.empty()) return;

	auto model = application->getModelComponent();
	EntityAnnotation annotation(model->createEntityUID(), nullptr, nullptr, nullptr);
	annotation.setName(entityMesh->getName() + "/Mesh Errors/" + reason + " " +
		(dimension == 2 ? "triangles" : "tetrahedra"));
	annotation.setInitiallyHidden(true);

	for (size_t element : elements)
	{
		MeshingRun::check();
		int type, dim, tag;
		std::vector<size_t> nodes;
		gmsh::model::mesh::getElement(element, type, nodes, dim, tag);

		// Mark the whole element using its corner nodes, also for curved elements.
		std::vector<double> corners[4], parameters;
		for (int i = 0; i <= dimension; ++i)
		{
			gmsh::model::mesh::getNode(nodes[i], corners[i], parameters, dim, tag);
		}
		auto addFace = [&](int i, int j, int k) {
			annotation.addTriangle(corners[i][0], corners[i][1], corners[i][2],
				corners[j][0], corners[j][1], corners[j][2],
				corners[k][0], corners[k][1], corners[k][2], 1., 0., 0.);
		};
		addFace(0, 2, 1);
		if (dimension == 3)
		{
			addFace(0, 1, 3);
			addFace(1, 2, 3);
			addFace(2, 0, 3);
		}
	}

	annotation.storeToDataBase();
	model->addNewTopologyEntity(annotation.getEntityID(), annotation.getEntityStorageVersion(), true);
	model->addNewDataEntity(annotation.getAnnotationData()->getEntityID(),
		annotation.getAnnotationData()->getEntityStorageVersion(), annotation.getEntityID());
}

void GmshMeshCreation::deleteMesh(void)
{
	std::list<std::string> entityNameList;
	entityNameList.push_back(getEntityMesh()->getName() + "/Geometry");
	entityNameList.push_back(getEntityMesh()->getName() + "/Mesh");
	entityNameList.push_back(getEntityMesh()->getName() + "/Mesh Errors");
	entityNameList.push_back(getEntityMesh()->getName() + "/Mesh Warnings");

	ot::ModelServiceAPI::deleteEntitiesFromModel(entityNameList, false);

}

std::list<ot::UID> GmshMeshCreation::getAllGeometryEntitiesForMeshing(void)
{
	ot::JsonDocument requestDoc;
	requestDoc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_GetAllGeometryEntitiesForMeshing, requestDoc.GetAllocator()), requestDoc.GetAllocator());

	std::string response;
	application->getModelComponent()->sendMessage(false, requestDoc, response);

	ot::JsonDocument responseDoc;
	responseDoc.fromJson(response);
	
	std::list<ot::UID> entityIDs;
	entityIDs = ot::json::getUInt64List(responseDoc, OT_ACTION_PARAM_MODEL_EntityIDList);

	return entityIDs;
}

void GmshMeshCreation::reportTime(const std::string &message, std::time_t &timer, bool verbose)
{
	double seconds = difftime(time(nullptr), timer);

	std::cout << message << ": " << seconds << " sec." << std::endl;

	if (verbose)
	{
		displayMessage(message + ": " + std::to_string(seconds) + " sec.\n");
	}

	timer = time(nullptr);
}

std::list<EntityGeometry *> GmshMeshCreation::loadGeometryEntitiesAndBreps(std::list<ot::UID> &geometryEntitiesID, std::list<std::pair<ot::UID, ot::UID>> &inputDependencyList)
{
	if (geometryEntitiesID.empty())
	{
		throw std::string("ERROR: Mesh cannot be created, because no shapes are selected for meshing.\n\n");
	}

	// Now load all geometry entities in the model
	application->prefetchDocumentsFromStorage(geometryEntitiesID);
	
	std::list<EntityGeometry *> geometryEntities;

	for (auto entityID : geometryEntitiesID)
	{
		MeshingRun::check();
		ot::UID entityVersion = application->getPrefetchedEntityVersion(entityID);
		EntityGeometry *geom = dynamic_cast<EntityGeometry *>(ot::EntityAPI::readEntityFromEntityIDandVersion(entityID, entityVersion));

		inputDependencyList.push_back(std::pair<ot::UID, ot::UID>(entityID, entityVersion));

		if (geom == nullptr)
		{
			std::string error = "ERROR: Unable to load geometry entity (" + std::to_string(entityID) + ", " + std::to_string(entityVersion) + ")\n\n";
			throw error;
		}
		else
		{
			geometryEntities.push_back(geom);
		}
	}

	// In the following we need the Brep description for each object.
	// Now loop through every geometry entity and check which data base objects will need to be loaded for pre-fetching
	std::list<ot::UID> prefetchIds;
	std::list<EntityBase *> allEntities;

	for (EntityGeometry *geomEntity : geometryEntities)
	{
		MeshingRun::check();
		geomEntity->addPrefetchingRequirementsForBrep(prefetchIds);
		allEntities.push_back(geomEntity);
	}

	application->prefetchDocumentsFromStorage(prefetchIds);

	// Now load the breps and assign them to the geometry entities
	for (EntityGeometry *geomEntity : geometryEntities)
	{
		MeshingRun::check();
		ot::UID brepID = geomEntity->getBrepStorageObjectID();
		ot::UID brepVersion = application->getPrefetchedEntityVersion(brepID);

		EntityBrep *brep = dynamic_cast<EntityBrep *>(ot::EntityAPI::readEntityFromEntityIDandVersion(brepID, brepVersion));

		inputDependencyList.push_back(std::pair<ot::UID, ot::UID>(brepID, brepVersion));

		geomEntity->setBrepEntity(brep);
	}

	return geometryEntities;
}

void GmshMeshCreation::setProgress(int percentage)
{
	assert(application != nullptr);

	if (application->getUiComponent())
	{
		application->getUiComponent()->setProgress(percentage);
	}
}

void GmshMeshCreation::displayMessage(std::string message)
{
	assert(application != nullptr);

	if (application->getUiComponent())
	{
		application->getUiComponent()->displayMessage(message);
	}
}

void GmshMeshCreation::setProgressInformation(std::string message, bool continuous)
{
	assert(application != nullptr);

	if (application->getUiComponent())
	{
		application->getUiComponent()->setProgressInformation(message, continuous, true);
	}
}

void GmshMeshCreation::closeProgressInformation(void)
{
	assert(application != nullptr);

	if (application->getUiComponent())
	{
		application->getUiComponent()->closeProgressInformation();
	}
}

void GmshMeshCreation::setUILock(bool flag, lockType type)
{
	assert(application != nullptr);

	if (application->getUiComponent())
	{
		static int count = 0;

		if (flag)
		{
			if (count == 0)
			{
				ot::LockTypes f;

				switch (type)
				{
				case ANY_OPERATION:
					f.set(ot::LockType::All);
					break;
				case MODEL_CHANGE:
					f.set(ot::LockType::ModelWrite);
					f.set(ot::LockType::NavigationWrite);
					f.set(ot::LockType::ViewWrite);
					f.set(ot::LockType::Properties);
					break;
				default:
					assert(0); // Unknown lock type
					f.set(ot::LockType::All);
				}

				application->getUiComponent()->lockUI(f);
			}

			count++;
		}
		else
		{
			assert(count > 0);
			if (count > 0)
			{
				count--;

				if (count == 0)
				{
					ot::LockTypes f;

					switch (type)
					{
					case ANY_OPERATION:
						f.set(ot::LockType::All);
						break;
					case MODEL_CHANGE:
						f.set(ot::LockType::ModelWrite);
						f.set(ot::LockType::NavigationWrite);
						f.set(ot::LockType::ViewWrite);
						f.set(ot::LockType::Properties);
						break;
					default:
						assert(0); // Unknown lock type
						f.set(ot::LockType::All);
					}

					application->getUiComponent()->unlockUI(f);
				}
			}
		}
	}
}

void GmshMeshCreation::hideAllOtherEntities(EntityMeshTet *thisMesh)
{
	ot::JsonDocument docHideGeometry;
	docHideGeometry.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_OBJ_HideBranch, docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());
	docHideGeometry.AddMember(OT_ACTION_PARAM_MODEL_ID, ot::ModelServiceAPI::getCurrentVisualizationModelID(), docHideGeometry.GetAllocator());
	docHideGeometry.AddMember(OT_ACTION_PARAM_MODEL_ITM_BRANCH, ot::JsonString("Geometry", docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());

	std::string tmp;
	application->getUiComponent()->sendMessage(true, docHideGeometry, tmp);

	ot::JsonDocument docHideMeshes;
	docHideMeshes.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_OBJ_HideBranch, docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());
	docHideMeshes.AddMember(OT_ACTION_PARAM_MODEL_ID, ot::ModelServiceAPI::getCurrentVisualizationModelID(), docHideGeometry.GetAllocator());
	docHideMeshes.AddMember(OT_ACTION_PARAM_MODEL_ITM_BRANCH, ot::JsonString("Meshes", docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());

	application->getUiComponent()->sendMessage(true, docHideMeshes, tmp);

	ot::JsonDocument docShowMesh;
	docShowMesh.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_OBJ_ShowBranch, docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());
	docShowMesh.AddMember(OT_ACTION_PARAM_MODEL_ID, ot::ModelServiceAPI::getCurrentVisualizationModelID(), docHideGeometry.GetAllocator());
	docShowMesh.AddMember(OT_ACTION_PARAM_MODEL_ITM_BRANCH, ot::JsonString(thisMesh->getName(), docHideGeometry.GetAllocator()), docHideGeometry.GetAllocator());

	application->getUiComponent()->sendMessage(true, docShowMesh, tmp);
}

bool GmshMeshCreation::meshNeedsUpdating(EntityMeshTet* mesh, const std::list<std::pair<ot::UID, ot::UID>> &currentInputDependencyList)
{
	// First, we need to check whether the new check has delivered the same dependencies as the ones which are already stored.
	std::list<std::pair<ot::UID, ot::UID>> previousInputDependencyList;
	mesh->getInputDependency(previousInputDependencyList);

	if (currentInputDependencyList.size() != previousInputDependencyList.size()) return true; // The number of dependencies is different -> mesh needs to be updated

	// Now we have the same count of dependencies in both lists. We just need to check if all entires from one list are also contained in the other list.
	std::set<std::pair<ot::UID, ot::UID>> currentInputDependencySet;
	for (auto entity : currentInputDependencyList)
	{
		currentInputDependencySet.emplace(entity);
	}

	for (auto entity : previousInputDependencyList)
	{
		if (currentInputDependencySet.find(entity) == currentInputDependencySet.end())
		{
			// This item is not present in the list. Therefore the lists are not identical and need to be updated
			return true;
		}
	}

	// So far, all input dependencies still seem to be the same. Check whether the previous output dependencies are still present.
	std::list<std::pair<ot::UID, ot::UID>> previousOutputDependencyList;
	mesh->getOutputDependency(previousOutputDependencyList);

	std::list<ot::UID> outputIDList;
	std::map<ot::UID, ot::UID> outputEntityMap;

	for (auto entity : previousOutputDependencyList)
	{
		outputIDList.push_back(entity.first);
		outputEntityMap[entity.first] = entity.second;
	}

	std::list<ot::EntityInformation> entityInfo;
	ot::ModelServiceAPI::getEntityInformation(outputIDList, entityInfo);

	for (auto entity : entityInfo)
	{
		if (entity.getEntityID() == ot::invalidUID)
		{
			// The entity is not longer available
			return false;
		}

		if (outputEntityMap[entity.getEntityID()] != entity.getEntityVersion())
		{
			// The version of the output entity has changed or the output entity is no longer present
			return true;
		}
	}

	// The input are unchanged and all output dependencies are still there, no update necessary
	return false;
}
