// @otlicense
// File: Application.cpp
// 
// License:
// Copyright 2026 by OpenTwin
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

#include "Application.h"
#include "ModelNotifier.h"
#include "PalaceLauncher.h"
#include "PalaceResultManager.h"
#include "UiNotifier.h"

// OpenTwin headers
#include "OTCommunication/ActionTypes.h"
#include "OTCore/FolderNames.h"
#include "OTCore/Logging/Logger.h"
#include "OTGui/Properties/PropertyGridCfg.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityInformation.h"
#include "OTModelEntities/EntitySolverPalace.h"
#include "OTModelEntities/Properties/EntityProperties.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/UiComponent.h"

// C++ headers
#include <algorithm>
#include <atomic>
#include <list>
#include <map>
#include <memory>
#include <thread>

namespace {

constexpr const char* kPalacePage = "Palace";
constexpr const char* kSolverGroup = "Solver";
constexpr const char* kBoundaryGroup = "Boundaries & Ports";
constexpr const char* kBoundaryCategory = "Palace";

} // namespace

Application::Application()
	: ot::ApplicationBase(OT_INFO_SERVICE_TYPE_PALACE, OT_INFO_SERVICE_TYPE_PALACE, new UiNotifier(), new ModelNotifier())
{
	m_addSolverButton = ot::ToolBarButtonCfg(kPalacePage, kSolverGroup, "Create Solver", "Default/AddSolver");
	m_addSolverButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_addSolverButton, this, &Application::handleAddSolver);

	m_runSolverButton = ot::ToolBarButtonCfg(kPalacePage, kSolverGroup, "Run Solver", "Default/RunSolver");
	m_runSolverButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_runSolverButton, this, &Application::handleRunSolver);

	m_definePecButton = ot::ToolBarButtonCfg(kPalacePage, kBoundaryGroup, "Define PEC Boundary", "Default/FaceSelect");
	m_definePecButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_definePecButton, this, &Application::handleDefinePecBoundary);

	m_defineLumpedPortButton = ot::ToolBarButtonCfg(kPalacePage, kBoundaryGroup, "Define Lumped Port", "Default/FaceSelect");
	m_defineLumpedPortButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_defineLumpedPortButton, this, &Application::handleDefineLumpedPort);

	m_defineTerminalButton = ot::ToolBarButtonCfg(kPalacePage, kBoundaryGroup, "Define Electrostatic Terminal", "Default/DefinePotential");
	m_defineTerminalButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_defineTerminalButton, this, &Application::handleDefineTerminal);
}

void Application::uiConnected(ot::components::UiComponent* _ui)
{
	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, true);

	_ui->addMenuPage(kPalacePage);
	_ui->addMenuGroup(kPalacePage, kSolverGroup);
	_ui->addMenuGroup(kPalacePage, kBoundaryGroup);

	_ui->addMenuButton(m_addSolverButton);
	_ui->addMenuButton(m_runSolverButton);
	_ui->addMenuButton(m_definePecButton);
	_ui->addMenuButton(m_defineLumpedPortButton);
	_ui->addMenuButton(m_defineTerminalButton);

	modelSelectionChanged();

	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, false);
}

void Application::modelSelectionChanged(void)
{
	if (!isUiConnected())
	{
		return;
	}

	std::list<std::string> enabled;
	std::list<std::string> disabled;

	const bool hasSelection = !this->getSelectedEntities().empty();
	auto& targetList = hasSelection ? enabled : disabled;

	targetList.push_back(m_runSolverButton.getFullPath());
	targetList.push_back(m_definePecButton.getFullPath());
	targetList.push_back(m_defineLumpedPortButton.getFullPath());
	targetList.push_back(m_defineTerminalButton.getFullPath());

	this->getUiComponent()->setControlsEnabledState(enabled, disabled);
}

