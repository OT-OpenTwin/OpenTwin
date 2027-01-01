// @otlicense
// File: Application.cpp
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

// Service header
#include "Application.h"
#include "MeshingRun.h"
#include <memory>
#include "ModelNotifier.h"
#include "UiNotifier.h"
#include "GmshMeshCreation.h"
#include "MeshExport.h"
#include "MeshImport.h"

// OpenTwin header
#include "OTServiceFoundation/UiComponent.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"

#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/ModelState.h"
#include "OTModelEntities/EntityMeshTet.h"
#include "OTModelEntities/TemplateDefaultManager.h"

#include "OTDataStorage/DocumentAPI.h"
#include "OTDataStorage/GridFSFileInfo.h"

#include <thread>	
#include <filesystem>

// The name of this service
#define MY_SERVICE_NAME OT_INFO_SERVICE_TYPE_TetMeshService

// The type of this service
#define MY_SERVICE_TYPE OT_INFO_SERVICE_TYPE_TetMeshService

std::string Application::materialsFolder;
ot::UID Application::materialsFolderID = 0;

Application * g_instance{ nullptr };

Application * Application::instance(void) {
	if (g_instance == nullptr) { g_instance = new Application; }
	return g_instance;
}

void Application::deleteInstance(void) {
	if (g_instance) { delete g_instance; }
	g_instance = nullptr;
}

Application::Application()
	: ot::ApplicationBase(MY_SERVICE_NAME, MY_SERVICE_TYPE, new UiNotifier(), new ModelNotifier())
{
	connectAction(OT_ACTION_CMD_AbortOperation, this, &Application::handleAbortOperation);
	connectAction("exportMeshFile", this, &Application::handleExportMesh);
	connectAction("importMeshFile", this, &Application::handleImportMesh);
	connectAction(OT_ACTION_CMD_MESH_UpdateSingleMesh, this, &Application::handleUpdateSingleMesh);
}

Application::~Application()
{

}

// ##################################################################################################################################

// Required functions

void Application::modelSelectionChanged()
{
	if (isUiConnected()) {
		std::list<std::string> enabled;
		std::list<std::string> disabled;

		if (this->getSelectedEntities().size() > 0)
		{
			enabled.push_back("Mesh:Tet Mesh:Update Tet Mesh");
			enabled.push_back("Mesh:Import / Export:Export Tet Mesh");
		}
		else
		{
			disabled.push_back("Mesh:Tet Mesh:Update Tet Mesh");
			disabled.push_back("Mesh:Import / Export:Export Tet Mesh");
		}

		this->getUiComponent()->setControlsEnabledState(enabled, disabled);
	}
}

void Application::uiConnected(ot::components::UiComponent * _ui)
{
	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, true);
	//_ui->registerForModelEvents();
	_ui->addMenuPage("Mesh");

	_ui->addMenuGroup("Mesh", "Tet Mesh");
	_ui->addMenuGroup("Mesh", "Import / Export");

	ot::LockTypes modelWrite(ot::LockType::ModelWrite);

	_ui->addMenuButton("Mesh", "Tet Mesh", "Create Tet Mesh", "Create Tet Mesh", modelWrite, "AddAllObjects", "Default");
	_ui->addMenuButton("Mesh", "Tet Mesh", "Update Tet Mesh", "Update Tet Mesh", modelWrite, "UpdateMesh", "Default");

	_ui->addMenuButton("Mesh", "Import / Export", "Import Tet Mesh", "Import Tet Mesh", modelWrite, "Import", "Default");
	_ui->addMenuButton("Mesh", "Import / Export", "Export Tet Mesh", "Export Tet Mesh", modelWrite, "ProjectSaveAs", "Default");

	connectToolBarButton("Mesh:Tet Mesh:Create Tet Mesh", this, &Application::createMesh);
	connectToolBarButton("Mesh:Tet Mesh:Update Tet Mesh", this, &Application::updateMesh);
	connectToolBarButton("Mesh:Import / Export:Import Tet Mesh", this, &Application::importMesh);
	connectToolBarButton("Mesh:Import / Export:Export Tet Mesh", this, &Application::exportMesh);

	modelSelectionChanged();

	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, false);
}

// ##################################################################################################################################

