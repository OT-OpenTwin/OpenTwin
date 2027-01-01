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
#include "ModelNotifier.h"
#include "UiNotifier.h"

// Open twin header
#include "OTCommunication/ActionTypes.h"		// action member and types definition
#include "OTCommunication/Dispatch/ActionDispatcher.h"
#include "OTServiceFoundation/UiComponent.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntitySolverGetDP.h"
#include "OTModelEntities/TemplateDefaultManager.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityResultText.h"

// Application specific includes
#include "GetDPLauncher.h"

#include <map>
#include <thread>

// The name of this service
#define MY_SERVICE_NAME OT_INFO_SERVICE_TYPE_GETDP

// The type of this service
#define MY_SERVICE_TYPE OT_INFO_SERVICE_TYPE_GETDP

Application::Application()
	: ot::ApplicationBase(MY_SERVICE_NAME, MY_SERVICE_TYPE, new UiNotifier(), new ModelNotifier())
{
	connectAction(OT_ACTION_CMD_AbortOperation, this, &Application::handleAbortOperation);
}

Application::~Application()
{

}

// ##################################################################################################################################

// Required functions

void Application::uiConnected(ot::components::UiComponent * _ui)
{
	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, true);
	//_ui->registerForModelEvents();
	_ui->addMenuPage("GetDP");

	_ui->addMenuGroup("GetDP", "Solver");
	_ui->addMenuGroup("GetDP", "Sources");

	ot::LockTypes modelWrite(ot::LockType::ModelWrite);

	_ui->addMenuButton("GetDP", "Solver", "Create Solver", "Create Solver", modelWrite, "AddSolver", "Default");
	_ui->addMenuButton("GetDP", "Solver", "Run Solver", "Run Solver", modelWrite, "RunSolver", "Default");

	_ui->addMenuButton("GetDP", "Sources", "Define Electrostatic Potential", "Define Electrostatic Potential", modelWrite, "DefinePotential", "Default");
	_ui->addMenuButton("GetDP", "Sources", "Define Heat Source", "Define Heat Source", modelWrite, "DefinePotential", "Default");
	_ui->addMenuButton("GetDP", "Sources", "Define Fixed Temperature", "Define Fixed Temperature", modelWrite, "DefinePotential", "Default");

	connectToolBarButton("GetDP:Solver:Create Solver", this, &Application::addSolver);
	connectToolBarButton("GetDP:Solver:Run Solver", this, &Application::runSolver);
	connectToolBarButton("GetDP:Sources:Define Electrostatic Potential", this, &Application::definePotential);
	connectToolBarButton("GetDP:Sources:Define Heat Source", this, &Application::defineHeatSource);
	connectToolBarButton("GetDP:Sources:Define Fixed Temperature", this, &Application::defineFixedTemperature);

	modelSelectionChanged();

	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, false);
}

// ##################################################################################################################################

void Application::modelSelectionChanged()
{
	if (isUiConnected()) {
		std::list<std::string> enabled;
		std::list<std::string> disabled;

		if (this->getSelectedEntities().size() > 0)
		{
			enabled.push_back("GetDP:Solver:Run Solver");
		}
		else
		{
			disabled.push_back("GetDP:Solver:Run Solver");
		}

		this->getUiComponent()->setControlsEnabledState(enabled, disabled);
	}
}

void Application::definePotential(void)
{
	defineBodyProperty("Electrostatic Potential", 0.0, "", "Added electrostatic potential definitions");
}

void Application::defineHeatSource()
{
	defineBodyProperty("Heat Source", 0.0, "W", "Added heat source definitions");
}

void Application::defineFixedTemperature()
{
	defineBodyProperty("Fixed Temperature", 0.0, "", "Added fixed temperature definitions");
}

void Application::defineBodyProperty(const std::string& name, double defaultValue, const std::string& unit, const std::string& changeDescription)
{
	// Get the list of all geometry entities from the model service
	std::list<ot::EntityInformation> selectedGeometryEntities, selectedTetMeshEntities;
	ot::ModelServiceAPI::getSelectedEntityInformation(selectedGeometryEntities, "EntityGeometry");
	ot::ModelServiceAPI::getSelectedEntityInformation(selectedTetMeshEntities, "EntityMeshTetItem");

	// Get an entity list
	ot::UIDList updateEntities;
	for (auto entity : selectedGeometryEntities) updateEntities.push_back(entity.getEntityID());
	for (auto entity : selectedTetMeshEntities) updateEntities.push_back(entity.getEntityID());

	// Create a property object with the new properties and get it as JSON string
	EntityProperties properties;
	auto* property = EntityPropertiesDouble::createProperty("Solver", name, defaultValue, "GetDP", properties);
	if (!unit.empty()) property->setSuffix(unit);
	properties.setAllPropertiesNonProtected();

	ot::PropertyGridCfg cfg;
	properties.addToConfiguration(nullptr, false, cfg);

	// Set the message to the model service
	ot::ModelServiceAPI::addPropertiesToEntities(updateEntities, cfg);

	ot::ModelServiceAPI::modelChangeOperationCompleted(changeDescription);
}