void Application::handleAddSolver(void)
{
	if (this->getUiComponent() == nullptr || this->getModelComponent() == nullptr)
	{
		OT_LOG_E("UI or Model component not connected");
		return;
	}

	// Determine a unique solver name under Solvers/Palace<N>
	const std::list<std::string> solverItems = ot::ModelServiceAPI::getListOfFolderItems("Solvers");
	int count = 1;
	std::string solverName;
	do
	{
		solverName = "Solvers/Palace" + std::to_string(count++);
	} while (std::find(solverItems.begin(), solverItems.end(), solverName) != solverItems.end());

	// Query available meshes from the project database (pre-selects the first mesh if available)
	std::string meshFolderName;
	std::string meshName;
	ot::UID meshFolderID{ 0 };
	ot::UID meshID{ 0 };
	ot::ModelServiceAPI::getAvailableMeshes(meshFolderName, meshFolderID, meshName, meshID);

	const ot::UID entityID = this->getModelComponent()->createEntityUID();
	auto solverEntity = std::make_unique<EntitySolverPalace>(entityID, nullptr, nullptr, nullptr);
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

	const std::list<ot::UID> topologyEntityIDList = { solverEntity->getEntityID() };
	const std::list<ot::UID> topologyEntityVersionList = { solverEntity->getEntityStorageVersion() };
	const std::list<bool> topologyEntityForceVisible = { false };
	const std::list<ot::UID> dataEntityIDList;
	const std::list<ot::UID> dataEntityVersionList;
	const std::list<ot::UID> dataEntityParentList;

	ot::ModelServiceAPI::addEntitiesToModel(
		topologyEntityIDList,
		topologyEntityVersionList,
		topologyEntityForceVisible,
		dataEntityIDList,
		dataEntityVersionList,
		dataEntityParentList,
		"create palace solver"
	);

	this->getUiComponent()->displayMessage("Created AWS Palace solver: " + solverName + "\n");
}

void Application::handleRunSolver(void)
{
	if (this->getUiComponent() == nullptr || this->getModelComponent() == nullptr)
	{
		OT_LOG_E("UI or Model component not connected");
		return;
	}

	if (this->getSelectedEntities().empty())
	{
		this->getUiComponent()->displayMessage("\nERROR: No Palace solver item has been selected.\n");
		return;
	}

	std::map<std::string, bool> solverRunMap;
	for (const auto& entity : this->getSelectedEntityInfos())
	{
		if (entity.getEntityType() == EntitySolverPalace::className())
		{
			const std::string& name = entity.getEntityName();
			if (name.rfind("Solvers/", 0) == 0)
			{
				const size_t slashPos = name.find('/', 8);
				const std::string rootSolverName = (slashPos != std::string::npos) ? name.substr(0, slashPos) : name;
				solverRunMap[rootSolverName] = true;
			}
		}
	}

	std::list<std::string> solverRunList;
	for (const auto& [solverName, _] : solverRunMap)
	{
		solverRunList.push_back(solverName);
	}

	if (solverRunList.empty())
	{
		this->getUiComponent()->displayMessage("\nERROR: Please select an EntitySolverPalace item under Solvers/ before running.\n");
		return;
	}

	std::list<ot::EntityInformation> solverInfo;
	ot::ModelServiceAPI::getEntityInformation(solverRunList, solverInfo);
	if (solverInfo.empty())
	{
		this->getUiComponent()->displayMessage("\nERROR: Unable to retrieve selected Palace solver entity metadata from model.\n");
		return;
	}

	std::list<std::pair<unsigned long long, unsigned long long>> prefetchIdsSolver;
	for (const auto& info : solverInfo)
	{
		prefetchIdsSolver.emplace_back(info.getEntityID(), info.getEntityVersion());
	}
	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdsSolver);

	std::map<std::string, EntityBase*> solverMap;
	for (const auto& info : solverInfo)
	{
		EntityBase* entity = ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion());
		solverMap[info.getEntityName()] = entity;
	}

	std::list<ot::EntityInformation> meshInfo;
	ot::ModelServiceAPI::getEntityChildInformation("Meshes", meshInfo, false);

	std::thread workerThread(&Application::solverThread, this, std::move(solverInfo), std::move(meshInfo), std::move(solverMap));
	workerThread.detach();
}

void Application::solverThread(
	std::list<ot::EntityInformation> _solverInfo,
	std::list<ot::EntityInformation> _meshInfo,
	std::map<std::string, EntityBase*> _solverMap
)
{
	const ot::LockTypes lock(
		ot::LockType::ModelWrite |
		ot::LockType::NavigationWrite |
		ot::LockType::ViewWrite |
		ot::LockType::Properties
	);

	struct SolverThreadGuard {
		ot::components::UiComponent* ui = nullptr;
		ot::LockTypes lockFlags;
		std::map<std::string, EntityBase*>& solverMap;
		~SolverThreadGuard() {
			for (auto& [_, ptr] : solverMap) {
				delete ptr;
				ptr = nullptr;
			}
			if (ui != nullptr) {
				ui->unlockUI(lockFlags);
			}
		}
	} guard{ this->getUiComponent(), lock, _solverMap };

	if (this->getUiComponent() != nullptr)
	{
		this->getUiComponent()->lockUI(lock);
	}

	for (const auto& solver : _solverInfo)
	{
		runSingleSolver(solver, _meshInfo, _solverMap[solver.getEntityName()]);
	}
}

