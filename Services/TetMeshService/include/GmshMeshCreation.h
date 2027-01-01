// @otlicense
// File: GmshMeshCreation.h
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

#pragma once

class EntityBase;
class EntityMeshTet;
class EntityMeshTetItem;
class EntityMeshTetFace;
class EntityFaceAnnotation;
class EntityGeometry;
class EntityPropertiesEntityList;
class SelfIntersectionCheck;
class EntityAnnotation;
class Application;

#include "OTCore/CoreTypes.h"

#include <functional>
#include <vector>
#include <string>
#include <list>
#include <map>
#include <ctime>
#include <gmsh.h_cwrap>

class GmshMeshCreation
{
public:
	GmshMeshCreation(Application *app);
	virtual ~GmshMeshCreation();

	void updateMesh(EntityMeshTet *mesh);
	static std::vector<size_t> findNegativeJacobians(int dimension, std::vector<size_t>* degenerate = nullptr);
	using PassReporter = std::function<void(int pass, size_t corrected, size_t remaining)>;
	static int reduceCurvature(std::vector<size_t>& triangles, std::vector<size_t>& tetrahedra,
		const PassReporter& report = {}, int maxRings = 4);

private:
	struct meshRefinement {
		double stepWidth;
		std::vector<double> edgeList;
		std::vector<double> faceList;
		std::vector<double> volumeList;
	};

	void storeJacobianErrors(int dimension, const std::vector<size_t>& elements, const std::string& reason = "Negative Jacobian");
	void deleteMesh(void);
	EntityMeshTet *getEntityMesh(void) { return entityMesh; }
	void setEntityMesh(EntityMeshTet *mesh) { entityMesh = mesh; }
	void reportTime(const std::string &message, std::time_t &timer, bool verbose);
	void hideAllOtherEntities(EntityMeshTet *thisMesh);
	std::list<ot::UID> getAllGeometryEntitiesForMeshing(void);
	void setProgress(int percentage);
	void displayMessage(std::string message);
	void setProgressInformation(std::string message, bool continuous);
	void closeProgressInformation(void);
	enum lockType {ANY_OPERATION, MODEL_CHANGE};
	void setUILock(bool flag, lockType type);
	std::list<EntityGeometry *> loadGeometryEntitiesAndBreps(std::list<ot::UID> &geometryEntitiesID, std::list<std::pair<ot::UID, ot::UID>>& inputDependencyList);
	bool meshNeedsUpdating(EntityMeshTet* mesh, const std::list<std::pair<ot::UID, ot::UID>>& currentInputDependencyList);

	// Attributes
	Application *application;
	EntityMeshTet *entityMesh;
	bool loggerRunning;

};