void Application::createMesh(void)
{
	if (this->getModelComponent() == nullptr) {
		assert(0); throw std::exception("Model not connected");
	}

	// First get a list of all folder items of the Solvers folder
	std::list<std::string> meshItems = ot::ModelServiceAPI::getListOfFolderItems("Meshes");

	// Create a unique name for the new mesh item
	int count = 1;
	std::string meshName;
	do
	{
		meshName = "Meshes/Tet " + std::to_string(count);
		count++;
	} while (std::find(meshItems.begin(), meshItems.end(), meshName) != meshItems.end());

	// Now get a new entity ID for creating the new item
	ot::UID entityID = this->getModelComponent()->createEntityUID();

	// Create the new mesh item
	EntityMeshTet *meshEntity = new EntityMeshTet(entityID, nullptr, nullptr, nullptr);
	meshEntity->setName(meshName);
	meshEntity->setTreeItemEditable(true);
	meshEntity->registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify,
		getServiceName()
	);

	if (materialsFolder.empty())
	{
		// The materials folder information has not yet been retrieved. We get the information about the entity from the model
		materialsFolder = "Materials";

		std::list<std::string> entityList{materialsFolder};
		std::list<ot::EntityInformation> entityInfo;

		ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);

		assert(entityInfo.size() == 1);
		assert(entityInfo.front().getEntityName() == materialsFolder);

		materialsFolderID = entityInfo.front().getEntityID();
	}

	meshEntity->createProperties(materialsFolder, materialsFolderID);

	meshEntity->storeToDataBase();

	// Register the new mesh item in the model
	std::list<ot::UID> topologyEntityIDList = { meshEntity->getEntityID() };
	std::list<ot::UID> topologyEntityVersionList = { meshEntity->getEntityStorageVersion() };
	std::list<bool> topologyEntityForceVisible = { false };
	std::list<ot::UID> dataEntityIDList;
	std::list<ot::UID> dataEntityVersionList;
	std::list<ot::UID> dataEntityParentList;

	ot::ModelServiceAPI::addEntitiesToModel(topologyEntityIDList, topologyEntityVersionList, topologyEntityForceVisible, dataEntityIDList, dataEntityVersionList, dataEntityParentList, "create tet mesh");
}

void Application::updateMesh(void) {
	if (this->getSelectedEntities().empty())
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: No solver item has been selected.\n");
		return;
	}

	// We first get a list of all selected entities
	std::list<ot::EntityInformation> selectedEntityInfo;
	if (this->getModelComponent() == nullptr) { assert(0); throw std::exception("Model is not connected"); }
	ot::ModelServiceAPI::getEntityInformation(this->getSelectedEntities(), selectedEntityInfo);

	// Here we first need to check which solvers are selected and then run them one by one.
	std::map<std::string, bool> mesherRunMap;
	for (auto entity : selectedEntityInfo)
	{
		if (entity.getEntityType() == "EntityMeshTet")
		{
			if (entity.getEntityName().substr(0, 7) == "Meshes/")
			{
				size_t index = entity.getEntityName().find('/', 7);
				if (index != std::string::npos)
				{
					mesherRunMap[entity.getEntityName().substr(0, index - 1)] = true;
				}
				else
				{
					mesherRunMap[entity.getEntityName()] = true;
				}
			}
		}
	}

	std::list<std::string> mesherRunList;
	for (auto mesher : mesherRunMap)
	{
		mesherRunList.push_back(mesher.first);
	}

	if (mesherRunList.empty())
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: No tet mesh item has been selected.\n");
		return;
	}

	// Now we retrieve information about the mesh items
	std::list<ot::EntityInformation> mesherInfo;
	ot::ModelServiceAPI::getEntityInformation(mesherRunList, mesherInfo);

	// Prefetch the solver information
	std::list<std::pair<unsigned long long, unsigned long long>> prefetchIdsMesher;

	for (auto info : mesherInfo)
	{
		prefetchIdsMesher.push_back(std::pair<unsigned long long, unsigned long long>(info.getEntityID(), info.getEntityVersion()));
	}

	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdsMesher);

	// Now read the solver objects for each solver
	std::map<std::string, EntityMeshTet *> mesherMap;
	for (auto info : mesherInfo)
	{
		EntityMeshTet *entity = dynamic_cast<EntityMeshTet*> (ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
		assert(entity != nullptr);

		if (entity != nullptr)
		{
			mesherMap[info.getEntityName()] = entity;
		}
	}

	// Finally start the worker thread to run the solvers
	std::thread workerThread(&Application::mesherThread, this, mesherInfo, mesherMap);
	workerThread.detach();
}