void Application::runSingleSolver(
	const ot::EntityInformation& _solver,
	const std::list<ot::EntityInformation>& _meshInfo,
	EntityBase* _solverEntity
)
{
	if (this->getUiComponent() == nullptr || this->getModelComponent() == nullptr)
	{
		OT_LOG_E("UI or Model component not connected during Palace solver execution");
		return;
	}

	std::string shortSolverName = _solver.getEntityName();
	if (shortSolverName.rfind("Solvers/", 0) == 0)
	{
		shortSolverName = shortSolverName.substr(8);
	}

	const std::string separator(81, '=');
	this->getUiComponent()->displayMessage(
		"\n" + separator + "\nAWS Palace solver started: " + shortSolverName + "\n" + separator + "\n\n"
	);

	if (_solverEntity == nullptr)
	{
		this->getUiComponent()->displayMessage("ERROR: Unable to read Palace solver entity from MongoDB.\n");
		return;
	}

	deleteSingleSolverResults(_solverEntity);
	this->getModelComponent()->clearNewEntityList();

	this->getUiComponent()->setProgressInformation("Running AWS Palace: " + shortSolverName, false);
	this->getUiComponent()->setProgress(0);

	struct ProgressGuard {
		ot::components::UiComponent* ui = nullptr;
		~ProgressGuard() {
			if (ui != nullptr) {
				ui->closeProgressInformation();
			}
		}
	} progressGuard{ this->getUiComponent() };

	PalaceResultManager resultManager(this);
	PalaceStoredResultsSummary storedSummary;

	std::atomic<int> lastReportedPercent{ -1 };
	PalaceRunCallbacks callbacks;
	callbacks.onUiMessage = [this](const std::string& _msg) {
		if (this->getUiComponent() != nullptr && !_msg.empty())
		{
			this->getUiComponent()->displayMessage(_msg);
		}
	};
	callbacks.onProgress = [this, &lastReportedPercent](int _percent, const std::string&) {
		const int prev = lastReportedPercent.exchange(_percent, std::memory_order_acq_rel);
		if (_percent != prev && this->getUiComponent() != nullptr)
		{
			this->getUiComponent()->setProgress(_percent);
		}
	};
	callbacks.onBeforeCleanup = [&](const PalacePreparedRun&, const PalaceExecutionResult& _res) {
		resultManager.storeTabularResults(_solver.getEntityName(), _res.postproWinDir, storedSummary);
		resultManager.store1DResults(_solver.getEntityName(), _res.postproWinDir, storedSummary);
	};

	PalaceLauncher launcher(this);
	const PalaceExecutionResult runResult = launcher.runSolver(_solverEntity, _meshInfo, callbacks);

	if (runResult.success)
	{
		this->getUiComponent()->setProgress(100);
	}
	this->getUiComponent()->closeProgressInformation();
	progressGuard.ui = nullptr;

	const std::string statusMessage = runResult.success
		? "\nAWS Palace solver completed successfully.\n"
		: ("\nERROR: AWS Palace solver failed (" + runResult.errorMessage + ")\n");
	this->getUiComponent()->displayMessage(statusMessage);
	if (storedSummary.tablesStored > 0)
	{
		this->getUiComponent()->displayMessage(
			"Stored " + std::to_string(storedSummary.tablesStored) + " result table(s) under " +
			_solver.getEntityName() + "/Results.\n"
		);
	}
	if (storedSummary.curvesStored > 0)
	{
		this->getUiComponent()->displayMessage(
			"Stored " + std::to_string(storedSummary.curvesStored) + " 1D result curve(s) under " +
			_solver.getEntityName() + "/1D Results.\n"
		);
	}

	resultManager.storeSolverOutputLog(_solver.getEntityName(), runResult, storedSummary);
	resultManager.finalizeStoredEntities("added palace solver results");
}

void Application::deleteSingleSolverResults(EntityBase* _solverEntity)
{
	if (_solverEntity == nullptr)
	{
		return;
	}
	std::string shortSolverName = _solverEntity->getName();
	if (shortSolverName.rfind("Solvers/", 0) == 0)
	{
		shortSolverName = shortSolverName.substr(8);
	}
	const std::list<std::string> entityNameList = {
		_solverEntity->getName() + "/Results",
		_solverEntity->getName() + "/1D Results",
		_solverEntity->getName() + "/Output",
		ot::FolderNames::DatasetFolder + "/" + shortSolverName
	};
	ot::ModelServiceAPI::deleteEntitiesFromModel(entityNameList, false);
}

