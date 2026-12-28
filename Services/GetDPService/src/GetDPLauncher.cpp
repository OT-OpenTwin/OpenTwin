// @otlicense
// File: GetDPLauncher.cpp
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


#include "GetDPLauncher.h"

#include "Application.h"
#include "SolverBase.h"
#include "SolverElectrostatics.h"
#include "SolverThermalStationary.h"

#include "OTSystem/OperatingSystem.h"

#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityMeshTet.h"
#include "OTModelEntities/EntitySolverGetDP.h"
#include "OTModelEntities/EntityBinaryData.h"

#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/UiComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"

#include <windows.h> // winapi

#include <iostream>
#include <fstream>
#include <sstream>
#include <locale>
#include <direct.h>


GetDPLauncher::GetDPLauncher(Application *app)
	: application(app)
{

}

GetDPLauncher::~GetDPLauncher()
{

}

std::string GetDPLauncher::startSolver(std::string &logFileText, const std::string &dataBaseURL, const std::string &uiUrl, const std::string &projectName, EntityBase* solverEntity, int serviceID, int sessionCount, ot::components::ModelComponent *modelComponent)
{
	std::string outputText;
	logFileText.clear();

	// Find the name of the temporary directory where we run the solver and create the directory
	std::string tempDirPath = getUniqueTempDir();
	if (tempDirPath.empty()) return "ERROR: Unable to create temporary working directory (TMP environment variable needs to be set)";

	if (_mkdir(tempDirPath.c_str()) == -1)
	{
		return "ERROR: Unable to create temporary working directory (TMP environment variable needs to be set)";
	}

	// Extract the mesh into the temp folder
	TetMeshSnapshot snapshot;
	std::string meshDataName;
	std::string meshFileName = extractMesh(solverEntity, tempDirPath, snapshot, meshDataName);
	const auto meshDataID = snapshot.mesh.first;
	if (meshFileName.empty()) return "ERROR: Unable to read the specified tetrahedral mesh (ensure to specify a valid mesh)";

	// Get all mesh entities of the current mesh
	std::map<ot::UID, ot::EntityInformation> meshItemInfo;
	readMeshItemInfo(meshDataID, meshItemInfo);

	// Get the properties for all entities of the current mesh
	std::map<ot::UID, EntityProperties> entityProperties;
	ot::ModelServiceAPI::getEntityProperties(meshDataID, true, "Solver", entityProperties);

	// Get all the material property infomation
	std::map<std::string, EntityProperties> materialProperties;
	readMaterialProperties(materialProperties);

	// Create a solver depending on the type
	std::string problemType = getProblemType(solverEntity);

	SolverBase * solver = nullptr;

	if (problemType == "Electrostatics")
	{
		if (snapshot.nodes.first == ot::invalidUID || snapshot.nodes.second == ot::invalidUID ||
			snapshot.faces.first == ot::invalidUID || snapshot.faces.second == ot::invalidUID)
			return "ERROR: The tetrahedral mesh has no versioned node or face data. Please regenerate the mesh.";

		// Resolve the geometry selection once, before the solver starts. A remesh
		// can replace every mesh item while keeping the same geometry IDs.
		const std::string prefix = meshDataName + "/";
		std::map<std::string, TetMeshSnapshot::Reference> items;
		std::list<std::string> names;
		for (const auto& [id, info] : meshItemInfo)
		{
			if (info.getEntityType() != "EntityMeshTetItem" || !info.getEntityName().starts_with(prefix)) continue;
			const auto path = info.getEntityName().substr(prefix.size());
			if (path == "Background" || path.starts_with("Background/")) continue;
			names.push_back("Geometry/" + path);
			items.emplace(names.back(), TetMeshSnapshot::Reference{id, info.getEntityVersion()});
		}
		std::list<ot::EntityInformation> bodies;
		if (!names.empty()) ot::ModelServiceAPI::getEntityInformation(names, bodies);
		for (const auto& body : bodies)
		{
			const auto item = items.find(body.getEntityName());
			if (item != items.end() && body.getEntityID() != ot::invalidUID)
				snapshot.itemsByBody.emplace(body.getEntityID(), item->second);
		}
		ot::EntityInformation current;
		if (!ot::ModelServiceAPI::getEntityInformation(meshDataName, current) ||
			current.getEntityID() != meshDataID || current.getEntityVersion() != snapshot.mesh.second)
			return "ERROR: The tetrahedral mesh changed while preparing the calculation. Please restart the solver.";

		solver = new SolverElectrostatics();
		solver->setTetMeshSnapshot(snapshot);
	}
	else if (problemType == EntitySolverGetDP::ThermalStationary)
	{
		solver = new SolverThermalStationary();
	}
	else
	{
		// Unknown solver type
		return "ERROR: Unknown problem type: " + problemType;
	}

	std::map<std::string, size_t> groupNameToIdMap;
	readGroupsFromMesh(meshFileName, groupNameToIdMap);

	const auto stopToken = application->beginSolverRun();
	solver->setStopToken(stopToken);
	application->getUiComponent()->setProgressInformation("Solver running: " + problemType, true, true);

	try
	{
		// Build the solver input file in the temp folder
		std::string controlFileName = tempDirPath + "\\model.pro";
		std::ofstream controlFile(controlFileName);
		
		const int meshOrder = readMeshElementOrder(meshFileName, *solver);
		solver->setData(solverEntity, meshDataName, meshItemInfo, entityProperties, groupNameToIdMap, materialProperties, meshOrder);
		solver->writeInputFile(controlFile, application);
		controlFile.close();

		// Run the solver
		if (!stopToken.stop_requested())
		{
			logFileText = solver->runSolver(tempDirPath, application->getUiComponent());
		}
	}
	catch (const std::string& error)
	{
		outputText = "ERROR: " + error;
	}
	catch (const std::exception& error)
	{
		outputText = std::string("ERROR: ") + error.what();
	}

	if (application->endSolverRun())
	{
		outputText = "\nGetDP solver aborted by user.";
	}
	else if (outputText.empty())
	{
		application->getUiComponent()->setProgressInformation("Storing results", true);
		try
		{
			solver->convertResults(tempDirPath, application, solverEntity);
		}
		catch (const std::string& error)
		{
			outputText = "ERROR: " + error;
		}
		catch (const std::exception& error)
		{
			outputText = std::string("ERROR: ") + error.what();
		}
	}

	application->getUiComponent()->closeProgressInformation();

	// Delete the solver object
	delete solver;
	solver = nullptr;

	// Remove the temp dir if requested
	EntityPropertiesBoolean* debug = dynamic_cast<EntityPropertiesBoolean*>(solverEntity->getProperties().getProperty("Debug"));
	assert(debug != nullptr);

	bool debugFlag = false;
	if (debug != nullptr) debugFlag = debug->getValue();

	if (debugFlag)
	{
		outputText += "\n\nWARNING: The working folder has not been deleted for debugging purposes: " + tempDirPath;
	}
	else
	{
		if (!deleteDirectory(tempDirPath)) outputText += "\nERROR: Unable to remove the temporary working directory: " + tempDirPath;
	}

	// return the result string
	return outputText;
}

