// @otlicense
// File: Properties.h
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

#include <string>

#include "OTModelEntities/BoundingBox.h"

class EntityMeshTet;
class EntityPropertiesEntityList;

class Properties
{
public:
	Properties();
	~Properties() {};

	void readSettings(EntityMeshTet *mesh);

	bool		getCheckMaterial(void) { return checkMaterial; }
	bool		getBoundingSphereAbsolute(void) { return boundingSphereAbsolute; }
	int			getMeshAlg2D(void) { return meshAlg2D; }
	int			getMeshAlg3D(void) { return meshAlg3D; }
	double		getMaximumEdgeLengthValue(void) { return maximumEdgeLengthValue; }
	bool		getMeshOptimization(void) { return elementOrder > 1 || meshOptimization; }
	int			getProximityMeshing(void) { return proximityMeshing; }
	bool		getCurvatureRefinement(void) { return curvatureRefinement; }
	int			getNumberOfStepsPerCircle(void) { return numberOfStepsPerCircle; }
	double		getMinCurvatureRefRadius(void) { return minCurvatureRefRadius; }
	bool		getUsePriorities(void) { return usePriorities; }
	bool		getMergeShapes(void) { return mergeShapes; }
	double		getRefinementStep(void) { return refinementStep; }
	double	    getRefinementRadius(void) { return refinementRadius; }
	std::string getRefinementList(void) { return refinementList; }
	double		getBoundingSphereRadius(void) { return boundingSphereRadius; }
	double		getStepsAlongDiagonal(void) { return stepsAlongDiagonal; }
	double		getMaximumDeviation(void) { return maximumDeviation; }
	bool		getVerbose(void) { return verbose; }
	double		getMeshStepsOnBoundingSphere(void) { return meshStepsOnBoundingSphere; }
	double		getTolerance(void) { return tolerance; }
	bool		getUseDistanceForVolumeMeshRefinement(void) { return useDistanceForVolumeMeshRefinement; }
	int			getElementOrder(void) { return elementOrder; }
	bool		getStoreGeometry(void) { return storeGeometry; }

	EntityPropertiesEntityList *getBoundingSphereMaterial(void) { return boundingSphereMaterial; }

private:
	bool		checkMaterial;
	bool		boundingSphereAbsolute;
	int			meshAlg2D;
	int			meshAlg3D;
	int			elementOrder;
	double		maximumEdgeLengthValue;
	bool		meshOptimization;
	int			proximityMeshing;
	bool		curvatureRefinement;
	int			numberOfStepsPerCircle;
	double		minCurvatureRefRadius;
	bool		usePriorities;
	bool		mergeShapes;
	double		refinementStep;
	double	    refinementRadius;
	std::string refinementList;
	double		boundingSphereRadius;
	double		stepsAlongDiagonal;
	double		maximumDeviation;
	bool		verbose;
	double		meshStepsOnBoundingSphere;
	double		tolerance;
	bool		useDistanceForVolumeMeshRefinement;
	bool        storeGeometry;

	EntityPropertiesEntityList *boundingSphereMaterial;
};