void Application::handleDefinePecBoundary(void)
{
	EntityProperties properties;
	EntityPropertiesBoolean::createProperty("Palace Boundary", "PEC Boundary", true, kBoundaryCategory, properties)
		->setToolTip("Marks the selected geometry or tetrahedral mesh surface as a Perfect Electric Conductor (PEC) boundary for AWS Palace.");
	properties.setAllPropertiesNonProtected();

	applyPropertiesToSelectedGeometryOrMesh(properties, "Added Palace PEC boundary definition");
}

void Application::handleDefineLumpedPort(void)
{
	EntityProperties properties;
	EntityPropertiesInteger::createProperty("Palace Lumped Port", "Port Index", 1, 1, 1000, kBoundaryCategory, properties)
		->setToolTip("Unique 1-based AWS Palace LumpedPort index.");
	EntityPropertiesDouble::createProperty("Palace Lumped Port", "Port Resistance (Ohm)", 50.0, kBoundaryCategory, properties)
		->setToolTip("Reference port impedance R in Ohms (default: 50 Ohm).");
	EntityPropertiesBoolean::createProperty("Palace Lumped Port", "Port Excitation", true, kBoundaryCategory, properties)
		->setToolTip("Enable port excitation for driven frequency-domain sweeps.");
	EntityPropertiesSelection::createProperty(
		"Palace Lumped Port",
		"Port Direction",
		{ "+X", "-X", "+Y", "-Y", "+Z", "-Z", "+R", "-R" },
		"+R",
		kBoundaryCategory,
		properties
	)->setToolTip("Electric field polarization direction across the lumped port surface.");
	properties.setAllPropertiesNonProtected();

	applyPropertiesToSelectedGeometryOrMesh(properties, "Added Palace lumped port definition");
}

void Application::handleDefineTerminal(void)
{
	EntityProperties properties;
	EntityPropertiesInteger::createProperty("Palace Electrostatic", "Terminal Index", 1, 1, 1000, kBoundaryCategory, properties)
		->setToolTip("Unique 1-based AWS Palace electrostatic terminal index.");
	EntityPropertiesBoolean::createProperty("Palace Electrostatic", "Ground", false, kBoundaryCategory, properties)
		->setToolTip("Treat the selected surface as electrical ground instead of an active capacitance terminal.");
	properties.setAllPropertiesNonProtected();

	applyPropertiesToSelectedGeometryOrMesh(properties, "Added Palace electrostatic terminal definition");
}

void Application::applyPropertiesToSelectedGeometryOrMesh(EntityProperties& _properties, const std::string& _changeDescription)
{
	if (this->getUiComponent() == nullptr)
	{
		OT_LOG_E("UI component not connected");
		return;
	}

	std::list<ot::EntityInformation> selectedGeometryEntities;
	std::list<ot::EntityInformation> selectedTetMeshEntities;
	std::list<ot::EntityInformation> selectedFaceAnnotations;
	ot::ModelServiceAPI::getSelectedEntityInformation(selectedGeometryEntities, "EntityGeometry");
	ot::ModelServiceAPI::getSelectedEntityInformation(selectedTetMeshEntities, "EntityMeshTetItem");
	ot::ModelServiceAPI::getSelectedEntityInformation(selectedFaceAnnotations, "EntityFaceAnnotation");

	ot::UIDList updateEntities;
	for (const auto& entity : selectedGeometryEntities)
	{
		updateEntities.push_back(entity.getEntityID());
	}
	for (const auto& entity : selectedTetMeshEntities)
	{
		updateEntities.push_back(entity.getEntityID());
	}
	for (const auto& entity : selectedFaceAnnotations)
	{
		updateEntities.push_back(entity.getEntityID());
	}

	if (updateEntities.empty())
	{
		this->getUiComponent()->displayMessage(
			"\nWARNING: Please select at least one geometry (EntityGeometry), face annotation (EntityFaceAnnotation), or tetrahedral mesh item (EntityMeshTetItem) first.\n"
		);
		return;
	}

	ot::PropertyGridCfg cfg;
	_properties.addToConfiguration(nullptr, false, cfg);

	ot::ModelServiceAPI::addPropertiesToEntities(updateEntities, cfg);
	ot::ModelServiceAPI::modelChangeOperationCompleted(_changeDescription);

	this->getUiComponent()->displayMessage(
		_changeDescription + " (" + std::to_string(updateEntities.size()) + " entity/entities updated).\n"
	);
}