void GetDPLauncher::readMeshItemInfo(ot::UID meshDataID, std::map<ot::UID, ot::EntityInformation>& meshItemInfo)
{
	std::list<ot::EntityInformation> info;
	ot::ModelServiceAPI::getEntityChildInformation(meshDataID, info, true);

	for (auto item : info)
	{
		meshItemInfo[item.getEntityID()] = item;
	}
}

void GetDPLauncher::readMaterialProperties(std::map<std::string, EntityProperties>& materialProperties)
{
	application->getModelComponent()->loadMaterialInformation();

	std::map<ot::UID, EntityProperties> entityProperties;
	ot::ModelServiceAPI::getEntityProperties("Materials", true, "", entityProperties);

	ot::UIDList entityIDList;
	for (auto item : entityProperties)
	{
		entityIDList.push_back(item.first);
	}

	std::list<ot::EntityInformation> entityInformation;
	ot::ModelServiceAPI::getEntityInformation(entityIDList, entityInformation);

	for (auto &entity : entityInformation)
	{
		materialProperties[entity.getEntityName()] = entityProperties[entity.getEntityID()];
	}
}

int GetDPLauncher::readMeshElementOrder(const std::string& meshFileName, SolverBase& solver)
{
	std::ifstream meshFile(meshFileName);
	std::string line;
	double version = 0.0;
	int binary = 0;
	while (std::getline(meshFile, line))
	{
		if (line == "$MeshFormat")
		{
			std::getline(meshFile, line);
			std::istringstream format(line);
			format.imbue(std::locale::classic());
			format >> version >> binary;
		}
		else if (line == "$Entities" && version >= 4.0 && binary == 0)
		{
			solver.readMeshEntities(meshFile);
		}
		else if (line == "$Elements")
		{
			break;
		}
	}

	if (line != "$Elements" || version < 2.0 || binary != 0)
	{
		throw std::string("Unable to read the element order from the Gmsh mesh.");
	}

	int order = 0;
	std::getline(meshFile, line);
	if (version < 4.0)
	{
		while (std::getline(meshFile, line) && line != "$EndElements")
		{
			size_t elementTag = 0;
			int elementType = 0;
			std::istringstream(line) >> elementTag >> elementType;
			if (elementType == 29) return 3;
			if (elementType == 11) order = 2;
			if (elementType == 4 && order == 0) order = 1;
		}
	}
	else
	{
		// In MSH 4.x, the element type is shared by all elements in a block.
		size_t blockCount = 0;
		std::istringstream(line) >> blockCount;
		for (size_t block = 0; block < blockCount && std::getline(meshFile, line); ++block)
		{
			int entityTag = 0, dimension = 0, elementType = 0;
			size_t elementCount = 0;
			std::istringstream blockHeader(line);
			if (version < 4.1) blockHeader >> entityTag >> dimension;
			else blockHeader >> dimension >> entityTag;
			if (!(blockHeader >> elementType >> elementCount)) break;
			if (dimension == 3 && elementCount != 0)
			{
				if (elementType == 29) return 3;
				if (elementType == 11) order = 2;
				if (elementType == 4 && order == 0) order = 1;
			}
			for (size_t element = 0; element < elementCount && std::getline(meshFile, line); ++element) {}
		}
	}

	if (order == 0)
	{
		throw std::string("No supported tetrahedra found in the Gmsh mesh.");
	}
	return order;
}