void Application::addSolver(void) {
	if (this->getUiComponent() == nullptr) {
		assert(0); throw std::exception("Model not connected");
	}

	// First get a list of all folder items of the Solvers folder
	std::list<std::string> solverItems = ot::ModelServiceAPI::getListOfFolderItems("Solvers");

	// Now get a new entity ID for creating the new item
	ot::UID entityID = this->getModelComponent()->createEntityUID();

	// Create a unique name for the new solver item
	int count = 1;
	std::string solverName;
	do
	{
		solverName = "Solvers/GetDP" + std::to_string(count);
		count++;
	} while (std::find(solverItems.begin(), solverItems.end(), solverName) != solverItems.end());

	// Get information about the available meshes (and the first mesh in particular)
	std::string meshFolderName, meshName;
	ot::UID meshFolderID{ 0 }, meshID{ 0 };

	ot::ModelServiceAPI::getAvailableMeshes(meshFolderName, meshFolderID, meshName, meshID);

	// Create the new solver item and store it in the data base
	EntitySolverGetDP *solverEntity = new EntitySolverGetDP(entityID, nullptr, nullptr, nullptr);
	solverEntity->setName(solverName);
	solverEntity->setTreeItemEditable(true);
	solverEntity->createProperties(meshFolderName, meshFolderID, meshName, meshID);
	solverEntity->registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify,
		getServiceName()
	);

	solverEntity->storeToDataBase();

	// Register the new solver item in the model
	std::list<ot::UID> topologyEntityIDList = { solverEntity->getEntityID() };
	std::list<ot::UID> topologyEntityVersionList = { solverEntity->getEntityStorageVersion() };
	std::list<bool> topologyEntityForceVisible = { false };
	std::list<ot::UID> dataEntityIDList;
	std::list<ot::UID> dataEntityVersionList;
	std::list<ot::UID> dataEntityParentList;

	ot::ModelServiceAPI::addEntitiesToModel(topologyEntityIDList, topologyEntityVersionList, topologyEntityForceVisible, dataEntityIDList, dataEntityVersionList, dataEntityParentList, "create solver");
}

void Application::runSolver(void) {
	if (this->getSelectedEntities().empty())
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: No solver item has been selected.\n");
		return;
	}

	// Here we first need to check which solvers are selected and then run them one by one.
	std::map<std::string, bool> solverRunMap;
	for (auto& entity : this->getSelectedEntityInfos())
	{
		if (entity.getEntityType() == "EntitySolverGetDP")
		{
			if (entity.getEntityName().substr(0, 8) == "Solvers/")
			{
				size_t index = entity.getEntityName().find('/', 8);
				if (index != std::string::npos)
				{
					solverRunMap[entity.getEntityName().substr(0, index - 1)] = true;
				}
				else
				{
					solverRunMap[entity.getEntityName()] = true;
				}
			}
		}
	}

	std::list<std::string> solverRunList;
	for (auto solver : solverRunMap)
	{
		solverRunList.push_back(solver.first);
	}

	if (solverRunList.empty())
	{
		if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
		this->getUiComponent()->displayMessage("\nERROR: No solver item has been selected.\n");
		return;
	}

	// Now we retrieve information about the solver items
	std::list<ot::EntityInformation> solverInfo;
	ot::ModelServiceAPI::getEntityInformation(solverRunList, solverInfo);

	// Prefetch the solver information
	std::list<std::pair<unsigned long long, unsigned long long>> prefetchIdsSolver;

	for (auto info : solverInfo)
	{
		prefetchIdsSolver.push_back(std::pair<unsigned long long, unsigned long long>(info.getEntityID(), info.getEntityVersion()));
	}

	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdsSolver);

	// Now read the solver objects for each solver
	std::list<std::string> meshNameList;
	std::map<std::string, EntityBase *> solverMap;
	for (auto info : solverInfo)
	{
		EntityBase *entity = ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion());
		solverMap[info.getEntityName()] = entity;
	}

	std::list<ot::EntityInformation> meshInfo;
	ot::ModelServiceAPI::getEntityChildInformation("Meshes", meshInfo, false);

	// Finally start the worker thread to run the solvers
	std::thread workerThread(&Application::solverThread, this, solverInfo, meshInfo, solverMap);
	workerThread.detach();
}

std::stop_token Application::beginSolverRun()
{
	std::lock_guard lock(m_solverMutex);
	m_solverStop = std::stop_source();
	return m_solverStop.get_token();
}

