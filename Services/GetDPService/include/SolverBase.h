// @otlicense
// File: SolverBase.h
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

// OpenTwin header
#include "OTCore/TypeNames.h"
#include "OTModelEntities/Properties/EntityProperties.h"
#include "OTModelEntities/EntityInformation.h"
#include "OTModelEntities/EntityResultUnstructuredMesh.h"
#include "OTModelEntities/EntityVisUnstructuredVectorVolume.h"

// std header
#include <array>
#include <fstream>
#include <map>
#include <list>
#include <string>
#include <sstream>
#include <optional>
#include <stop_token>
#include <windows.h> 

class EntityBase;
class Application;

namespace ot {
	namespace components {
		class UiComponent;
	}
}

struct SolverBaseParsedLine
{
	int number;
	std::string textAfterColon;
};

class SolverBase {
public:
	SolverBase() : solverEntity(nullptr) {}
	virtual ~SolverBase() {}

	void setData(EntityBase* _solverEntity, const std::string &_meshDataName, std::map<ot::UID, ot::EntityInformation>& _meshItemInfo,
				 std::map<ot::UID, EntityProperties>& _entityProperties, std::map<std::string, size_t>& _groupNameToIdMap,
				 std::map<std::string, EntityProperties>& _materialProperties, int _meshOrder);

	virtual void readMeshEntities(std::istream&) {}
	virtual void writeInputFile(std::ofstream& controlFile, Application *app) = 0;
	virtual std::string runSolver(const std::string& tempDirPath, ot::components::UiComponent* uiComponent) = 0;
	virtual void convertResults(const std::string& tempDirPath, Application* app, EntityBase *solverEntity) = 0;

	void setStopToken(std::stop_token token) { m_stopToken = token; }
	void setTetMeshSnapshot(const TetMeshSnapshot& snapshot) { m_tetMeshSnapshot = snapshot; }
	void runSolverExe(const std::string& inputFileName, const std::string& solvTarget, const std::string& postTarget, const std::string& workingDirectory, ot::components::UiComponent* uiComponent);

protected:
	void storeMeshVectorData(size_t numberPoints, size_t numberCells, const std::list<double>& magnitudeList, const std::list<std::array<double, 3>>& vectorList, Application* app, EntityBase* resultParent, long long& visualizationMeshDataID, long long& visualizationMeshDataVersion);
	void convertVectorVolume(const std::string& tempDirPath, Application* app, EntityBase* resultParent, long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion, const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title,
		const std::map<ot::UID, EntityVisUnstructuredVectorVolume::SurfaceField>& surfaceFields = {});
	void convertScalarVolume(const std::string& tempDirPath, Application* app, EntityBase* resultParent, long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion, double &globalMinValue, double &globalMaxValue, const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title);
	bool convertNormalHeatFlowSurface(const std::string& wallFile, const std::string& adjacentFile, Application* app, EntityBase* resultParent, EntityVisUnstructuredVectorVolume::SurfaceField& field);
	static void readNormalHeatFlowSurface(std::istream& wall, std::istream& adjacent, std::list<std::string>& nodes,
		std::list<std::array<double, 3>>& vectors, std::list<std::vector<size_t>>& cells);
	void findScalarRange(std::list<std::string>& valueList, double& globalMinValue, double& globalMaxValue);
	void readScalarResultMesh(const std::string& fileName, size_t corners, std::list<std::string>& nodeList,
		std::list<std::string>& valueList, std::list<std::vector<size_t>>& cellList);
	void storeMesh(int numberNodes, int cellType, std::list<std::string>& nodeList, std::list<std::vector<size_t>>& cellList, size_t cellListSize, Application* app, EntityBase* resultParent, long long& visualizationMeshID, long long& visualizationMeshVersion);
	void storeMeshScalarData(size_t numberPoints, size_t numberCells, std::list<std::string>& valueList, Application* app, EntityBase* resultParent, long long& visualizationMeshDataID, long long& visualizationMeshDataVersion);

	bool runExecutableAndWaitForCompletion(std::string commandLine, std::string workingDirectory, ot::components::UiComponent* uiComponent);
	bool isPECMaterial(const std::string& materialName);
	void readFromPipe(HANDLE g_hChildStd_OUT_Rd, ot::components::UiComponent* uiComponent);
	void updateSolverLogAndProgress(const std::string& text, ot::components::UiComponent* uiComponent, std::string& lastProgressText);
	std::optional<SolverBaseParsedLine> parseLine(const std::string& line);
	void normalizeLineEndings(std::string& text);


	EntityBase* solverEntity;
	std::string meshDataName;
	int meshOrder = 1;
	std::map<ot::UID, ot::EntityInformation> meshItemInfo;
	std::map<ot::UID, EntityProperties> entityProperties;
	std::map<std::string, size_t> groupNameToIdMap;
	std::map<std::string, EntityProperties> materialProperties;

	std::stringstream solverOutput;

	TetMeshSnapshot m_tetMeshSnapshot;

private:
	std::stop_token m_stopToken;
};