void GetDPLauncher::readGroupsFromMesh(const std::string& meshFileName, std::map<std::string, size_t>& groupNameToIdMap)
{
	// Here we process the mesh file in between the lines $PhysicalNames and $EndPhysicalNames

	std::ifstream meshFile(meshFileName);
	
	bool processingActive = false;
	std::string line;

	while (getline(meshFile, line))
	{
		if (processingActive)
		{
			if (line == "$EndPhysicalNames")
			{
				return;
			}

			// Here we interpret the line defining the group: <groud dimension>, <group id>, <group name>
			std::stringstream lineStream(line);
			size_t dimension = 0;
			size_t groupid = 0;

			lineStream >> dimension;
			lineStream >> groupid;

			std::string groupName;
			getline(lineStream, groupName);

			groupName = groupName.substr(2, groupName.length() - 3);

			groupNameToIdMap[groupName] = groupid;
		}
		else
		{
			if (line == "$PhysicalNames")
			{
				getline(meshFile, line); // Skip the next line
				processingActive = true;
			}
		}
	}
}

std::string GetDPLauncher::getProblemType(EntityBase* solverEntity)
{
	EntityPropertiesSelection* solver = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Problem type"));
	assert(solver != nullptr);

	if (solver == nullptr) return "";

	return solver->getValue();
}