void Application::handleAbortOperation(ot::JsonDocument&)
{
	std::lock_guard lock(m_solverMutex);
	m_solverStop.request_stop();
}

bool Application::endSolverRun()
{
	std::lock_guard lock(m_solverMutex);
	m_solverAborted = m_solverStop.stop_requested();
	m_solverStop = std::stop_source(std::nostopstate);
	return m_solverAborted;
}

void Application::solverThread(std::list<ot::EntityInformation> solverInfo, std::list<ot::EntityInformation> meshInfo, std::map<std::string, EntityBase *> solverMap) {
	ot::LockTypes lock;
	lock.set(ot::LockType::ModelWrite);
	lock.set(ot::LockType::NavigationWrite);
	lock.set(ot::LockType::ViewWrite);
	lock.set(ot::LockType::Properties);

	this->getUiComponent()->lockUI(lock);

	m_solverAborted = false;
	for (auto solver : solverInfo)
	{
		runSingleSolver(solver, meshInfo, solverMap[solver.getEntityName()]);
		if (m_solverAborted) break;
	}

	for (auto& solver : solverMap)
	{
		delete solver.second;
	}

	this->getUiComponent()->unlockUI(lock);
}

void Application::runSingleSolver(ot::EntityInformation &solver, std::list<ot::EntityInformation> &meshInfo, EntityBase *solverEntity) 
{
	std::string solverName = solver.getEntityName();
	if (solverName.substr(0, 8) == "Solvers/")
	{
		solverName = solverName.substr(8);
	}

	if (this->getUiComponent() == nullptr) { assert(0); throw std::exception("UI is not connected"); }
	this->getUiComponent()->displayMessage("\nGetDP solver started: " + solverName + "\n\n");

	if (solverEntity == nullptr)
	{
		this->getUiComponent()->displayMessage("ERROR: Unable to read solver information.\n");
		return;
	}

	EntityPropertiesEntityList *mesh = dynamic_cast<EntityPropertiesEntityList*>(solverEntity->getProperties().getProperty("Mesh"));
	assert(mesh != nullptr);

	if (mesh == nullptr)
	{
		this->getUiComponent()->displayMessage("ERROR: Unable to read mesh information for solver.\n");
		return;
	}

	// First check whether a mesh with the given ID exists
	bool meshFound = false;
	ot::UID meshEntityID = mesh->getValueID();

	for (auto meshItem : meshInfo)
	{
		if (meshItem.getEntityID() == meshEntityID)
		{
			meshFound = true;
			break;
		}
	}

	// If the mesh with the given ID does not exist anymore, we search for a mesh with the same name as the last selected one.
	if (!meshFound)
	{
		meshEntityID = 0;
		for (auto meshItem : meshInfo)
		{
			if (meshItem.getEntityName() == mesh->getValueName())
			{
				meshEntityID = meshItem.getEntityID();
				break;
			}
		}
	}

	if (meshEntityID == 0)
	{
		this->getUiComponent()->displayMessage("ERROR: The specified mesh does not exist: " + mesh->getValueName() + "\n");
		return;
	}

	if (!getModelComponent()->updateTetMesh(mesh->getValueName()))
	{
		m_solverAborted = true;
		getUiComponent()->displayMessage("GetDP solver skipped because the mesh update did not complete.\n");
		return;
	}
	deleteSingleSolverResults(solverEntity);

	GetDPLauncher getDPSolver(this);
	getModelComponent()->clearNewEntityList();

	std::string logFileText;
	std::string output = getDPSolver.startSolver(logFileText, DataBase::instance().getDataBaseServerURL(), this->getUiComponent()->getServiceURL(),
												 DataBase::instance().getCollectionName(), solverEntity, static_cast<int>(getServiceID()), getSessionCount(), this->getModelComponent());
	this->getUiComponent()->displayMessage(output + "\n");

	// Store the output in a result item

	EntityResultText *text = this->getModelComponent()->addResultTextEntity(solver.getEntityName() + "/Output", logFileText + output);

	getModelComponent()->addNewTopologyEntity(text->getEntityID(), text->getEntityStorageVersion(), false);
	getModelComponent()->addNewDataEntity(text->getTextDataStorageId(), text->getTextDataStorageVersion(), text->getEntityID());

	// Store the newly created items in the data base
	this->getModelComponent()->storeNewEntities("added solver results");
}

void Application::deleteSingleSolverResults(EntityBase* solverEntity)
{
	std::list<std::string> entityNameList;
	entityNameList.push_back(solverEntity->getName() + "/Results");
	entityNameList.push_back(solverEntity->getName() + "/Output");

	ot::ModelServiceAPI::deleteEntitiesFromModel(entityNameList, false);
}