void Application::mesherThread(std::list<ot::EntityInformation> mesherInfo, std::map<std::string, EntityMeshTet *> mesherMap) 
{
	MeshingRun run;
	if (!run.acquired())
	{
		getUiComponent()->displayMessage("Tetrahedral meshing is already running.\n");
	}
	else
	{
		for (auto& mesher : mesherInfo)
		{
			if (!MeshingRun::nextMesh()) break;
			runSingleMesher(mesher, mesherMap.at(mesher.getEntityName()));
		}
	}
	for (auto& entry : mesherMap) delete entry.second;
}

void Application::handleAbortOperation(ot::JsonDocument&)
{
	MeshingRun::requestAbort();
}

void Application::runSingleMesher(ot::EntityInformation &mesher, EntityMeshTet *meshEntity)
{
	GmshMeshCreation tetMesher(this);
	tetMesher.updateMesh(meshEntity);
}

void Application::exportMesh(void)
{
	if (getCurrentlySelectedMeshName().empty())
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: You need to select a single mesh to export.\n");
		return;
	}

	MeshExport meshExporter(this);
	std::string fileExtensions = meshExporter.getFileExtensions();

	// First of all, we need to request a file name for the export from the frontend
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_SelectFileForStoring, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_UI_DIALOG_TITLE, ot::JsonString("Export Mesh File", doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_Mask, ot::JsonString(fileExtensions, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_CallbackAction, ot::JsonString("exportMeshFile", doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SENDER_URL, ot::JsonString(getServiceURL(), doc.GetAllocator()), doc.GetAllocator());

	std::string tmp;
	getUiComponent()->sendMessage(true, doc, tmp);
}

void Application::importMesh(void)
{
	MeshImport meshImporter(this);
	std::string fileExtensions = meshImporter.getFileExtensions();

	// Get a file name for the STEP file from the UI
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_RequestFileForReading, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_UI_DIALOG_TITLE, ot::JsonString("Import Mesh File", doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_Mask, ot::JsonString(fileExtensions, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_CallbackAction, ot::JsonString("importMeshFile", doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SENDER_URL, ot::JsonString(getServiceURL(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_LoadContent, true, doc.GetAllocator());

	std::string tmp;
	getUiComponent()->sendMessage(true, doc, tmp);
}

void Application::handleImportMesh(ot::JsonDocument& _doc) {
	std::string originalName = ot::json::getString(_doc, OT_ACTION_PARAM_FILE_OriginalName);

	// Read data from GridFS
	ot::GridFSFileInfo gridInfo(ot::json::getObject(_doc, OT_ACTION_PARAM_FILE_Content));

	DataStorageAPI::DocumentAPI api;

	bsoncxx::oid oid_obj{ gridInfo.getDocumentId() };
	bsoncxx::types::value id{ bsoncxx::types::b_oid{oid_obj} };

	std::vector<uint8_t> dataBuffer;
	api.GetDocumentUsingGridFs(id, gridInfo.getCollectionName(), dataBuffer);
	api.DeleteGridFSData(id, gridInfo.getCollectionName());

	std::string stringData(reinterpret_cast<char*>(dataBuffer.data()), dataBuffer.size());

	// Process the file content
	importMeshFile(originalName, stringData, gridInfo.getUncompressedSize());
}

void Application::handleExportMesh(ot::JsonDocument& _doc) {
	std::string fileName = ot::json::getString(_doc, OT_ACTION_PARAM_FILE_OriginalName);

	exportMeshFile(fileName);
}

std::string Application::handleUpdateSingleMesh(ot::JsonDocument& _doc)
{
	// Here we will update the mesh with the given name and return only once the mesh update is completed.
	// Therefore, this function can be called from within solvers to update the mesh before the solver run starts.

	MeshingRun run;
	if (!run.acquired()) return ot::ReturnMessage::toJson(ot::ReturnMessage::Failed);

	std::string meshName = ot::json::getString(_doc, OT_ACTION_PARAM_NAME);

	ot::EntityInformation mesherInfo;
	if (!ot::ModelServiceAPI::getEntityInformation(meshName, mesherInfo))
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: Unable to update mesh: " + meshName + "\n");
		return ot::ReturnMessage::toJson(ot::ReturnMessage::Failed);
	}

	EntityMeshTet* meshEntity = dynamic_cast<EntityMeshTet*> (ot::EntityAPI::readEntityFromEntityIDandVersion(mesherInfo.getEntityID(), mesherInfo.getEntityVersion()));
	assert(meshEntity != nullptr);

	if (meshEntity == nullptr)
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: Unable to update mesh: " + meshName + "\n");
		return ot::ReturnMessage::toJson(ot::ReturnMessage::Failed);
	}

	// Now we run the mesher in the main thread, so we will return only once the mesh generation if finished.
	std::unique_ptr<EntityMeshTet> owner(meshEntity);
	runSingleMesher(mesherInfo, meshEntity);
	return ot::ReturnMessage::toJson(MeshingRun::cancelled() ? ot::ReturnMessage::Cancel : ot::ReturnMessage::Ok);
}


void Application::exportMeshFile(const std::string &fileName) {
	// Determine the file extension (defines the type of the mesh export)
	size_t index = fileName.rfind('.');
	if (index == std::string::npos)
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: The export file type has not been specified. Please make sure to specify a valid file extension.\n");
		return;
	}

	std::string extension = fileName.substr(index);

	ot::UID currentMeshDataID = getCurrentlySelectedMeshDataID();
	if (currentMeshDataID == 0)
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: Unable to load the data of the selected mesh.\n");
		return;
	}

	MeshExport meshExporter(this);
	if (!meshExporter.loadMesh(currentMeshDataID))
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: Unable to load the data of the selected mesh.\n");
		return;
	}

	std::string fileContent;
	unsigned long long uncompressedDataLength = 0;
	meshExporter.getExportFileContent(extension, fileContent, uncompressedDataLength);

	meshExporter.cleanUp();

	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_SaveFileContent, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_UI_DIALOG_TITLE, ot::JsonString("Mesh Export", doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_OriginalName, ot::JsonString(fileName, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_Content, ot::JsonString(fileContent, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_FILE_Content_UncompressedDataLength, uncompressedDataLength, doc.GetAllocator());

	std::string tmp;
	getUiComponent()->sendMessage(true, doc, tmp);
}

std::string Application::getCurrentlySelectedMeshName(void)
{
	if (this->getSelectedEntities().empty()) return "";

	// We first get a list of all selected entities

	std::string selectedMeshItem;

	std::map<std::string, bool> mesherRunMap;
	for (auto& entity : this->getSelectedEntityInfos())
	{
		if (entity.getEntityType() == "EntityMeshTet")
		{
			if (entity.getEntityName().substr(0, 7) == "Meshes/")
			{
				std::string thisMeshName;

				size_t index = entity.getEntityName().find('/', 7);
				if (index != std::string::npos)
				{
					thisMeshName = entity.getEntityName().substr(0, index - 1);
				}
				else
				{
					thisMeshName = entity.getEntityName();
				}

				if (selectedMeshItem.empty())
				{
					selectedMeshItem = thisMeshName;
				}
				else
				{
					if (selectedMeshItem != thisMeshName)
					{
						return "";  // Multiple meshes selected
					}
				}
			}
		}
	}

	return selectedMeshItem;
}

ot::UID Application::getCurrentlySelectedMeshDataID(void)
{
	std::string currentMeshName = getCurrentlySelectedMeshName();
	if (currentMeshName.empty()) return 0;

	std::string currentMeshDataName = currentMeshName + "/Mesh";

	// Get the ID of the mesh data item
	std::list<string> entityList;
	std::list<ot::EntityInformation> entityInfo;

	entityList.push_back(currentMeshDataName);

	ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);
	if (entityInfo.empty()) return 0;

	return entityInfo.front().getEntityID();
}

void Application::importMeshFile(const std::string& originalName, const std::string& content, ot::UID uncompressedDataLength) {
	if (this->getUiComponent() == nullptr) {
		assert(0); throw std::exception("Model not connected");
	}

	// Get the file name from the full path of the original file
	std::string meshBaseName = "Meshes/" + std::filesystem::path(originalName).stem().string();

	// First get a list of all folder items of the Solvers folder
	std::list<std::string> meshItems = ot::ModelServiceAPI::getListOfFolderItems("Meshes");

	// Determine a unique name for the new mesh
	std::string meshName = meshBaseName;

	if (std::find(meshItems.begin(), meshItems.end(), meshName) != meshItems.end())
	{
		// Create a unique name for the new mesh item
		int count = 1;
		do
		{
			meshName = meshBaseName + " " + std::to_string(count);
			count++;
		} while (std::find(meshItems.begin(), meshItems.end(), meshName) != meshItems.end());
	}

	// Run a worker thread to import the mesh and store it with the given name
	std::thread workerThread(&Application::exportMeshThread, this, meshName, originalName, content, uncompressedDataLength);
	workerThread.detach();
}

void Application::exportMeshThread(std::string meshName, std::string originalName, std::string content, ot::UID uncompressedDataLength)
{
	MeshImport meshImport(this);
	meshImport.importMesh(meshName, originalName, content, uncompressedDataLength);
}