std::string GetDPLauncher::extractMesh(EntityBase* solverEntity, const std::string &tempDirPath, TetMeshSnapshot& snapshot, std::string &currentMeshDataName)
{
	// Get the name of the currently selected mesh
	EntityPropertiesEntityList* mesh = dynamic_cast<EntityPropertiesEntityList*>(solverEntity->getProperties().getProperty("Mesh"));
	assert(mesh != nullptr);
	if (mesh == nullptr) return "";

	std::string currentMeshName = mesh->getValueName();

	// Get the name of the mesh data
	currentMeshDataName = currentMeshName + "/Mesh";

	// Get the ID of the mesh data item
	std::list<string> entityList;
	std::list<ot::EntityInformation> entityInfo;

	entityList.push_back(currentMeshDataName);

	ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);
	if (entityInfo.empty()) return "";

	snapshot.mesh = {entityInfo.front().getEntityID(), entityInfo.front().getEntityVersion()};
	// Use the node and face versions recorded in the very same document as the
	// solver input. Looking them up in the current model could mix mesh versions.
	bsoncxx::builder::basic::document document;
	if (!DataBase::instance().getDocumentFromEntityIDandVersion(snapshot.mesh.first, snapshot.mesh.second, document)) return "";
	const auto data = document.view()["Found"].get_document().view();
	const ot::UID gmshDataStorageID = DataBase::getIntFromView(data, "GmshDataStorageID", -1);
	if (gmshDataStorageID == ot::invalidUID) return "";
	snapshot.nodes = {DataBase::getIntFromView(data, "MeshNodesID", -1), DataBase::getIntFromView(data, "MeshNodesVersion", -1)};
	snapshot.faces = {DataBase::getIntFromView(data, "MeshFacesID", -1), DataBase::getIntFromView(data, "MeshFacesVersion", -1)};

	application->prefetchDocumentsFromStorage(ot::UIDList{gmshDataStorageID});
	EntityBinaryData* entityData = dynamic_cast<EntityBinaryData*>(ot::EntityAPI::readEntityFromEntityIDandVersion(
		gmshDataStorageID, application->getPrefetchedEntityVersion(gmshDataStorageID)));
	if (entityData == nullptr) return "";

	std::vector<char> meshContent = entityData->getData();

	delete entityData;
	entityData = nullptr;

	// Finally write the mesh file to the tmp dir
	std::string meshFileName = tempDirPath + "\\model.msh";

	std::ofstream file(meshFileName, std::ios::binary);
	file.write(meshContent.data(), meshContent.size());
	file.close();

	return meshFileName;
}

std::string GetDPLauncher::readOutputFile(const std::string &fileName)
{
	std::ifstream outputFile(fileName);

	std::stringstream content;
	std::string line;

	for (std::string line; std::getline(outputFile, line); ) 
	{
		content << line << std::endl;
	}

	return content.str();
}

std::string GetDPLauncher::getUniqueTempDir(void)
{
	std::string tempDir = getSystemTempDir();

	size_t count = 1;
	std::string uniqueTempDir;

	do
	{
		uniqueTempDir = tempDir + "\\GETDP_WORK" + std::to_string(count);
		count++;

	} while (checkFileOrDirExists(uniqueTempDir));

	return uniqueTempDir;
}

std::string GetDPLauncher::getSystemTempDir(void)
{
	return ot::OperatingSystem::getEnvironmentVariableString("TMP");
}

bool GetDPLauncher::checkFileOrDirExists(const std::string &path)
{
	struct stat info;

	if (stat(path.c_str(), &info) != 0)
		return false;
	else if (info.st_mode & S_IFDIR)
		return true;   // This is a directoy
	else
		return true;   // This might be a file
}

bool GetDPLauncher::deleteDirectory(const std::string &pathName)
{
	// First delete all files in the directoy
	WIN32_FIND_DATAA FindFileData;
	HANDLE hFind;

	std::string fileNamePattern = pathName + "\\*";

	hFind = FindFirstFileA(fileNamePattern.c_str(), &FindFileData);
	if (hFind != INVALID_HANDLE_VALUE)
	{
		std::string fileName = FindFileData.cFileName;
		if (fileName != "." && fileName != "..")
		{
			fileName = pathName + "\\" + fileName;
			if (!DeleteFileA(fileName.c_str())) std::cout << "ERROR: Unable to delete file: " << fileName << std::endl;
		}

		while (FindNextFileA(hFind, &FindFileData))
		{
			std::string fileName = FindFileData.cFileName;
			if (fileName != "." && fileName != "..")
			{
				fileName = pathName + "\\" + fileName;
				if (!DeleteFileA(fileName.c_str())) std::cout << "ERROR: Unable to delete file: " << fileName << std::endl;
			}
		}
		
		FindClose(hFind);
	}

	// Now remove the empty directory
	bool success = RemoveDirectoryA(pathName.c_str());
	return success;
}

