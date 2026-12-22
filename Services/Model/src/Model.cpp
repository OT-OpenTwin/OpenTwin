// @otlicense
// File: Model.cpp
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

// Model.cpp : Defines the Model class which is exported for the DLL application.
//

#include "stdafx.h"

// Model header
#include "Model.h"
#include "Application.h"
#include "TableReader.h"
#include "ProgressReport.h"
#include "ProjectTypeManager.h"
#include "MicroserviceNotifier.h"

// OpenTwin header
#include "OTCore/String.h"
#include "OTCore/CoreTypes.h"
#include "OTCore/EntityName.h"
#include "OTCore/FolderNames.h"

#include "OTGui/GuiTypes.h"
#include "OTGui/KeySequence.h"
#include "OTGui/VersionGraphVersionCfg.h"
#include "OTGui/Properties/PropertyGroup.h"
#include "OTGui/Properties/PropertyString.h"
#include "OTGui/Dialog/SelectEntitiesDialogCfg.h"
#include "OTGui/Widgets/NavigationTreeItemCfg.h"

#include "OTGuiAPI/Frontend.h"

#include "OTCommunication/ActionTypes.h"
#include "OTServiceFoundation/Foundation.h"
#include "OTServiceFoundation/UILockWrapper.h"

#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityBase.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTModelEntities/EntityMeshTet.h"
#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/Properties/PropertyHelper.h"
#include "OTModelEntities/EntityMaterial.h"
#include "OTModelEntities/EntityParameter.h"
#include "OTModelEntities/EntityAnnotation.h"
#include "OTModelEntities/EntityDatasetInfo.h"
#include "OTModelEntities/EntityMeshTetItem.h"
#include "OTModelEntities/EntityGraphicsScene.h"
#include "OTModelEntities/EntityMeshCartesian.h"
#include "OTModelEntities/TemplateDefaultManager.h"
#include "OTModelEntities/EntityMetadataCampaign.h"
#include "OTModelEntities/EntitySolverDataProcessing.h"
#include "OTModelEntities/EntitySolverCircuitSimulator.h"
#include "OTModelEntities/EntityParameterizedDataPreviewTable.h"
#include "OTModelEntities/EntityParameterizedDataCategorization.h"
#include "OTModelEntities/EntityCoordinateSystem.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitTerminal.h"

#include "OTCADEntities/EntityGeometry.h"
#include "OTCADEntities/GeometryOperations.h"
#include "OTCADEntities/EntityFaceAnnotation.h"
#include "MicrostripSelection.h"
#include "OTCADEntities/EntityLumpedFDTDPort.h"
#include "OTCADEntities/EntityMicrostripPort.h"

#include "OTBlockEntities/EntityBlock.h"
#include "OTBlockEntities/EntityBlockConnection.h"
#include "OTModelEntities/MetadataEntityInterface.h"

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include "TopExp_Explorer.hxx"
#include "TopoDS.hxx"
#include "TopoDS_Face.hxx"
#include "TopoDS_Shell.hxx"
#include "BRepBndLib.hxx"
#include "Bnd_Box.hxx"
#include "BRepExtrema_DistShapeShape.hxx"
#include "BRepBuilderAPI_MakeVertex.hxx"
#include "BRep_Builder.hxx"
#include "TopoDS_Compound.hxx"
#include "TopoDS_Shape.hxx"

#undef min
#undef max

#include "OTDataStorage/Document/DocumentAccess.h"
#include "OTDataStorage/Helper/QueryBuilder.h"
#include "OTDataStorage/Helper/BsonValuesHelper.h"

#include <bsoncxx/builder/basic/array.hpp>
#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/builder/stream/helpers.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/client.hpp>
#include <mongocxx/stdx.hpp>

#include <thread>	
#include <iostream>
#include <set>
#include <memory>
#include <cmath>

#include <tinyexpr.h>

// Observer
void Model::entityRemoved(EntityBase *entity) 
{ 
	removeEntityFromMap(entity, true, true); 
}

void Model::entityModified(EntityBase *entity) 
{ 
	setModified(); 
}

// Model class

Model::Model(const std::string &_projectName, const std::string& _projectType, const std::string &_collectionName) :
	m_entityRoot(nullptr),
	m_modelStorageVersion(0),
	m_anyDataChangeSinceLastWrite(true),
	m_visualizationModelID(0),
	m_isModified(true),
	m_projectName(_projectName),
	m_projectType(_projectType),
	m_collectionName(_collectionName),
	m_uiCreated(false),
	m_versionGraphCreated(false),
	m_stateManager(nullptr)
{
	OT_LOG_D("Created model { \"Project.Name\": \"" + _projectName + "\", \"Project.Type\": \"" +  + " }");
	
	m_actionHandler.connectAction(std::string(c_promptActionDiscardRedoInfoAndSave), this, &Model::handleDiscardRedoInfoAndSavePromptResponse);

	m_infoButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Geometry", "Info", "Default/Information");
	m_infoButton.setButtonKeySequence(ot::KeySequence(ot::BasicKey::Control, ot::BasicKey::I));
	m_infoButton.setButtonLockFlags(ot::LockType::ModelRead);
	m_buttonHandler.connectToolBarButton(m_infoButton, this, &Model::handleShowSelectedShapeInformation);

	m_createParameterButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Parameters", "Create Parameter", "Default/CreateParameter");
	m_createParameterButton.setButtonLockFlags(ot::LockType::ModelRead);
	m_buttonHandler.connectToolBarButton(m_createParameterButton, this, &Model::handleCreateNewParameter);

	m_undoButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Edit", "Undo", "Default/Undo");
	m_undoButton.setButtonKeySequence(ot::KeySequence(ot::BasicKey::Control, ot::BasicKey::Z));
	m_undoButton.setButtonLockFlags(ot::LockType::ModelWrite);
	m_buttonHandler.connectToolBarButton(m_undoButton, this, &Model::handleUndoLastOperation);

	m_redoButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Edit", "Redo", "Default/Redo");
	m_redoButton.setButtonKeySequence(ot::KeySequence(ot::BasicKey::Control, ot::BasicKey::Y));
	m_redoButton.setButtonLockFlags(ot::LockType::ModelWrite);
	m_buttonHandler.connectToolBarButton(m_redoButton, this, &Model::handleRedoNextOperation);

	m_deleteButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Edit", "Delete", "Default/Delete");
	m_deleteButton.setButtonKeySequence(ot::KeySequence(ot::BasicKey::Delete));
	m_deleteButton.setButtonLockFlags(ot::LockType::ModelWrite);
	m_buttonHandler.connectToolBarButton(m_deleteButton, this, &Model::handleDeleteSelectedShapes);

	m_datasetInfoButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Edit", "Dataset Info", "ToolBar/Hint");
	m_datasetInfoButton.setButtonLockFlags(ot::LockType::ModelWrite);
	m_buttonHandler.connectToolBarButton(m_datasetInfoButton, this, &Model::handleShowDatasetInformation);

	m_createGroupButton = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Groups", "Create Group", "Default/CreateGroup");
	m_createGroupButton.setButtonLockFlags(ot::LockType::ModelRead);
	m_buttonHandler.connectToolBarButton(m_createGroupButton, this, &Model::handleCreateNewGroup);

	m_showDependencyGraph = ot::ToolBarButtonCfg(Application::getToolBarPageName(), "Groups", "Show Dependency Graph", "Default/Information");
	m_showDependencyGraph.setButtonLockFlags(ot::LockType::ModelRead);
	m_buttonHandler.connectToolBarButton(m_showDependencyGraph, &Application::instance()->getVisualisationHandler(), &ViewVisualisationHandler::handleDependencyGraphRequest);

}

void Model::clearAll()
{
	if (m_visualizationModelID != 0)
	{
		std::list<ot::UID> modelEntityIDs;

		for (const auto& entity : m_entityMap)
		{
			if (entity.second != nullptr) {
				modelEntityIDs.push_back(entity.first);
			}
		}

		removeShapesFromVisualization(modelEntityIDs);
	}

	m_modelStorageVersion = 0;

	// Reset the model state
	getStateManager()->reset();

	// Reset all the temporary attributes
	m_entityMap.clear();
	m_pendingEntityUpdates.clear();
	Application::instance()->getSelectionHandler().clearAllBuffer();
	m_parameterMap.clear();
	Application::instance()->getBlockHandler().clearMap();

	// Now we delete all entities (recursively)
	if (m_entityRoot != nullptr) delete m_entityRoot;
	m_entityRoot = nullptr;

	// We have changed the model data
	m_anyDataChangeSinceLastWrite = true;

	// Set the modification flat
	m_isModified = true;
}

void Model::resetToNew()
{
	clearAll();

	ProjectTypeManager typeManager(m_projectType);

	m_entityRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
	m_entityMap[m_entityRoot->getEntityID()] = m_entityRoot;

	ot::GeometryOperations::EntityList allNewEntities;

	// Create the various root items
	if (typeManager.hasGeometryRoot())
	{
		EntityBase* entityGeometryRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityGeometryRoot->setName(getGeometryRootName());
		addEntityToModel(entityGeometryRoot->getName(), entityGeometryRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasCoordinateSystemRoot())
	{
		EntityBase* entityCoordinateSystemRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityCoordinateSystemRoot->setName(getCoordinateSystemsRootName());
		addEntityToModel(entityCoordinateSystemRoot->getName(), entityCoordinateSystemRoot, m_entityRoot, true, allNewEntities);

		EntityCoordinateSystem* globalCoordinateSystem = new EntityCoordinateSystem(createEntityUID(), nullptr, this, getStateManager());
		globalCoordinateSystem->setName(getCoordinateSystemsRootName() + "/Global");
		globalCoordinateSystem->createProperties();
		globalCoordinateSystem->getProperties().setAllPropertiesReadOnly();
		globalCoordinateSystem->setActive(true);
		globalCoordinateSystem->setGlobal(true);
		globalCoordinateSystem->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection,
			OT_INFO_SERVICE_TYPE_ModelingService
		);
		addEntityToModel(globalCoordinateSystem->getName(), globalCoordinateSystem, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasCircuit())
	{
		EntityBase* entityCircuitsRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityCircuitsRoot->setName(getCircuitsRootName());
		entityCircuitsRoot->setTreeItemSelectChildren(false);
		addEntityToModel(entityCircuitsRoot->getName(), entityCircuitsRoot, m_entityRoot, true, allNewEntities);

		EntityGraphicsScene* entityCircuit = new EntityGraphicsScene(createEntityUID(), nullptr, this, getStateManager());
		entityCircuit->setName(typeManager.getCircuitName());
		entityCircuit->setGraphicsPickerKey(OT_INFO_SERVICE_TYPE_CircuitSimulatorService);
		entityCircuit->setSceneFlags(EntityGraphicsScene::DefaultFlags | EntityGraphicsScene::AllowConnectionsOnConnections);
		entityCircuit->setVisibleTreeItemIcon("Tree/Circuit");
		entityCircuit->setHiddenTreeItemIcon("Tree/Circuit");
		entityCircuit->setTreeItemEditable(true);
		entityCircuit->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection |
			ot::EntityCallbackBase::Callback::DataNotify,
			OT_INFO_SERVICE_TYPE_CircuitSimulatorService
		);
		addEntityToModel(entityCircuit->getName(), entityCircuit, m_entityRoot, true, allNewEntities);

		EntityBase* entitySolverRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entitySolverRoot->setName(typeManager.getSolverRootName());
		addEntityToModel(entitySolverRoot->getName(), entitySolverRoot, m_entityRoot, true, allNewEntities);

		EntitySolverCircuitSimulator* circuitSolver = new EntitySolverCircuitSimulator(createEntityUID(), nullptr, this, getStateManager());
		circuitSolver->setName(typeManager.getCircuitSolverName());
		circuitSolver->setTreeItemEditable(true);
		circuitSolver->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection,
			OT_INFO_SERVICE_TYPE_CircuitSimulatorService
		);

		circuitSolver->createProperties(ot::FolderNames::CircuitsFolder, entityCircuitsRoot->getEntityID(), entityCircuitsRoot->getName());
		circuitSolver->setCircuitFolder(entityCircuit->getName(), entityCircuit->getEntityID());

		addEntityToModel(circuitSolver->getName(), circuitSolver, m_entityRoot, true, allNewEntities);


		EntityContainer* entityCircuitModelRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityCircuitModelRoot->setName(ot::FolderNames::CircuitModelsFolder);
		entityCircuitModelRoot->setDeletable(false);
		entityCircuitModelRoot->setTreeItemSelectChildren(false);
		addEntityToModel(entityCircuitModelRoot->getName(), entityCircuitModelRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasMaterialRoot())
	{
		EntityBase* entityMaterialRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityMaterialRoot->setName(getMaterialRootName());
		addEntityToModel(entityMaterialRoot->getName(), entityMaterialRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasMeshRoot())
	{
		EntityBase* entityMeshRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityMeshRoot->setName(getMeshRootName());
		addEntityToModel(entityMeshRoot->getName(), entityMeshRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasSolverRoot())
	{
		EntityContainer* entitySolverRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entitySolverRoot->setName(getSolverRootName());
		addEntityToModel(entitySolverRoot->getName(), entitySolverRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasPythonRoot())
	{
		EntityContainer* entityPythonRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityPythonRoot->setName(getPythonRootName());
		entityPythonRoot->setDeletable(false);
		entityPythonRoot->setTreeItemSelectChildren(false);
		addEntityToModel(entityPythonRoot->getName(), entityPythonRoot, m_entityRoot, true, allNewEntities);

		EntityContainer* entityScriptRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityScriptRoot->setName(ot::FolderNames::PythonScriptFolder);
		entityScriptRoot->setDeletable(false);
		entityScriptRoot->setTreeItemSelectChildren(false);
		addEntityToModel(entityScriptRoot->getName(), entityScriptRoot, m_entityRoot, true, allNewEntities);

		EntityContainer* entityManifestRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityManifestRoot->setName(ot::FolderNames::PythonManifestFolder);
		entityManifestRoot->setDeletable(false);
		entityManifestRoot->setTreeItemSelectChildren(false);
		addEntityToModel(entityManifestRoot->getName(), entityManifestRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasDataProcessingRoot())
	{
		EntityContainer* dataProcessingRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		dataProcessingRoot->setName(ot::FolderNames::DataProcessingFolder);
		dataProcessingRoot->setTreeItemSelectChildren(false);
		addEntityToModel(dataProcessingRoot->getName(), dataProcessingRoot, m_entityRoot, true, allNewEntities);

		EntityGraphicsScene* entityPipeline = new EntityGraphicsScene(createEntityUID(), nullptr, this, getStateManager());
		entityPipeline->setName(typeManager.getPipelineName());
		entityPipeline->setGraphicsPickerKey(OT_INFO_SERVICE_TYPE_DataProcessingService);
		entityPipeline->setSceneFlags(EntityGraphicsScene::DefaultFlags);
		entityPipeline->setVisibleTreeItemIcon("Tree/DataPipeline");
		entityPipeline->setHiddenTreeItemIcon("Tree/DataPipeline");
		entityPipeline->setTreeItemEditable(true);
		entityPipeline->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection,
			OT_INFO_SERVICE_TYPE_DataProcessingService
		);
		addEntityToModel(entityPipeline->getName(), entityPipeline, m_entityRoot, true, allNewEntities);

		EntityBase* entitySolverRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entitySolverRoot->setName(typeManager.getSolverRootName());
		addEntityToModel(entitySolverRoot->getName(), entitySolverRoot, m_entityRoot, true, allNewEntities);

		EntitySolverDataProcessing* pipelineSolver = new EntitySolverDataProcessing(createEntityUID(), nullptr, this, getStateManager());
		pipelineSolver->setName(typeManager.getPiplineSolverName());
		pipelineSolver->setTreeItemEditable(true);
		pipelineSolver->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection,
			OT_INFO_SERVICE_TYPE_DataProcessingService
		);

		pipelineSolver->createProperties(dataProcessingRoot->getName(), dataProcessingRoot->getEntityID());
		pipelineSolver->setPipelineFolder(entityPipeline->getName(), dataProcessingRoot->getEntityID());

		addEntityToModel(pipelineSolver->getName(), pipelineSolver, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasUnitRoot())
	{
		auto entityUnits = new EntityUnits(createEntityUID(), nullptr, this, getStateManager());
		entityUnits->setName(getUnitRootName());
		entityUnits->createProperties();
		//entityUnits->storeToDataBase();
		addEntityToModel(entityUnits->getName(), entityUnits, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasDataCategorizationRoot())
	{
		EntityBase* entityRMDCategorizationRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityRMDCategorizationRoot->setName(typeManager.getDataCategorizationRootName());
		addEntityToModel(entityRMDCategorizationRoot->getName(), entityRMDCategorizationRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasRMDCategorization())
	{
		auto newDataCatEntity = (new EntityParameterizedDataCategorization(createEntityUID(), nullptr, nullptr, nullptr));
		newDataCatEntity->CreateProperties(EntityParameterizedDataCategorization::DataCategorie::researchMetadata);
		newDataCatEntity->setName(typeManager.getRMDCategorizationName());
		newDataCatEntity->setTreeItemEditable(false);
		addEntityToModel(newDataCatEntity->getName(), newDataCatEntity, m_entityRoot, true, allNewEntities);
	}

	//if (typeManager.hasRMDCategorizationPreview())
	//{
	//	auto rmdCategorizationPreview = new EntityParameterizedDataPreviewTable(createEntityUID(), nullptr, nullptr, nullptr, nullptr, OT_INFO_SERVICE_TYPE_ImportParameterizedDataService);
	//	rmdCategorizationPreview->setName(typeManager.getRMDCategorizationName() + "/Preview");
	//	addEntityToModel(rmdCategorizationPreview->getName(), rmdCategorizationPreview, m_entityRoot, true, allNewEntities);
	//}

	if (typeManager.hasDatasetRoot())
	{
		EntityBase* entityDatasetRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityDatasetRoot->setName(typeManager.getDatasetRootName());
		addEntityToModel(entityDatasetRoot->getName(), entityDatasetRoot, m_entityRoot, true, allNewEntities);
	}

	if (typeManager.hasDatasetRMD())
	{
		EntityMetadataCampaign* rmd = (new EntityMetadataCampaign(createEntityUID(), nullptr, this, getStateManager()));
		rmd->setName(typeManager.getDatasetRMD());
		addEntityToModel(rmd->getName(), rmd, m_entityRoot, true, allNewEntities);
	}
	
	if (typeManager.hasHierarchicalRoot()) {
		EntityGraphicsScene* hierarchicalRoot = new EntityGraphicsScene(createEntityUID(), nullptr, this, getStateManager());
		hierarchicalRoot->setName(ot::FolderNames::HierarchicalProjectRoot);
		hierarchicalRoot->setGraphicsPickerKey(OT_INFO_SERVICE_TYPE_HierarchicalProjectService);
		hierarchicalRoot->setDeletable(false);
		hierarchicalRoot->setTreeItemSelectChildren(false);
		hierarchicalRoot->setManageChildVisibility(false);
		hierarchicalRoot->setManageParentVisibility(false);

		hierarchicalRoot->setVisibleTreeItemIcon("Default/Hierarchical");
		hierarchicalRoot->setHiddenTreeItemIcon("Default/Hierarchical");

		hierarchicalRoot->registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection |
			ot::EntityCallbackBase::Callback::DataHandle,
			OT_INFO_SERVICE_TYPE_HierarchicalProjectService
		);

		ot::VisualisationTypes visTypes = hierarchicalRoot->getVisualizationTypes();
		hierarchicalRoot->setCustomVisualizationViewFlags(ot::VisualisationTypes::GraphicsView, ot::WidgetViewBase::ViewIsCentral | ot::WidgetViewBase::ViewNameAsTitle);

		addEntityToModel(hierarchicalRoot->getName(), hierarchicalRoot, m_entityRoot, true, allNewEntities);
	}

	// Now we load the default materials from the template definition
	if (!DataBase::instance().getCollectionName().empty())
	{
		TemplateDefaultManager::getTemplateDefaultManager()->loadDefaultTemplate();
		loadDefaultMaterials();
	}

	// We have changed the model data
	m_anyDataChangeSinceLastWrite = true;

	// Now create the visualization items if needed
	if (Application::instance()->isUiConnected())
	{
		enableQueuingHttpRequests(true);
		auto raii = m_serviceState.setTemporaryState(ot::ModelServiceState::BuildingNavigationTree);
		createVisualizationItems();
		enableQueuingHttpRequests(false);
	}	
}

Model::~Model()
{
	m_serviceState.setIsShuttingDown(true);

	// Restore the original version if needed
	// This must be called before cleaerAll since clearAll will reset the state manager
	if (m_stateManager) {
		m_stateManager->restoreOriginalVersionIfNeeded();
	}

	// delete all entities
	clearAll();

	if (m_stateManager != nullptr) {
		delete m_stateManager;
		m_stateManager = nullptr;
	}
}

void Model::initialize() {
	// Create a new project structure
	resetToNew();

	// Create the UI ribbon and actions
	auto ui = Application::instance()->getUiComponent();
	if (ui) {
		enableQueuingHttpRequests(true);
		setupUIControls(ui);
		enableQueuingHttpRequests(false);
	}

	// Here we set a dummy project name (needs to be changed later on)
	DataBase::instance().setCollectionName(m_collectionName);
}

void Model::detachAllViewer()
{
	m_visualizationModelID = 0;
}

void Model::setupUIControls(ot::components::UiComponent* _ui)
{	
	assert(!m_uiCreated);

	ot::LockTypes modelRead(ot::LockType::ModelRead);
	ot::LockTypes modelWrite(ot::LockType::ModelWrite);

	// Load the template defaults if any
	TemplateDefaultManager::getTemplateDefaultManager()->loadDefaults("UI Configuration");

	// Add default pages, groups and buttons
	const std::string pageName = Application::instance()->getToolBarPageName();
	_ui->addMenuPage(pageName);
	_ui->addMenuGroup(pageName, "Edit");
	_ui->addMenuButton(m_undoButton);
	_ui->addMenuButton(m_redoButton);
	_ui->addMenuButton(m_deleteButton);

	if (this->getProjectType() != OT_ACTION_PARAM_SESSIONTYPE_HIERARCHICAL &&
		this->getProjectType() != OT_ACTION_PARAM_SESSIONTYPE_FILEMANAGEMENT) 
	{
		// Add pages, groups and buttons for non-hierarchical projects
		_ui->addMenuButton(m_datasetInfoButton);

		_ui->addMenuPage("View");

		_ui->addMenuGroup(pageName, "Geometry");
		_ui->addMenuGroup(pageName, "Material");
		_ui->addMenuGroup(pageName, "Parameters");
		_ui->addMenuGroup(pageName, "Groups");
		_ui->addMenuGroup(pageName, "Plots");

		_ui->addMenuButton(m_infoButton);
		_ui->addMenuButton(m_createParameterButton);
		_ui->addMenuButton(m_createGroupButton);
		_ui->addMenuButton(m_showDependencyGraph);
	}

	Application::instance()->addButtons();

	m_uiCreated = true;

	// Send an initial notification to properly set the state of the new controls
	Application::instance()->getSelectionHandler().clearAllBufferAndNotify();

	updateUndoRedoStatus();
}

void Model::updateUndoRedoStatus()
{
	if (!m_uiCreated) return;

	enableQueuingHttpRequests(true);

	// Update the text for the undo button
	std::string text = getStateManager()->getCurrentModelStateDescription();
	if (text.empty()) text = "Undo";
	text += " (Ctrl+Z)";
	
	Application::instance()->getNotifier()->setToolTip(m_undoButton.getFullPath(), text);

	// Update the text for the redo button
	text = getStateManager()->getRedoModelStateDescription();
	if (text.empty()) text = "Redo";
	text += " (Ctrl+Y)";
	Application::instance()->getNotifier()->setToolTip(m_redoButton.getFullPath(), text);

	// Update the state for undo and redo button
	std::list<std::string> enabled;
	std::list<std::string> disabled;

	if (getStateManager()->canUndo())
	{
		enabled.push_back(m_undoButton.getFullPath());
	}
	else
	{
		disabled.push_back(m_undoButton.getFullPath());
	}

	if (getStateManager()->canRedo())
	{
		enabled.push_back(m_redoButton.getFullPath());
	}
	else
	{
		disabled.push_back(m_redoButton.getFullPath());
	}

	Application::instance()->getNotifier()->enableDisableControls(enabled, disabled);

	enableQueuingHttpRequests(false);
}

void Model::addEntityToModel(std::string entityPath, EntityBase *entity, EntityBase *root, bool addVisualizationContainers, std::list<EntityBase *> &newEntities )
{
	// This methods adds the entity with the given name to the model. If necessary, it creates container entities to build the entity tree.
	// Also, UIDs are assigned to all entities and the model pointer is set to this model.
	// All newly added entities are stored in the newEntities list

	// First of all get the first part of the entity path and check whether the folder is already present

	const char separator = '/';
	std::string::size_type pos;

	if ((pos = entityPath.find(separator)) == std::string::npos)
	{
		// The entity name does not contain a path -> add the entity to the root
		EntityContainer *container = dynamic_cast<EntityContainer *>(root);

		if (container == nullptr)
		{
			// The problem here is that the parent item exists, but is not a container. This should not happen if the model is described by a proper tree.
			// Seet a new name to the entity and add it again
			
			std::map<std::string, bool> entityNames = getListOfEntityNames();

			int count = 1;
			do
			{
				entity->setName(getGeometryRootName() + "/import_" + std::to_string(count));
			}
			while (entityNames[entity->getName()]);

			// Now we have a unique name for the entity
			addEntityToModel(entity->getName(), entity, m_entityRoot, addVisualizationContainers, newEntities);
			return;
		}
		else
		{
			// Add the item to the container
			if (entity->getEntityID() == 0)
			{
				// The entity Id has not yet been defined, so we need to add it here
				entity->setEntityID(createEntityUID());
			}
			entity->setObserver(this);
			entity->setModelState(getStateManager());
			entity->setParent(container);
			container->addChild(entity);

			addEntityToMap(entity);
			newEntities.push_back(entity);
			setModified();
		}
	}
	else
	{
		// Extract the first part and search for the item
		std::string folderName = entityPath.substr(0, pos);
		std::string entityName = entityPath.substr(pos + 1);

		if (root != m_entityRoot) folderName = root->getName() + "/" + folderName;

		// Check whetehr the container already exists and if not, create it
		EntityContainer *containerRoot = dynamic_cast<EntityContainer *>(root);
		assert(containerRoot != nullptr);

		std::list<EntityBase *> childList = containerRoot->getChildrenList();
		EntityContainer *container = nullptr;

		for (auto child : childList)
		{
			if (child->getName() == folderName)
			{
				container = dynamic_cast<EntityContainer *>(child);

				if (container == nullptr)
				{
					std::map<std::string, bool> entityNames = getListOfEntityNames();

					int count = 0;
					do
					{
						entity->setName(getGeometryRootName() + "/import_" + std::to_string(++count));
					} 
					while (entityNames[entity->getName()]);

					// Now we have a unique name for the entity
					addEntityToModel(entity->getName(), entity, m_entityRoot, addVisualizationContainers, newEntities);
					return;
				}
				break;
			}
		}

		if (container == nullptr)
		{
			// The container does not exist, create a new item
			container = new EntityContainer(createEntityUID(), root, this, getStateManager());

			container->setName(folderName);
			container->setTreeItemEditable(entity->getTreeItemEditable() && m_entityRoot != containerRoot); // If the entity is editable, a newly created container 
																						  // should be editable, too - if it is not a top level container
			container->setCreateVisualizationItem(addVisualizationContainers);

			containerRoot->addChild(container);

			addEntityToMap(container);
			newEntities.push_back(container);
			setModified();

			// Here we also need to add a new visualitation container item to the visualization model
			if (addVisualizationContainers)
			{
				addVisualizationContainerNode(folderName, container->getEntityID(), container->getTreeItemEditable());
			}
		}

		// Now recursively add the entity
		addEntityToModel(entityName, entity, container, addVisualizationContainers, newEntities);
	}
}

void  Model::addEntityToMap(EntityBase *entity)
{
	m_entityMap[entity->getEntityID()] = entity;
	Application::instance()->getBlockHandler().processEntity(entity);
	setModified();

	// Check whether a parameter has been added
	EntityParameter *parameter = dynamic_cast<EntityParameter *>(entity);

	if (parameter != nullptr)
	{
		setParameter(parameter->getName(), parameter->getNumericValue(), parameter);
	}
}

void Model::removeEntityWithChildrenFromMap(EntityBase *entity, bool keepInProject, bool keepParameterDependency, std::list<EntityBase*> &removedEntities)
{
	EntityContainer *container = dynamic_cast<EntityContainer*>(entity);

	if (container != nullptr)
	{
		for (auto child : container->getChildrenList())
		{
			removeEntityWithChildrenFromMap(child, keepInProject, keepParameterDependency, removedEntities);
		}
	}

	removeEntityFromMap(entity, keepInProject, keepParameterDependency);
	removedEntities.push_back(entity);
}

void Model::removeEntityFromMap(EntityBase *entity, bool keepInProject, bool keepParameterDependency, bool considerChildren)
{
	if (!keepParameterDependency)
	{
		// Remove the dependencies on this entity
		removeParameterDependency(entity->getEntityID());
	}

	// Depending on the operation, the entity might already have been removed from the list
	m_entityMap.erase(entity->getEntityID());
	
	// Now we also remove the entity from the model state manager (this will also remove all children from the state Manager)
	// Removing the children here from the state manager is important, since not the entire information about an entity may be loaded 
	// (e.g. the data entities). In this case, the remove function would not automatically be called for these entities although they are
	// no longer referenced in the model.

	if (!keepInProject)
	{
		getStateManager()->removeEntity(entity->getEntityID(),considerChildren);
	}

	// Removed entity from blockHandler map
	Application::instance()->getBlockHandler().removeFromMap(entity);

	Application::instance()->getSelectionHandler().deselectEntity(entity->getEntityID());
	setModified();
}

void Model::updateMapEntries(EntityBase* _entity)
{
	m_entityMap.erase(_entity->getEntityID());
	m_entityMap.insert({ _entity->getEntityID(),_entity });
	
	getStateManager()->modifyEntityVersion(_entity->getEntityID(), _entity->getEntityStorageVersion());
	
	EntityBase* base =	_entity->getParent();
	if (base != nullptr)
	{
		EntityContainer* container = dynamic_cast<EntityContainer*>(base);
		if (container != nullptr)
		{
			container->replaceChild(_entity);
		}
		else
		{
			assert(false); // parent entities should always be container 
		}
	}


	for (const auto& entityByID : m_entityMap)
	{
		EntityBase* entity = entityByID.second;
		if (entity->getEntityType() == EntityBase::DATA)
		{
			assert(false); // data entities should not be directly stored in the map.
			if (entity->getParent()->getEntityID() == _entity->getEntityID())
			{
				entity->setParent(_entity);
			}
		}
	}
	
	 //Removed entity from blockHandler map
	//Application::instance()->getBlockHandler().removeFromMap(entity);

}

bool Model::entityExists(ot::UID uID)
{
	return (m_entityMap.count(uID) > 0);
}

ot::UID Model::createEntityUID()
{
	return getStateManager()->createEntityUID();
}

void Model::addEntityNamesToList(EntityBase *entity, std::map<std::string, bool> &list)
{
	list[entity->getName()] = true;

	EntityContainer *entityContainer = dynamic_cast<EntityContainer *> (entity);

	if (entityContainer != nullptr)
	{
		std::list<EntityBase *> children = entityContainer->getChildrenList();

		for (auto child : children)
		{
			addEntityNamesToList(child, list);
		}
	}
}

void Model::addEntityUIToList(EntityBase *entity, std::map<ot::UID, bool> &list)
{
	list[entity->getEntityID()] = true;

	EntityContainer *entityContainer = dynamic_cast<EntityContainer *> (entity);

	if (entityContainer != nullptr)
	{
		std::list<EntityBase *> children = entityContainer->getChildrenList();

		for (auto child : children)
		{
			addEntityUIToList(child, list);
		}
	}
}

std::map<std::string, bool> Model::getListOfEntityNames()
{
	std::map<std::string, bool> existingEntityNames;

	std::list<EntityBase *> entityList = m_entityRoot->getChildrenList();

	for (auto entity : entityList)
	{
		addEntityNamesToList(entity, existingEntityNames);
	}

	return existingEntityNames;
}

void Model::addEntityIDsToList(EntityBase *entity, std::map<std::string, ot::UID> &list)
{
	list[entity->getName()] = entity->getEntityID();

	EntityContainer *entityContainer = dynamic_cast<EntityContainer *> (entity);

	if (entityContainer != nullptr)
	{
		std::list<EntityBase *> children = entityContainer->getChildrenList();

		for (auto child : children)
		{
			addEntityIDsToList(child, list);
		}
	}
}

std::map<std::string, ot::UID> Model::getEntityNameToIDMap()
{
	std::map<std::string, ot::UID> entityNameToIDMap;

	std::list<EntityBase *> entityList = m_entityRoot->getChildrenList();

	for (auto entity : entityList)
	{
		addEntityIDsToList(entity, entityNameToIDMap);
	}

	return entityNameToIDMap;
}

void Model::getModelBox(double &xmin, double &xmax, double &ymin, double &ymax, double &zmin, double &zmax)
{
	xmin = xmax = ymin = ymax = zmin = zmax = 0.0;

	m_entityRoot->getEntityBox(xmin, xmax, ymin, ymax, zmin, zmax);
}

void Model::setVisualizationModel(ot::UID visModelID)
{
	m_visualizationModelID = visModelID;

	if (Application::instance()->isUiConnected())
	{
		enableQueuingHttpRequests(true);

		if (m_entityRoot != nullptr)
		{
			// Ensure that the root nodes have a visualization item
			//createVisualizationItems();

			auto raii = m_serviceState.setTemporaryState(ot::ModelServiceState::BuildingNavigationTree);
			m_entityRoot->addVisualizationNodes();
		}

		// Request a view reset
		Application::instance()->getNotifier()->resetAllViews(m_visualizationModelID);

		Application::instance()->getSelectionHandler().clearAllBufferAndNotify();

		updateVersionGraph();
		enableQueuingHttpRequests(false);
	}
	else
	{
		OT_LOG_E("UI needs to be available before the visualization model is set");
	}
}

void Model::createVisualizationItems()
{
	if (m_visualizationModelID == 0) return;

	// Ensure that the root nodes have a visualization item
	std::list<EntityBase *> entityList = m_entityRoot->getChildrenList();

	for (auto entity : entityList)
	{
		auto temp = dynamic_cast<EntityContainer*>(entity);
		if (temp != nullptr && false)
		{
			addVisualizationContainerNode(entity->getName(), entity->getEntityID(), entity->getTreeItemEditable());
		}
		else
		{
			entity->addVisualizationNodes();
		}
	}
}

void Model::addVisualizationContainerNode(const std::string &name, ot::UID entityID, bool isEditable)
{
	ot::EntityTreeItem treeItem = EntityContainer::createDefaultTreeItem();
	treeItem.setEntityID(entityID);
	treeItem.setEntityName(name);
	treeItem.setIsEditable(isEditable);
	
	ot::VisualisationTypes visTypes;
	Application::instance()->getNotifier()->addVisualizationContainerNode(m_visualizationModelID, treeItem, visTypes);
}

ot::UID Model::getVisualizationModel()
{
	return m_visualizationModelID;
}

void Model::addModalCommand(ModalCommandBase *command)
{
	assert(std::find(m_modalCommands.begin(), m_modalCommands.end(), command) == m_modalCommands.end()); // Ensure that the command is not yet in the list
	
	m_modalCommands.push_back(command);
}

void Model::removeModalCommand(ModalCommandBase *command)
{
	assert(std::find(m_modalCommands.begin(), m_modalCommands.end(), command) != m_modalCommands.end());  // Ensure that the command is in the list

	m_modalCommands.erase(std::find(m_modalCommands.begin(), m_modalCommands.end(), command));
}

void Model::requestImportTableFile(const std::string& _itemName)
{
	// Get a file name for the Table file from the UI

	m_newTableItemName = _itemName;
	Application::instance()->getNotifier()->requestFileForReading("Import Table File", "Table files (*.csv)", OT_ACTION_CMD_ImportTableFile, DataBase::instance().getSiteID());
}

void Model::importTableFile(const std::string &fileName, bool removeFile)
{
	TableReader reader;
	reader.setModel(this);
	ot::EntityCallbackBase cb;
	std::string error = reader.readFromFile(fileName, m_newTableItemName, this, getStateManager(), cb);

	if (removeFile)
	{
		std::remove(fileName.c_str());
	}

	if (!error.empty())
	{
		Application::instance()->getNotifier()->reportError(error);
	}
}

void Model::handleCreateNewParameter()
{
	enableQueuingHttpRequests(true);

	std::map<std::string, bool> allEntities = getListOfEntityNames();
	int count = 1;

	std::string parameterName;

	do
	{
		parameterName = getParameterRootName() + "/parameter" + std::to_string(count);
		count++;

	} while (allEntities.find(parameterName) != allEntities.end());

	EntityParameter *parameterItem = createNewParameterItem(parameterName);

	// Here we also need to add a new visualitation container item to the visualization model

	ot::EntityTreeItem treeItem = parameterItem->getTreeItem();
	treeItem.setEntityID(parameterItem->getEntityID());
	treeItem.setEntityName(parameterName);

	ot::VisualisationTypes visTypes;
	Application::instance()->getNotifier()->addVisualizationContainerNode(m_visualizationModelID, treeItem, visTypes);

	setModified();

	updatePropertyGrid(); // We need to update the property grid to make sure that the new material will become visible in the material selection

	modelChangeOperationCompleted("create new parameter: " + parameterName);

	enableQueuingHttpRequests(false);
}

void Model::handleCreateNewGroup()
{
	ot::UIDList selectedEntities = Application::instance()->getSelectionHandler().getSelectedEntityIDs();

	// Determine list of parent folders
	std::list<EntityBase*> containerFolders;

	for (auto entityID : selectedEntities)
	{
		EntityBase *entity = getEntityByID(entityID);
		if (entity != nullptr)
		{
			if (entity->getClassName() == "EntityContainer")
			{
				// We have a container entity selected
				containerFolders.push_back(entity);
			}
		}
	}

	std::list<EntityBase*> parentFolders = removeChildrenFromList(containerFolders);

	if (parentFolders.size() != 1)
	{
		std::string error = "Unable to determine location for new group. Please select one parent folder.";
		Application::instance()->getNotifier()->reportError(error);
		return;
	}

	std::string parentName = parentFolders.front()->getName();
	std::string groupName;

	std::list<std::string> folderItemsList = getListOfFolderItems(parentName, false);
	std::set<std::string> folderItemsSet(folderItemsList.begin(), folderItemsList.end());

	int count = 1;
	do
	{
		groupName = parentName + "/Group" + std::to_string(count);
		count++;

	} while (folderItemsSet.find(groupName) != folderItemsSet.end());

	EntityContainer *groupEntity= new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
	groupEntity->setName(groupName);
	groupEntity->setTreeItemEditable(true);

	ot::GeometryOperations::EntityList allNewEntities;
	addEntityToModel(groupEntity->getName(), groupEntity, getRootNode(), false, allNewEntities);
	addVisualizationContainerNode(groupEntity->getName(), groupEntity->getEntityID(), groupEntity->getTreeItemEditable());

	setModified();
	updatePropertyGrid(); // We need to update the property grid to make sure that the new group will become visible in the group selection

	// Inform modeling service about the new group and set this as the new default for shape creation
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_LatestParentGroup, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_NAME, ot::JsonString(groupName, doc.GetAllocator()), doc.GetAllocator());

	std::string response;
	Application::instance()->sendMessage(false, OT_INFO_SERVICE_TYPE_ModelingService, doc, response);

	modelChangeOperationCompleted("create new group: " + groupName);

	Application::instance()->getNotifier()->selectObject(getVisualizationModel(), groupEntity->getEntityID());
}

void Model::handleShowDatasetInformation()
{
	const std::string datasetInfoRootName = ot::FolderNames::DatasetFolder + "/Views";
	
	ot::NewModelStateInfo newStateInfo;

	std::unique_ptr<EntityBase> cont;
	EntityBase* containerBase = findEntityFromName(datasetInfoRootName);
	if (containerBase == nullptr)
	{
		containerBase = new EntityContainer(createEntityUID(), nullptr, nullptr, nullptr);
		containerBase->setName(datasetInfoRootName);
		containerBase->storeToDataBase();
		cont.reset(containerBase);
		newStateInfo.addTopologyEntity(*containerBase);
	}

	EntityContainer* container = dynamic_cast<EntityContainer*>(containerBase);
	if (!container)
	{
		OT_LOG_E("Unable to show dataset information. Dataset info root entity is not of the expected type.");
		return;
	}

	std::list<std::string> existingNames = getListOfFolderItems(container->getName(), false);

	const std::string datasetInfoEntityName = ot::EntityName::createUniqueEntityName(container->getName(), existingNames, "Dataset Info");

	ot::EntityDatasetInfo infoEntity(createEntityUID(), nullptr, nullptr, nullptr);
	infoEntity.setName(datasetInfoEntityName);
	EntityBase* scriptFolder = findEntityFromName(ot::FolderNames::PythonScriptFolder);
	EntityBase* manifestFolder = findEntityFromName(ot::FolderNames::PythonManifestFolder);
	infoEntity.setDeletable(true);
	infoEntity.setTreeItemEditable(true);
	infoEntity.createProperties(Application::instance()->getProjectName(), scriptFolder->getEntityID(),manifestFolder->getEntityID());
	infoEntity.storeToDataBase();

	newStateInfo.addTopologyEntity(infoEntity);

	addEntitiesToModel(newStateInfo, "Add dataset info view", true, true, true);
	Application::instance()->handleProjectSave();

	ot::Frontend::setEntitySelected(datasetInfoEntityName, true, true, true);
}

EntityParameter* Model::createNewParameterItem(const std::string &parameterName)
{
	EntityContainer *entityParameterRoot = dynamic_cast<EntityContainer*>(findEntityFromName(getParameterRootName()));
	if (entityParameterRoot == nullptr)
	{
		entityParameterRoot = new EntityContainer(createEntityUID(), nullptr, this, getStateManager());
		entityParameterRoot->setName(getParameterRootName());

		ot::GeometryOperations::EntityList allNewEntities;
		addEntityToModel(entityParameterRoot->getName(), entityParameterRoot, m_entityRoot, true, allNewEntities);

		addVisualizationContainerNode(entityParameterRoot->getName(), entityParameterRoot->getEntityID(), entityParameterRoot->getTreeItemEditable());
	}

	EntityParameter *parameterItem = new EntityParameter(createEntityUID(), entityParameterRoot, this, getStateManager());
	
	parameterItem->setName(parameterName);
	parameterItem->setTreeItemEditable(true);
	parameterItem->createProperties();

	entityParameterRoot->addChild(parameterItem);

	addEntityToMap(parameterItem);

	return parameterItem;
}

void Model::setParameter(const std::string &name, double value, EntityParameter *parameter)
{
	std::string baseName = name.substr(getParameterRootName().size() + 1);
	m_parameterMap[baseName] = std::pair<double, EntityParameter*>(value, parameter);
}

void Model::removeParameter(const std::string &name)
{	
	std::string baseName = name.substr(getParameterRootName().size() + 1);
	m_parameterMap.erase(baseName);
}

void Model::setParameterDependency(std::list<std::string> &parameters, ot::UID entityID, const std::string &propertyName, const std::string& propertyGroup)
{
	std::set<std::string> parameterSet;
	for (const auto& param : parameters)
	{
		parameterSet.insert(param);
	}

	// First, we remove this dependency from all parameters
	for (auto &parameter : m_parameterMap)
	{
		// Make sure that we don't want to add the dependency for this parameter again
		if (parameterSet.count(parameter.first) == 0)
		{
			parameter.second.second->removeDependency(entityID, propertyName, propertyGroup);
		}
	}

	// Now we add the dependency to the affected paramters
	for (auto &parameter : parameters)
	{
		m_parameterMap[parameter].second->addDependency(entityID, propertyName,propertyGroup);
	}
}

void Model::removeParameterDependency(ot::UID entityID)
{
	// Here we need to check whether we are currently removing a parameter. 
	EntityParameter *parameterEntity = dynamic_cast<EntityParameter *>(getEntityByID(entityID));		

	for (auto &parameter : m_parameterMap)
	{
		if (parameter.second.second->hasDependency(entityID))
		{
			if (parameterEntity != nullptr)
			{
				// The currently to be deleted parameter depends on the parameter -> remove te dependeny of the to be deleted parameter, but add all 
				// the parameter dependencies to the parent

				parameter.second.second->removeDependency(entityID);

				std::map<ot::UID, std::map<std::string, bool>> dependencyMap = parameterEntity->getDependencies();

				for (auto &entityDependency : dependencyMap)
				{
					for (auto &propertyDependency : entityDependency.second)
					{
						parameter.second.second->addDependencyByIndex(entityDependency.first, propertyDependency.first);
					}
				}
			}
			else
			{ 
				// The current entity depends on the parameter -> remove it from the parameters dependency list
				parameter.second.second->removeDependency(entityID);
			}
		}
	}

	// Check whether we are removing a parameter
	if (parameterEntity != nullptr)
	{
		removeParameter(parameterEntity->getName());

		// Now we need to replace the parameter by its value in all depending expressions
		replaceParameterByString(parameterEntity, "(" + parameterEntity->getValue() + ")");
	}
}

double Model::calculateDeflectionFromAllEntities()
{
	std::list<EntityBase *> entities;
	getAllEntities(entities);

	return calculateDeflectionFromListOfEntities(entities);
}

double Model::calculateDeflectionFromListOfEntities(std::list<EntityBase *> &entities)
{
	// Determine the bounding box of the entity list
	BoundingBox boundingBox;

	for (auto entity : entities)
	{
		double xmin(0.0), xmax(0.0), ymin(0.0), ymax(0.0), zmin(0.0), zmax(0.0);
		entity->getEntityBox(xmin, xmax, ymin, ymax, zmin, zmax);

		boundingBox.extend(xmin, xmax, ymin, ymax, zmin, zmax);
	}

	// Now determine the deflection for facetting the entity based on the bounding box diagonal.
	double deflection = 0.0008 * boundingBox.getDiagonal();

	return deflection;
}

std::list<EntityBase *> Model::removeChildrenFromList(std::list<EntityBase *> selectedEntities)
{
	// The selectedEntities list may contain top level items and children altogether. The function will only add top level nodes to the list.

	// In a first step, bild a map with used entity pointers
	std::map<EntityBase *, bool> entityMap;
	for (auto entity : selectedEntities)
	{
		entityMap[entity] = true;
	}

	// Now loop through all items in the list and check whether a parent of the item is part of the list as well.
	// If not, add the entity to the new list of top level entities.

	std::list<EntityBase *> selectedTopLevelEntities;

	for (auto entity : selectedEntities)
	{
		bool parentFound = false;

		EntityBase *currentEntity = entity->getParent();

		while (currentEntity != nullptr)
		{
			if (entityMap.find(currentEntity) != entityMap.end())
			{
				parentFound = true;
				break;
			}

			currentEntity = currentEntity->getParent();
		}

		if (!parentFound) selectedTopLevelEntities.push_back(entity);
	}

	return selectedTopLevelEntities;
}

std::list<EntityBase*> Model::getListOfSelectedEntities(const std::string& typeFilter)
{
	std::list<EntityBase *> selectedEntities;

	for (ot::UID entityID : Application::instance()->getSelectionHandler().getSelectedEntityIDs())
	{
		EntityBase *entity = getEntityByID(entityID);

		if (typeFilter == "" || entity->getClassName() == typeFilter)
		{
			selectedEntities.push_back(entity);
		}
	}

	return selectedEntities;
}

void Model::addPropertiesToEntities(std::list<ot::UID>& entityIDList, const ot::PropertyGridCfg& _configuration)
{
	EntityProperties properties;
	properties.buildFromConfiguration(_configuration, getRootNode(), EntityProperties::All);

	std::list<EntityPropertiesBase*> allProperties = properties.getListOfAllProperties();

	bool anyPropertyAdded = false;

	// Now we loop through all entities
	for (auto entityID : entityIDList)
	{
		EntityBase* entity = getEntityByID(entityID);
		assert(entity != nullptr);

		for (auto prop : allProperties)
		{
			if (!entity->getProperties().propertyExists(prop->getName()))
			{
				// This property does not yet exist
				EntityPropertiesBase* newProperty = prop->createCopy();
				entity->getProperties().createProperty(newProperty, prop->getGroup());
				entity->setModified();

				anyPropertyAdded = true;
			}
		}
	}

	if (anyPropertyAdded)
	{
		updatePropertyGrid();
	}
}

void Model::updatePropertiesOfEntities(std::list<ot::UID>& entityIDList, const std::string& _entitiesJson)
{
	EntityProperties properties;
	properties.buildFromJSON(_entitiesJson, getRootNode());

	std::list<EntityPropertiesBase*> allProperties = properties.getListOfAllProperties();

	bool anyPropertyAdded = false;

	// Now we loop through all entities
	for (auto entityID : entityIDList)
	{
		EntityBase* entity = getEntityByID(entityID);
		assert(entity != nullptr);
		for (auto prop : allProperties)
		{
			EntityPropertiesBase* newProperty = prop->createCopy();
			entity->getProperties().updateProperty(newProperty, prop->getGroup());
			entity->setModified();
			anyPropertyAdded = true;
		}
	}
	
	if (anyPropertyAdded)
	{
		updatePropertyGrid();
	}
}

void Model::handleDeleteSelectedShapes()
{
	std::list<EntityBase *> selectedEntities;
	for (ot::UID entityID : Application::instance()->getSelectionHandler().getSelectedEntityIDs())
	{
		EntityBase* entity = getEntityByID(entityID);
		if (entity) {
			// Only concider deleteble entities
			if (entity->getDeletable()) {
				selectedEntities.push_back(entity);
			}
		}
	}

	// No shapes are selected. Ignore
	if (selectedEntities.empty()) {
		return;
	}

	// Remove all protected entities from the list
	std::list<EntityBase *> selectedUnprotectedEntities;
	std::list<EntityBase *> protectedEntities;

	for (auto entity : selectedEntities)
	{
		if (!isProtectedEntity(entity))
		{
			selectedUnprotectedEntities.push_back(entity);
		}
		else
		{
			protectedEntities.push_back(entity);
		}
	}

	removeParentsOfProtected(selectedUnprotectedEntities,protectedEntities);

	// Now we remove all entities from the visualizaton and delete them afterward (if they are not protected)
	std::list<ot::UID> removeFromDisplay;

	// Remove all children from the list
	std::list<EntityBase *> selectedTopLevelEntities = removeChildrenFromList(selectedUnprotectedEntities);

	for (auto entity : selectedTopLevelEntities)
	{
		removeFromDisplay.push_back(entity->getEntityID());
		Application::instance()->getBlockHandler().collectHiddenConnectorIDs(entity, removeFromDisplay);

		// Update connections in blockHandler map before deleting the blockEntity
		Application::instance()->getBlockHandler().entityRemoved(entity, selectedTopLevelEntities);

		// Remove the entity from the entity map and also from the model state
		removeEntityFromMap(entity, false, false);
		delete entity;
	}

	removeFromDisplay.unique();

	removeShapesFromVisualization(removeFromDisplay);

	Application::instance()->getBlockHandler().mergeRedundantCircuitConnectors();

	setModified();
	modelChangeOperationCompleted("delete objects");
}

void Model::removeShapesFromVisualization(std::list<ot::UID> &removeFromDisplay)
{
	if (m_visualizationModelID != 0)
	{
		Application::instance()->getNotifier()->removeShapesFromVisualization(m_visualizationModelID, removeFromDisplay);
	}
}

void Model::deleteEntity(EntityBase *entity)
{
	std::list<ot::UID> removeFromDisplay;
	removeFromDisplay.push_back(entity->getEntityID());

	// Remove the entity from the entity map and also delete it from the project state
	removeEntityFromMap(entity, false, false);

	delete entity;
	entity = nullptr;

	removeShapesFromVisualization(removeFromDisplay);
	setModified();
}

bool Model::isProtectedEntity(EntityBase *entity)
{
	if (entity->getParent() == nullptr) return true;
	if (entity->getParent() == m_entityRoot) return true;
	
	return !entity->getDeletable();
}

bool Model::anyMeshItemSelected(std::list<ot::UID> &selectedEntityID)
{
	for (auto entityID : selectedEntityID)
	{
		EntityMesh *entity = dynamic_cast<EntityMesh *> (m_entityMap[entityID]);
		if (entity != nullptr) return true;
	}

	return false;
}

bool Model::anyMaterialItemSelected(std::list<ot::UID> &selectedEntityID)
{
	for (auto entityID : selectedEntityID)
	{
		EntityMaterial *entity = dynamic_cast<EntityMaterial *> (m_entityMap[entityID]);

		if (entity != nullptr) return true;
	}

	return false;
}

void Model::modelItemRenamed(ot::UID entityID, const std::string &newName)
{
	EntityBase *entity = getEntityByID(entityID);
	assert(entity != nullptr);
	if (entity == nullptr) return;

	std::string fromPath = entity->getName();

	// Determine the full path name after the rename
	std::string toPath = entity->getName();
	size_t index = toPath.rfind("/");
	if (index == std::string::npos)
	{
		toPath = newName;
	}
	else
	{
		toPath = toPath.substr(0, index+1) + newName;
	}

	std::string error;

	// Check whether the name is empty
	if (newName.empty()) error = "The names must not be empty.";

	// Check whether the new name contains any invalid characters
	if (newName.find('/') != std::string::npos) error = "The names must not contain \"/\" characters.";

	// Check whether the new entity name is already in use
	if (findEntityFromName(toPath) != nullptr) error = "The new name is already in use.";

	EntityParameter *parameter = dynamic_cast<EntityParameter *>(entity);
	if (parameter != nullptr)
	{
		// Check the parameter name
		if (!checkParameterName(toPath.substr(getParameterRootName().size() + 1)))
		{
			error = "Invalid parameter name.";
		}
	}



	// Check whether we have encountered an error in one of the previous operations
	if (!error.empty())
	{
		reportError(error);

		ot::JsonDocument notify;
		notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_SetEntityName, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_ITM_ID, entityID, notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_ITM_Name, ot::JsonString(entity->getName(), notify.GetAllocator()), notify.GetAllocator());

		std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
		Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);
		return;
	}

	// Special handling in case we are renaming a parameter
	if (parameter != nullptr)
	{ 
		// Remove and re-add the parameter from the parameter map
		removeParameter(fromPath);
		setParameter(toPath, parameter->getNumericValue(), parameter);

		// Now we need to rename the parameter in all dependent expressions
		replaceParameterByString(parameter, toPath.substr(getParameterRootName().size() + 1));
	}

	// Rename the corresponding path in each entity name
	std::string filter = fromPath + "/";

	for (auto ent : m_entityMap)
	{
		EntityBase *item = ent.second;

		if (item->getName().size() == fromPath.size())
		{
			if (item->getName() == fromPath)
			{
				item->setName(toPath);
			}
		}
		else if (item->getName().size() > fromPath.size())
		{
			if (item->getName().substr(0, filter.size()) == filter)
			{
				std::string newName = toPath + item->getName().substr(filter.size() - 1);
				item->setName(newName);
			}
		}
	}

	modelChangeOperationCompleted("rename shapes");

	// Finally send the path rename operation to the entity
	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_RenameEntityName, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_PATH_FROM, ot::JsonString(fromPath, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_PATH_To, ot::JsonString(toPath, notify.GetAllocator()), notify.GetAllocator());

	std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
	Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);

	ot::EntityBlock* blockEntity = dynamic_cast<ot::EntityBlock*>(entity);
	if (blockEntity != nullptr)
	{
		blockEntity->createBlockItem();
		if (dynamic_cast<EntityBlockCircuitTerminal*>(blockEntity) != nullptr)
		{
			Application::instance()->getBlockHandler().notifySubcircuitsAboutTerminalChange(blockEntity->getName());
		}
	}

	Application::instance()->getVisualisationHandler().handleRenaming(entityID);
	refreshAllViews();
}

void Model::keySequenceActivated(const std::string &keySequence) {

}

void Model::updatePropertyGrid()
{
	EntityProperties properties;
	ot::PropertyGridCfg cfg;
	const ot::UIDList& selectedVisibleEntityIDs = Application::instance()->getSelectionHandler().getSelectedVisibleEntityIDs();
	if (selectedVisibleEntityIDs.size() > 0)
	{
		this->addCommonPropertiesToConfig(selectedVisibleEntityIDs, true, cfg);
	}	
	else
	{
		const ot::UIDList& selectedEntityIDs = Application::instance()->getSelectionHandler().getSelectedEntityIDs();
		this->addCommonPropertiesToConfig(selectedEntityIDs, true, cfg);
	}

	m_selectedVersion.clear();
	Application::instance()->getNotifier()->fillPropertyGrid(cfg);
}

void Model::setEntityOutdated(EntityBase *entity)
{
	m_pendingEntityUpdates[entity] = true;
}

void Model::setEntityUpdated(EntityBase *entity)
{
	if (m_pendingEntityUpdates.count(entity) != 0)
	{
		m_pendingEntityUpdates.erase(entity);
	}
}

void Model::clearEntityUpdates(EntityBase *entity)
{
	m_pendingEntityUpdates.clear();
}

void Model::addCommonPropertiesToConfig(const std::list<ot::UID> &entityIDList, bool visibleOnly, ot::PropertyGridCfg& _config)
{
	std::list<EntityBase *> entities;
	for (auto entityID : entityIDList)
	{
		EntityBase* entity = getEntityByID(entityID);
		OTAssertNullptr(entity);
		entity->propertiesAboutToBeShown();
		entities.push_back(entity);
	}

	EntityProperties props;
	getCommonProperties(entities, props);

	props.addToConfiguration(getRootNode(), visibleOnly, _config);
}

void Model::refreshAllViews()
{
	Application::instance()->getNotifier()->refreshAllViews(getVisualizationModel());
}

void Model::clearSelection()
{
	Application::instance()->getNotifier()->clearSelection(getVisualizationModel());
}

void Model::resetAllViews()
{
	Application::instance()->getNotifier()->resetAllViews(m_visualizationModelID);
}

void Model::setPropertiesFromJson(const std::list<ot::UID> &entityIDList, const ot::PropertyGridCfg& _configuration, bool itemsVisible)
{
	if (!m_selectedVersion.empty()) {
		this->setVersionPropertiesFromJson(_configuration);
	}
	else {
		std::list<EntityBase*> entities;
		for (auto entityID : entityIDList)
		{
			entities.push_back(getEntityByID(entityID));
		}

		EntityProperties valueProperties;
		valueProperties.buildFromConfiguration(_configuration, getRootNode(), EntityProperties::ValueOnly);

		handleParentGroupPropertyChange(entities, valueProperties);

		setProperties(entities, valueProperties);

		EntityProperties nonValueProperties;
		nonValueProperties.buildFromConfiguration(_configuration, getRootNode(), EntityProperties::NonValueOnly);
		updateEntityProperties(itemsVisible, std::move(entities), std::move(nonValueProperties));
	}
}

void Model::handleParentGroupPropertyChange(const std::list<EntityBase*>& _entities, EntityProperties& _nonValueProperties)
{
	std::string newGroupName;
	
	EntityPropertiesEntityList* groupProp = dynamic_cast<EntityPropertiesEntityList*>(_nonValueProperties.getProperty("Parent Group", "Group"));

	if (groupProp != nullptr)
	{
		newGroupName = groupProp->getValueName();
		_nonValueProperties.deleteProperty(groupProp->getName(), groupProp->getGroup());
	}

	if (!newGroupName.empty())
	{
		applyParentGroupChange(_entities, newGroupName);

		ot::JsonDocument doc;
		doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_LatestParentGroup, doc.GetAllocator()), doc.GetAllocator());
		doc.AddMember(OT_ACTION_PARAM_NAME, ot::JsonString(newGroupName, doc.GetAllocator()), doc.GetAllocator());

		std::string response;
		Application::instance()->sendMessage(false, OT_INFO_SERVICE_TYPE_ModelingService, doc, response);
	}
}

void Model::applyParentGroupChange(const std::list<EntityBase*> &entities, const std::string & newParentGroup)
{
	enableQueuingHttpRequests(true);
	std::list<ot::UID> itemsToSelect;

	std::list<EntityBase*> parentEntities = removeChildrenFromList(entities);

	// Now we rename all the parent Entities to the new parent
	for (auto entity : parentEntities)
	{
		std::string newName = ensureUniqueName(newParentGroup + "/" + entity->getNameOnly());

		renameEntityWithChildren(entity, newName);
		setEntityOutdated(entity);

		itemsToSelect.push_back(entity->getEntityID());
	}

	// We have changed the parent child relations due to the group change. Update them according to the new topology
	getStateManager()->buildChildrenInformation();

	// Finally, reset the parent group change property for all entities, since we have already handled this change
	for (auto entity : entities)
	{
		EntityPropertiesEntityList* groupProp = dynamic_cast<EntityPropertiesEntityList*>(entity->getProperties().getProperty("Parent Group", "Group"));
		if (groupProp != nullptr)
		{
			groupProp->resetNeedsUpdate();
		}
	}

	if (!itemsToSelect.empty())
	{
		Application::instance()->getNotifier()->selectObjects(m_visualizationModelID, itemsToSelect);
		refreshAllViews();
	}

	enableQueuingHttpRequests(false);
}

std::string Model::ensureUniqueName(const std::string& name)
{
	if (findEntityFromName(name) == nullptr)
	{
		return name;  // The name is already unique
	}

	int count = 0;
	std::string newName;

	do
	{
		count++;
		newName = name + "_" + std::to_string(count);

	} while (findEntityFromName(newName) != nullptr);

	return newName;
}

void Model::handleDiscardRedoInfoAndSavePromptResponse(ot::JsonDocument& _document)
{
	ot::MessageDialogCfg::BasicButton result = ot::MessageDialogCfg::stringToButton(ot::json::getString(_document, OT_ACTION_PARAM_Result));
	std::string comment = ot::json::getString(_document, OT_ACTION_PARAM_Info);

	if (result != ot::MessageDialogCfg::Yes)
	{
		// We need to remove the redo information
		const std::list<std::string> removedStates = getStateManager()->removeRedoModelStates();

		if (!removedStates.empty())
		{
			removeVersionGraphVersions(removedStates);
		}
	}

	projectSave(comment, true);
}

void Model::renameEntityWithChildren(EntityBase* entity, const std::string& newName)
{
	std::string oldName = entity->getName();

	// First, get a list of the entity and all its children
	std::list<std::pair<ot::UID, ot::UID>> entityAndChildrenID{ std::pair<ot::UID, ot::UID>(entity->getEntityID(), entity->getEntityStorageVersion()) };
	getListOfAllChildEntities(entity, entityAndChildrenID);

	std::list<EntityBase*> entityAndChildren;
	for (auto entityID : entityAndChildrenID)
	{
		entityAndChildren.push_back(getEntityByID(entityID.first));
	}

	// Now we remove all entties from the model, display and shapemanager
	std::list<ot::UID> removeFromDisplay;

	for (auto entityID : entityAndChildren)
	{
		removeFromDisplay.push_back(entity->getEntityID());

		// Remove the entity from the entity map and also from the model state
		std::list<EntityBase*> removedEntityList;
		removeEntityFromMap(entity, false, true, false);   // In this operation, we are removing the entity from the model. However, it will be added back again
														   // We keep the children, since this will also include the data entities
														   // in a later step, so the dependecy of the entityID on the parameter remains. Therefore, we keep it here.

		//removeEntityWithChildrenFromMap(entity, false, true, removedEntityList);  

		if (entity->getParent() != nullptr)
		{
			entity->getParent()->removeChild(entity);
			entity->setParent(nullptr);
		}
	}

	removeShapesFromVisualization(removeFromDisplay);

	// Now we rename all entities
	for (auto entity : entityAndChildren)
	{
		std::string nameWithoutParent = entity->getName().substr(oldName.size());
		std::string newEntityName = newName + nameWithoutParent;

		entity->setName(newEntityName);
	}

	// Add the entities back to the model at the new position
	for (auto entity : entityAndChildren)
	{
		// Since allChildrenList contains all children, we need to insert the entities one by one. This implies that
		// all hierarchical functionality on the entity needs to be turned off. Therefore, we need to detach the 
		// entity from its parent and also remove all pointers to the children. This information will automatically be
		// rebuilt by the addEntityToModel operation.
		entity->detachFromHierarchy();

		// Next, add the entity to the model again (at a new position)
		std::list<EntityBase*> newEntities;
		addEntityToModel(entity->getName(), entity, m_entityRoot, true, newEntities);

		// Finally add the entity to the visualization
		entity->addVisualizationNodes();
	}
}

void Model::setVersionPropertiesFromJson(const ot::PropertyGridCfg& _configuration) {
	if (m_selectedVersion.empty()) {
		OT_LOG_W("No version selected. Ignoring..");
		return;
	}

	ot::VersionGraphVersionCfg* version = getStateManager()->getVersionGraph().findVersion(m_selectedVersion);
	if (!version) {
		OT_LOG_E("Selected version not found \"" + m_selectedVersion + "\"");
		return;
	}

	std::list<ot::Property*> properties = _configuration.getAllProperties();
	for (ot::Property* prop : properties) {
		std::string path = prop->getPropertyPath();
		if (path == "Version/Label") {
			ot::PropertyString* actualProperty = dynamic_cast<ot::PropertyString*>(prop);
			if (!actualProperty) {
				OT_LOG_E("Property cast failed \"" + path + "\"");
				continue;
			}
			version->setLabel(actualProperty->getValue());
		}
		else {
			OT_LOG_E("Unknown version property \"" + path + "\"");
		}
	}

	getStateManager()->updateVersionEntity(m_selectedVersion);

	const ot::VersionGraphCfg& cfg = getStateManager()->getVersionGraph();
	this->sendVersionGraphToUI(cfg, cfg.getActiveVersionName(), cfg.getActiveBranchName());
}

void Model::setVersionLabel(const std::string& version, const std::string& label)
{
	ot::VersionGraphVersionCfg* versionObject = getStateManager()->getVersionGraph().findVersion(version);

	if (!versionObject) {
		OT_LOG_E("Selected version not found \"" + version + "\"");
		return;
	}

	versionObject->setLabel(label);

	getStateManager()->updateVersionEntity(version);

	const ot::VersionGraphCfg& cfg = getStateManager()->getVersionGraph();
	this->sendVersionGraphToUI(cfg, cfg.getActiveVersionName(), cfg.getActiveBranchName());
}

void Model::deleteProperty(const std::list<ot::UID> &entityIDList, const std::string& propertyName, const std::string& propertyGroup)
{
	std::list<EntityBase*> entities;
	for (auto entityID : entityIDList) entities.push_back(getEntityByID(entityID));

	std::list<EntityBase*> entitiesToSet = getListOfEntitiesToConsiderForPropertyChange(entities);

	bool needsUpdate = false;

	for (auto entity : entitiesToSet)
	{
		if (entity->getProperties().propertyExists(propertyName, propertyGroup))
		{
			// Check whether the property is deletable
			if (entity->getProperties().getProperty(propertyName, propertyGroup)->getProtected())
			{
				assert(0); // The property is protected, so we should not attempt to delete it
			}
			else
			{
				entity->getProperties().deleteProperty(propertyName, propertyGroup);
				entity->setModified();

				needsUpdate = true;
			}
		}
	}

	if (needsUpdate)
	{
		modelChangeOperationCompleted("Deleted property: " + propertyGroup + "/" + propertyName);
		updatePropertyGrid();
	}
}

void Model::getCommonProperties(const std::list<EntityBase *> &entities, EntityProperties &props)
{
	// Filter out properties which shall not be considered in this comparison
	// e.g. containers or children of certain other selected entities (e.g. mesh)

	// First bild a map of all selected entities
	std::map<EntityBase *, bool> entityMap;
	bool anyTopologyEntitySelected = false;
	for (auto entity : entities)
	{
		entityMap[entity] = true;
		if (entity->getEntityType() == EntityBase::TOPOLOGY)
		{
			if (dynamic_cast<EntityContainer *>(entity) != nullptr)
			{
				if (dynamic_cast<EntityContainer *>(entity)->getCreateVisualizationItem())
				{
					anyTopologyEntitySelected = true;
				}
			}
			else
			{
				anyTopologyEntitySelected = true;
			}
		}
	}

	// Now build a list with all entities for the comparison
	std::list<EntityBase *> entitiesToCompare;

	for (auto entity : entities)
	{
		// If any topology entity is selected, we just ignore the data entities 
		// This is relevant for 1d plot visualization where the curve entities are pointing to data entities
		// If only data enties are selected, then show their common properties
		bool isDataEntity = entity->getEntityType() == EntityBase::DATA;

		if (!isDataEntity)
		{
			if (dynamic_cast<EntityContainer *>(entity) != nullptr)
			{
				if (!dynamic_cast<EntityContainer *>(entity)->getCreateVisualizationItem())
				{
					isDataEntity = true;
				}
			}
		}

		if (!isDataEntity || !anyTopologyEntitySelected)
		{
			if (entity->considerForPropertyFilter())
			{
				// This entity is generally considered for the property filter.
				// We now need to check whether its parents are also in the list and if so, if one of them has the consider children flag set to false

				bool considerEntity = true;

				EntityBase *parent = entity->getParent();
				while (parent != nullptr)
				{
					if (entityMap.find(parent) == entityMap.end())
					{
						// This parent is not in the list of all items to compare -> stop the check here
						break;
					}

					if (!parent->considerChildrenForPropertyFilter())
					{
						considerEntity = false;
						break;
					}

					parent = parent->getParent();
				}

				if (considerEntity)
				{
					entitiesToCompare.push_back(entity);
				}
			}
		}
	}

	for (auto entity : entitiesToCompare)
	{
		if (entity == entitiesToCompare.front())
		{
			props = entity->getProperties();
		}
		else
		{
			entity->getProperties().checkMatchingProperties(props);
		}
	}
}

void Model::getEntityProperties(ot::UID entityID, bool recursive, const std::string& propertyGroupFilter, std::map<ot::UID, ot::PropertyGridCfg>& _entityProperties)
{
	// Get the specified entity
	EntityBase* entity = getEntityByID(entityID);

	// Add the properties of the given entity (and potentially its children) to the map
	getEntityProperties(entity, recursive, propertyGroupFilter, _entityProperties);
}

void Model::getEntityProperties(EntityBase* entity, bool recursive, const std::string& propertyGroupFilter, std::map<ot::UID, ot::PropertyGridCfg>& _entityProperties)
{
	if (entity != nullptr)
	{
		EntityProperties entityProps;

		for (auto property : entity->getProperties().getListOfAllProperties())
		{
			if (propertyGroupFilter.empty() || propertyGroupFilter == property->getGroup())
			{
				// We need to consider this property
				entityProps.createProperty(property->createCopy(), property->getGroup());
			}
		}

		if (entityProps.getNumberOfProperties() > 0)
		{
			ot::PropertyGridCfg cfg;
			entityProps.addToConfiguration(entity, false, cfg);
			_entityProperties[entity->getEntityID()] = cfg;
		}

		if (recursive)
		{
			EntityContainer* container = dynamic_cast<EntityContainer*>(entity);
			if (container != nullptr)
			{
				for (auto child : container->getChildrenList())
				{
					getEntityProperties(child, recursive, propertyGroupFilter, _entityProperties);
				}
			}
		}
	}
}


void Model::setShapeVisibility(std::list<ot::UID>& visibleEntityIDs, std::list<ot::UID>& hiddenEntityIDs)
{
	if (m_visualizationModelID != 0)
	{
		Application::instance()->getNotifier()->setShapeVisibility(m_visualizationModelID, visibleEntityIDs, hiddenEntityIDs);
	}
}

void Model::addTopologyEntitiesToModel(std::list<EntityBase*> _entities, const std::list<bool>& _forceVisible, bool _considerVisualization)
{
	std::map<ot::UID, EntityBase*> entityMap;
	std::map<EntityBase*, bool>forceEntityVisible;
	auto fvIterator = _forceVisible.begin();
	for (EntityBase* entity: _entities)
	{
		forceEntityVisible[entity] = *fvIterator;
		fvIterator++;
	}

	// We sort the entitylist by the length of the name. This ensures that potential parents are added before their childs are added
	_entities.sort([](EntityBase* e1, EntityBase* e2)
	{
		return e1->getName().size() < e2->getName().size();
	});

	// We need to get a list of all top level entities only
	std::list<EntityBase*> topLevelEntities = getTopLevelEntitiesByName(_entities);
	std::set<EntityBase*> topLevelEntitySet(std::begin(topLevelEntities), std::end(topLevelEntities));

	for (EntityBase* entity : _entities) {

		// We only need to add visualization containers above the top level entities if needed, since
		// all containers below the top level entities are part of the model and therefore are children of the top
		// level entities. These children will be added together with the entity below.
		
		bool addVisualizationContainer = false;

		if (topLevelEntitySet.find(entity) != topLevelEntitySet.end())
		{
			addVisualizationContainer = true;

			if (dynamic_cast<EntityContainer*>(entity) != nullptr)
			{
				addVisualizationContainer = dynamic_cast<EntityContainer*>(entity)->getCreateVisualizationItem();
			}
		}

		ot::GeometryOperations::EntityList allNewEntities;
		addEntityToModel(entity->getName(), entity, m_entityRoot, addVisualizationContainer, allNewEntities);

		// Now the parent should not be empty
		ot::UID parentID = 0;
		if (entity->getParent() != nullptr)
		{
			parentID = entity->getParent()->getEntityID();
			assert(parentID != 0);
		}
		else
		{
			assert(0); // The entity should have a parent after insertion into the model
		}

		getStateManager()->storeEntity(entity->getEntityID(), parentID, entity->getEntityStorageVersion(), ModelStateEntity::tEntityType::TOPOLOGY);
	}
	
	// Might be that the visualisation of a parent entity depends on a child entity. Thus the children have to be part of the state before the visualisation is taken care of.
	// Here we will need to loop through the top level entities only, since they will automatically add their children.
	if (_considerVisualization) {
		for (EntityBase* entity : topLevelEntities) {
			entity->addVisualizationNodes();
		}
	}


	// Here we need to ensure that the entities with the force visible flag are visible

	ot::UIDList visibleEntityID;
	for (EntityBase* entity : _entities)
	{
		if (forceEntityVisible[entity] && entity->getInitiallyHidden())
		{
			// Ensure that this entity is visible
			visibleEntityID.push_back(entity->getEntityID());
		}
	}

	if (!visibleEntityID.empty())
	{
		ot::UIDList hiddenEntityID;
		setShapeVisibility(visibleEntityID, hiddenEntityID);
	}
}

std::list<EntityBase*> Model::getTopLevelEntitiesByName(std::list<EntityBase*> entities)
{
	std::list<EntityBase*> topLevelEntities;

	while (!entities.empty())
	{
		// We assume that the list of entities is sorted by name, so the first item is a top level entity
		EntityBase* thisTopLevelEntity = entities.front();

		topLevelEntities.push_back(thisTopLevelEntity);
		entities.pop_front();

		// Now we remove all children of the current toplevel entity and store the remaining entities in the otherEntities list
		std::list<EntityBase*> otherEntities;
		for (auto item : entities)
		{
			// Check whether the item is a child of the current toplevel entity
			if (item->getName().size() > thisTopLevelEntity->getName().size())
			{
				// This item can potentially be a child
				if (item->getName().substr(0, thisTopLevelEntity->getName().size() + 1) != thisTopLevelEntity->getName() + "/")
				{
					// This item is not a child of the toplevel entity
					otherEntities.push_back(item);
				}
			}
			else
			{
				// This item cannot be a child
				otherEntities.push_back(item);
			}
		}

		entities = otherEntities; // Now we have removed all children from the list
	}

	return topLevelEntities;
}

void Model::removeParentsOfProtected(std::list<EntityBase*>& unprotectedEntities, const std::list<EntityBase*>& protectedEntities)
{
	std::set<EntityBase*> unprotectedEntitySet(unprotectedEntities.begin(), unprotectedEntities.end());
	for (auto protectedEntity: protectedEntities)
	{
		EntityBase* currentParent = protectedEntity->getParent();

		while (currentParent != nullptr)
		{
			auto unprotectedParent = unprotectedEntitySet.find(currentParent);
			if (unprotectedParent != unprotectedEntitySet.end())
			{
				unprotectedEntities.remove(*unprotectedParent);
			}
			currentParent = currentParent->getParent();
		}
	}

}

std::list<EntityBase*> Model::FindTopLevelBlockEntities(std::list<EntityBase*>& allEntitiesForDeletion)
{
	//This function sorts out the block entities and return only the top level block entities.
	// 
	// In a first step, bild a map with used entity pointers
	std::map<EntityBase*, bool> entityMap;
	for (auto entity : allEntitiesForDeletion)
	{
		entityMap[entity] = true;
	}

	std::list<EntityBase*> selectedTopLevelBlockEntities;

	for (auto entity : allEntitiesForDeletion)
	{
		const bool entityIsABlockEntity = dynamic_cast<ot::EntityBlock*>(entity) != nullptr;
		if (entityIsABlockEntity)
		{
			// Now check whether a parent of the item is part of the list as well and if this parent is also a block entity.
			// If not, add the entity to the new list of top level entities.
			bool parentFoundAndIsBlock = false;

			EntityBase* currentEntity = entity->getParent();

			while (currentEntity != nullptr)
			{
				if (entityMap.find(currentEntity) != entityMap.end())
				{
					const bool parentIsABlockEntity = dynamic_cast<ot::EntityBlock*>(currentEntity) != nullptr;
					if (parentIsABlockEntity)
					{
						parentFoundAndIsBlock = true;
						break;
					}
					else
					{
						break;
					}
				}

				currentEntity = currentEntity->getParent();
			}
		
			if (!parentFoundAndIsBlock) selectedTopLevelBlockEntities.push_back(entity);
		}
	}

	return selectedTopLevelBlockEntities;
}

std::list<EntityBase*> Model::getListOfEntitiesToConsiderForPropertyChange(const std::list<EntityBase*>& entities)
{
	// Filter out properties which shall not be considered in this comparison
// e.g. containers or children of certain other selected entities (e.g. mesh)

// First bild a map of all selected entities
	std::map<EntityBase*, bool> entityMap;
	bool anyTopologyEntitySelected = false;
	for (auto entity : entities)
	{
		entityMap[entity] = true;
		if (entity->getEntityType() == EntityBase::TOPOLOGY)
		{
			if (dynamic_cast<EntityContainer*>(entity) != nullptr)
			{
				if (dynamic_cast<EntityContainer*>(entity)->getCreateVisualizationItem())
				{
					anyTopologyEntitySelected = true;
				}
			}
			else
			{
				anyTopologyEntitySelected = true;
			}
		}
	}

	// Now build a list with all entities for the comparison
	std::list<EntityBase*> entitiesToSet;

	for (auto entity : entities)
	{
		// If any topology entity is selected, we just ignore the data entities 
		// This is relevant for 1d plot visualization where the curve entities are pointing to data entities
		// If only data enties are selected, then show their common properties
		bool isDataEntity = entity->getEntityType() == EntityBase::DATA;

		if (!isDataEntity)
		{
			if (dynamic_cast<EntityContainer*>(entity) != nullptr)
			{
				if (!dynamic_cast<EntityContainer*>(entity)->getCreateVisualizationItem())
				{
					isDataEntity = true;
				}
			}
		}

		if (!isDataEntity || !anyTopologyEntitySelected)
		{
			if (entity->considerForPropertyFilter())
			{
				// This entity is generally considered for the property filter.
				// We now need to check whether its parents are also in the list and if so, if one of them has the consider children flag set to false

				bool considerEntity = true;

				EntityBase* parent = entity->getParent();
				while (parent != nullptr)
				{
					if (entityMap.find(parent) == entityMap.end())
					{
						// This parent is not in the list of all items to compare -> stop the check here
						break;
					}

					if (!parent->considerChildrenForPropertyFilter())
					{
						considerEntity = false;
						break;
					}

					parent = parent->getParent();
				}

				if (considerEntity)
				{
					entitiesToSet.push_back(entity);
				}
			}
		}
	}

	return entitiesToSet;
}

void Model::setProperties(const std::list<EntityBase *>& _entities, EntityProperties& _valueProperties)
{
	std::list<EntityBase*> entitiesToSet = getListOfEntitiesToConsiderForPropertyChange(_entities);

	for (auto entity : entitiesToSet)
	{
		entity->getProperties().readFromProperties(_valueProperties, getRootNode());

		if (entity->getProperties().anyPropertyNeedsUpdate())
		{
			setEntityOutdated(entity);
			entity->setModified();
		}
	}
}

bool Model::entitiesNeedUpdate()
{
	return (!m_pendingEntityUpdates.empty());
}

void Model::updateEntityProperties(bool _itemsVisible)
{
	std::list<EntityBase*> entities;
	EntityProperties nonValueProperties;
	this->updateEntityProperties(_itemsVisible, std::move(entities), std::move(nonValueProperties));
}

void Model::updateEntityProperties(bool _itemsVisible, std::list<EntityBase*>&& _entitiesForNonValueProperties, EntityProperties&& _nonValueProperties)
{
	enableQueuingHttpRequests(true);

	std::map<std::string, std::list<std::pair<ot::UID, ot::UID>>> otherServicesUpdate;

	bool oldWriteQueueingState = DataBase::instance().isQueueWritingEnabled();
	DataBase::instance().setWritingQueueEnabled(true);

	bool needsWritingQueueFlush = false;

	bool anyEntityNeedsUpdate = !m_pendingEntityUpdates.empty();
	
	while (!m_pendingEntityUpdates.empty())
	{
		// Now we try to pick a paramter from the list of pending entity updates, such that the parameters are 
		// always updated first. If there is no parameter to update, just pich the first entity from the map.

		EntityBase * entity = nullptr;
		
		// Try for find a paramter
		for (auto &ent : m_pendingEntityUpdates)
		{
			if (dynamic_cast<EntityParameter *>(ent.first) != nullptr)
			{
				// We have found a parameter
				entity = ent.first;
				break;
			}
		}
		
		if (entity == nullptr)
		{
			// No parameter found, pick the first entity
			entity = m_pendingEntityUpdates.begin()->first;
		}

		updateEntity(entity);
		setEntityUpdated(entity);

		bool stored = false;

		for (const std::string& cbService : entity->getServicesForCallback(EntityBase::Callback::Properties)) {
			if (!stored) {
				// Store the entity to the database only once
				entity->storeToDataBase();
				needsWritingQueueFlush = true;
				stored = true;
			}
			otherServicesUpdate[cbService].push_back(std::pair<ot::UID, ot::UID>(entity->getEntityID(), entity->getEntityStorageVersion()));
		}

		if (dynamic_cast<EntityParameter *>(entity) != nullptr)
		{
			// We are updating a parameter. Set all dependent properties to modified
			EntityParameter* parameter = dynamic_cast<EntityParameter *>(entity);
			std::map<ot::UID, std::map<std::string, bool>> dependencyMap = parameter->getDependencies();

			for (auto &entityDependency : dependencyMap)
			{
				EntityBase* dependentEntity = getEntityByID(entityDependency.first);

				for (auto &propertyDependency : entityDependency.second)
				{
					dependentEntity->getProperties().getProperty(propertyDependency.first)->setNeedsUpdate();
				}

				dependentEntity->setModified();
				setEntityOutdated(dependentEntity);
			}
		}
	}

	if (needsWritingQueueFlush)
	{
		DataBase::instance().flushWritingQueue();
	}

	DataBase::instance().setWritingQueueEnabled(oldWriteQueueingState);

	if (otherServicesUpdate.empty())
	{
		if (anyEntityNeedsUpdate)
		{
			refreshAllViews();
			modelChangeOperationCompleted("Properties changed");
		}

		notifyNonValuePropertiesSelected(_entitiesForNonValueProperties, _nonValueProperties);

		enableQueuingHttpRequests(false);
	}
	else
	{
		enableQueuingHttpRequests(false);

		// Now run a parallel thread for performing the additional services update. Running these updates in a parallel 
		// thread ensures that the model service is not blocked and remains responsive to other services requests.
		// This thread needs to send a XXX message at the end.

		ot::UIDList entitiesForNonValueProperties;
		for (auto entity : _entitiesForNonValueProperties)
		{
			entitiesForNonValueProperties.push_back(entity->getEntityID());
		}

		std::thread workerThread(&Model::otherServicesUpdate, this, otherServicesUpdate, _itemsVisible, std::move(entitiesForNonValueProperties), std::move(_nonValueProperties));
		workerThread.detach();
	}
}

void Model::notifyNonValuePropertiesSelected(const ot::UIDList& _entityIDList, const EntityProperties& _nonValueProperties)
{
	std::list<EntityBase*> entities;
	for (ot::UID entityID : _entityIDList)
	{
		EntityBase* entity = getEntityByID(entityID);
		if (entity != nullptr)
		{
			entities.push_back(entity);
		}
	}

	this->notifyNonValuePropertiesSelected(entities, _nonValueProperties);
}

void Model::notifyNonValuePropertiesSelected(const std::list<EntityBase*>& _entitiesForNonValueProperties, const EntityProperties& _nonValueProperties)
{
	if (_nonValueProperties.isEmpty()) 
	{
		return;
	}

	auto props = _nonValueProperties.getListOfAllProperties();

	for (EntityBase* entity : _entitiesForNonValueProperties)
	{
		if (entity != nullptr)
		{
			for (auto prop : props)
			{
				entity->nonValuePropertyValueSelected(prop);
			}
		}
	}
}

void Model::otherServicesUpdate(std::map<std::string, std::list<std::pair<ot::UID, ot::UID>>> _otherServicesUpdate, bool _itemsVisible, ot::UIDList&& _entitiesForNonValueProperties, EntityProperties&& _nonValueProperties)
{
	ot::LockTypes lockFlag(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);
	ot::UILockWrapper uiLock(Application::instance()->getUiComponent(), lockFlag);

	for (const auto& serviceUpdate : _otherServicesUpdate)
	{
		if (serviceUpdate.first == Application::instance()->getServiceName()) {
			continue;
		}

		std::list<ot::UID> entityIDs, entityVersions, brepVersions;
		ot::JsonArray changedEntitiesInfos;
		ot::JsonDocument notify;
		for (const auto& entity : serviceUpdate.second) {
			ot::UID brepVersion = 0;

			EntityGeometry *geomEntity = dynamic_cast<EntityGeometry *>(getEntityByID(entity.first));
			if (geomEntity != nullptr)
			{
				brepVersion = getStateManager()->getCurrentEntityVersion(geomEntity->getBrepStorageObjectID());
			}

			entityIDs.push_back(entity.first);
			entityVersions.push_back(entity.second);
			brepVersions.push_back(brepVersion);
			auto changedEntityByID = m_entityMap.find(entity.first);
			assert(changedEntityByID != m_entityMap.end());
			ot::EntityInformation entityInfo(changedEntityByID->second);
			ot::JsonObject entityInfoSerialised;
			entityInfo.addToJsonObject(entityInfoSerialised, notify.GetAllocator());
			changedEntitiesInfos.PushBack(entityInfoSerialised, notify.GetAllocator());
		}

		notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_PropertyChanged, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_EntityInfo, changedEntitiesInfos, notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_EntityIDList, ot::JsonArray(entityIDs, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_EntityVersionList, ot::JsonArray(entityVersions, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_BrepVersionList, ot::JsonArray(brepVersions, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_MODEL_ItemsVisible, _itemsVisible, notify.GetAllocator());

		Application::instance()->getNotifier()->sendMessageToService(false, serviceUpdate.first, notify);
	}

	// Now we need to notify the model service that the update operation is completed
	refreshAllViews();
	modelChangeOperationCompleted("Properties changed");

	// If we have non value properties selected, we need to simulate a self message to perform the notification.
	// This will ensure that no other action is currently handled which could modify the selected entities and properties.
	if (!_nonValueProperties.isEmpty())
	{	
		ot::JsonDocument selfNotify;
		selfNotify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_NotifyNonValuePropertiesSelected, selfNotify.GetAllocator()), selfNotify.GetAllocator());
		selfNotify.AddMember(OT_ACTION_PARAM_MODEL_EntityIDList, ot::JsonArray(_entitiesForNonValueProperties, selfNotify.GetAllocator()), selfNotify.GetAllocator());

		ot::PropertyGridCfg selfNotifyCfg;
		_nonValueProperties.addToConfiguration(nullptr, false, selfNotifyCfg);
		selfNotify.AddMember(OT_ACTION_PARAM_Config, ot::JsonObject(selfNotifyCfg, selfNotify.GetAllocator()), selfNotify.GetAllocator());

		ot::foundation::performAction(selfNotify.toJson(), Application::instance()->getServiceURL());
	}
}

void Model::updateEntity(EntityBase *entity)
{
	// In a first step, we need to update all numerical values which might depend on parameters
	bool updatePropertiesGrid = updateNumericalValues(entity);

	// Now perform the entity specific updates
	updatePropertiesGrid |= entity->updateFromProperties();
	performSpecialUpdates(entity);

	// Now we need to update the status of the Property Updates
	entity->getProperties().checkWhetherUpdateNecessary();

	// Now check whether there are still any missing updates (other services may still take care of updating their entities
	assert(!entity->getProperties().anyPropertyNeedsUpdate());

	// If there are any changes in the properties due to the update, we need to update the property grid
	if (updatePropertiesGrid)
	{
		updatePropertyGrid();
	}
}

bool Model::updateNumericalValues(EntityBase *entity)
{
	bool needsPropertyGridUpdate = false;

	// We loop through all properties and check the ones which are marked by "#" in front

	std::list<EntityPropertiesDouble *> numericalProperties = entity->getProperties().getListOfNumericalProperties();

	for (auto property : numericalProperties)
	{
		std::string expressionPropertyName = property->getName().substr(1);
		std::string expressionPropertyGroup = property->getGroup();
		EntityPropertiesString *expressionProperty = dynamic_cast<EntityPropertiesString *>(entity->getProperties().getProperty(expressionPropertyName, expressionPropertyGroup));

		if (expressionProperty != nullptr)
		{
			if (expressionProperty->needsUpdate())
			{
				double value = 0.0;

				if (evaluateExpressionDouble(expressionProperty->getValue(), value, entity->getEntityID(), expressionProperty->getName(), expressionProperty->getGroup()))
				{
					property->setValue(value);  // This will also set the needsUpdate flag for the property if the value is different

					// Reset the error state of needed
					if (expressionProperty->getErrorState())
					{					
						needsPropertyGridUpdate = true;
						expressionProperty->setErrorState(false);
					}

					expressionProperty->resetNeedsUpdate();
				}
				else
				{
				// Error in evaluating expression 
				expressionProperty->setErrorState(true);
				needsPropertyGridUpdate = true;
				}
			}
		}
	}

	return needsPropertyGridUpdate;
}

bool Model::checkParameterName(const std::string &parameterName)
{
	if (parameterName.empty()) return false;

	// First check whether the parameter name contains any unallowed characters
	for (size_t index = 0; index < parameterName.size(); index++)
	{
		if (!isValidParameterNameCharacter(parameterName[index]))
		{
			return false;
		}
	}

	// Now check whether the parameter starts with a number
	if (parameterName[0] >= '0' && parameterName[0] <= '9')
	{
		return false;
	}

	// The name seems to be correct
	return true;
}

bool Model::isValidParameterNameCharacter(char c)
{
	if (c >= 'a' && c <= 'z') return true;
	if (c >= 'A' && c <= 'Z') return true;
	if (c >= '0' && c <= '9') return true;
	if (c == '_') return true;

	return false;
}

void Model::replaceParameterByString(EntityParameter *parameter, const std::string &value)
{
	// We need to search for all dependenices on this parameter and replace the parameter name by the string in all dependent properties.

	std::map<ot::UID, std::map<std::string, bool>> dependencyMap = parameter->getDependencies();

	for (auto &entityDependency : dependencyMap)
	{
		EntityBase *entity = getEntityByID(entityDependency.first);
		assert(entity != nullptr);

		if (entity != nullptr)
		{
			for (auto &propertyDependency : entityDependency.second)
			{
				EntityPropertiesString *expressionProperty = dynamic_cast<EntityPropertiesString *>(entity->getProperties().getProperty(propertyDependency.first));
				assert(expressionProperty != nullptr);

				if (expressionProperty != nullptr)
				{
					expressionProperty->setValue(replaceParameterInExpression(expressionProperty->getValue(), parameter->getName().substr(getParameterRootName().size() + 1), value));
					expressionProperty->resetNeedsUpdate();  // The value should not have changed

					entity->setModified();  // But we need to store the entity again
				}
			}
		}
	}
}

std::string Model::replaceParameterInExpression(std::string expression, const std::string &parameterName, const std::string &newString)
{
	if (parameterName == newString) return expression;

	size_t offset = 0;

	while (1)
	{
		size_t index = expression.find(parameterName, offset);
		if (index != std::string::npos)
		{
			bool validCatch = true;

			// We need to check the character on the left and the one on the right to ensure that they are not valid characters for parameter names
			// (otherwise the found string might just be a substring of a longer name)
			if (index > 0)
			{
				if (isValidParameterNameCharacter(expression[index - 1]))
				{
					// It seems that the current catch is just a substring -> discard
					validCatch = false;
				}
			}

			if (index+parameterName.size() < expression.size())
			{
				if (isValidParameterNameCharacter(expression[index+parameterName.size()]))
				{
					// It seems that the current catch is just a substring -> discard
					validCatch = false;
				}
			}

			if (validCatch)
			{
				// We have found an occurence of the parameter -> replace the string
				expression.replace(index, parameterName.size(), newString);
				offset += newString.size();
			}
			else
			{
				offset += parameterName.size();
			}
		}
		else
		{
			// No further occurences found
			return expression;
		}
	}

	assert(0); // Something went wrong
	return "";
}

bool Model::evaluateExpressionDouble(const std::string &expression, double &value, ot::UID entityID, const std::string &propertyName, const std::string& propertyGroup)
{
	int nParameter = static_cast<int>(m_parameterMap.size());
	te_variable *parameter = nullptr;

	if (nParameter > 0)
	{
		parameter = new te_variable[nParameter];
		int index = 0;
		for (auto &par : m_parameterMap)
		{
			parameter[index].name = par.first.c_str();
			parameter[index].address = &(par.second.first);
			parameter[index].type = 0;
			parameter[index].context = 0;

			index++;
		}
	}

	int error{ 0 };
	te_expr *expr = te_compile(expression.c_str(), parameter, nParameter, &error);

	if (expr != nullptr)
	{
		value = te_eval(expr);

		// Now update the dependencies
		std::list<std::string> parameters;
		for (struct te_varUsed *var = te_getVariablesUsed(); var != NULL; var = var->next)
		{
			parameters.push_back(var->name);
		}

		if (!parameters.empty() && dynamic_cast<EntityParameter *>(getEntityByID(entityID)) != nullptr)
		{
			// We are updating a paramter -> check for circular dependency
			if (checkCircularParameterDependency(dynamic_cast<EntityParameter *>(getEntityByID(entityID)), parameters))
			{
				// We do have a circular dependency -> error
				te_free(expr);

				if (parameter != nullptr)
				{
					delete[] parameter;
				}

				std::string message;
				message = "*** ERROR *** Circular dependency detected in expression for parameter: " + getEntityByID(entityID)->getName() + "\n\n";

				displayMessage(message);

				return false;
			}
		}

		setParameterDependency(parameters, entityID, propertyName, propertyGroup);

		te_free(expr);

		if (parameter != nullptr)
		{
			delete[] parameter;
		}

		return true; // Successful evaluation
	}

	if (parameter != nullptr)
	{
		delete[] parameter;
	}

	std::string message, indicator;
	message = "*** ERROR *** Invalid expression : " + expression + "\n";
	indicator.resize(error + 34, ' ');
	message += indicator + "^\n\n";

	displayMessage(message);

	return false; // Error in evaluating the expression
}

bool Model::checkCircularParameterDependency(EntityParameter *parameter, std::list<std::string> &dependingOnParameters)
{
	// We need to check whether any of the paramters on which we are depending depends on us, too

	for (auto &dependingOnParameter : dependingOnParameters)
	{
		EntityParameter *checkPar = dynamic_cast<EntityParameter *>(findEntityFromName(getParameterRootName() + "/" + dependingOnParameter));
		assert(checkPar != nullptr);

		if (checkPar == parameter)
		{
			// The parameter is depending on itself
			return true;
		}
		
		if (checkPar != nullptr)
		{
			if (checkWhetherParameterDependsOnGivenParameter(parameter, checkPar->getEntityID()))
			{
				return true; // We have a circular dependency
			}
		}
	}

	return false; // We did not find a circular dependency
}

bool Model::checkWhetherParameterDependsOnGivenParameter(EntityParameter *parameter, ot::UID dependingEntityID)
{
	std::map<ot::UID, std::map<std::string, bool>> dependencyMap = parameter->getDependencies();

	// First check whether the parameter is directly depending on the given entityID
	
	if (dependencyMap.count(dependingEntityID) > 0)
	{
		return true;  // This parameter is depending on the given entity
	}

	// Now check whether there are any other parameters on which we are depending. If so, check their dependency
	for (auto &dependingOnEntity : dependencyMap)
	{
		EntityParameter *dependingOnParameter = dynamic_cast<EntityParameter *>(getEntityByID(dependingOnEntity.first));

		if (dependingOnParameter != nullptr)
		{
			// We are depending on a parameter
			if (checkWhetherParameterDependsOnGivenParameter(dependingOnParameter, dependingEntityID))
			{
				// We are indirectly depending on the given entity
				return true;
			}
		}
	}

	// We are not depending on the given entity
	return false; 
}

void Model::performSpecialUpdates(EntityBase *entity)
{
	if (dynamic_cast<EntityMeshTet*>(entity) != nullptr)
	{
		performEntityMeshUpdate(dynamic_cast<EntityMeshTet*>(entity));
		return;
	}
	
	if (dynamic_cast<EntityMeshCartesian*>(entity) != nullptr)
	{
		performEntityMeshUpdate(dynamic_cast<EntityMeshCartesian*>(entity));
		return;
	}
	
	if (dynamic_cast<EntityFaceAnnotation*>(entity) != nullptr)
	{
		updateAnnotationGeometry(dynamic_cast<EntityFaceAnnotation*>(entity));
		return;
	}

	if (dynamic_cast<EntityLumpedFDTDPort*>(entity) != nullptr)
	{
		updateLumpedFDTDPort(dynamic_cast<EntityLumpedFDTDPort*>(entity));
		return;
	}

	if (dynamic_cast<EntityMicrostripPort*>(entity) != nullptr)
	{
		updateMicrostripPort(dynamic_cast<EntityMicrostripPort*>(entity));
		return;
	}

	if (dynamic_cast<EntityParameter*>(entity) != nullptr)
	{
		setParameter(entity->getName(), dynamic_cast<EntityParameter*>(entity)->getNumericValue(), dynamic_cast<EntityParameter*>(entity));
		return;
	}

	if (dynamic_cast<EntityCoordinateSystem*>(entity) != nullptr)
	{
		updateCoordinateSystem(dynamic_cast<EntityCoordinateSystem*>(entity));
		return;
	}

	if (dynamic_cast<EntityBlockCircuitTerminal*>(entity) != nullptr)
	{
		Application::instance()->getBlockHandler().notifySubcircuitsAboutTerminalChange(entity->getName());
		return;
	}
} 

void Model::performEntityMeshUpdate(EntityMeshTet *entity)
{
	entity->setMeshValid(false);
	bool updatePropertiesGrid = false;

	// Check whether the bounding sphere mode has changed
	EntityPropertiesSelection *boundingSphereMode = dynamic_cast<EntityPropertiesSelection*>(entity->getProperties().getProperty("Bounding sphere mode"));
	if (boundingSphereMode != nullptr)
	{
		if (boundingSphereMode->needsUpdate())
		{
			EntityPropertiesDouble *boundingSphereRadiusProperty = dynamic_cast<EntityPropertiesDouble*>(entity->getProperties().getProperty("Bounding sphere radius"));
			assert(boundingSphereRadiusProperty != nullptr);

			std::list<EntityGeometry *> geometryEntities;
			getAllGeometryEntities(geometryEntities);

			BoundingBox boundingBox = ot::GeometryOperations::getBoundingBox(geometryEntities);

			if (boundingBox.getDiagonal() == 0.0)
			{
				boundingSphereRadiusProperty->setValue(0.0);
			}
			else
			{
				if (boundingSphereMode->getValue() == "Relative")
				{
					// We have changed from absoute to relative values
					boundingSphereRadiusProperty->setValue(2.0 * boundingSphereRadiusProperty->getValue() / boundingBox.getDiagonal());
				}
				else
				{
					// We have changed from relative to absolute values
					boundingSphereRadiusProperty->setValue(0.5 * boundingSphereRadiusProperty->getValue() * boundingBox.getDiagonal());
				}
			}
			updatePropertiesGrid = true;
		}
	}

	updatePropertiesGrid |= entity->updatePropertyVisibilities();

	entity->getProperties().forceResetUpdateForAllProperties();

	if (updatePropertiesGrid)
	{
		updatePropertyGrid();
	}
}

void Model::performEntityMeshUpdate(EntityMeshCartesian *entity)
{
	entity->setMeshValid(false);
	bool updatePropertiesGrid = false;

	updatePropertiesGrid |= entity->updatePropertyVisibilities();

	entity->getProperties().forceResetUpdateForAllProperties();

	if (updatePropertiesGrid)
	{
		updatePropertyGrid();
	}
}

void Model::addAllEntitiesToList(EntityBase *root, std::list<EntityBase *> &allEntities)
{
	if (dynamic_cast<EntityContainer *>(root) == nullptr)
	{
		allEntities.push_back(root);
		return;
	}

	// Here we have an item which is inherited from a container. Since we want to ignore pure entity container items only, we  
	// check the type and add the item to the list if not an EntityContainer

	if (root->getClassName() != "EntityContainer")
	{
		allEntities.push_back(root);
	}

	EntityContainer *container = dynamic_cast<EntityContainer *>(root);

	if (container != nullptr)
	{
		for (auto child : container->getChildrenList())
		{
			addAllEntitiesToList(child, allEntities);
		}
	}
}

void Model::addGeometryEntitiesToList(EntityBase *root, std::list<EntityGeometry *> &geometryEntities)
{
	if (dynamic_cast<EntityGeometry *>(root) != nullptr)
	{
		geometryEntities.push_back(dynamic_cast<EntityGeometry *>(root));
		return;
	}

	if (root->getClassName() != "EntityGeometry")
	{
		EntityContainer *container = dynamic_cast<EntityContainer *>(root);

		if (container != nullptr)
		{
			for (auto child : container->getChildrenList())
			{
				addGeometryEntitiesToList(child, geometryEntities);
			}
		}
	}
}

void Model::getAllGeometryEntities(std::list<EntityGeometry *> &geometryEntities)
{
	geometryEntities.clear();

	EntityBase *entityGeometryRoot = findEntityFromName(getGeometryRootName());
	assert(entityGeometryRoot != nullptr);

	addGeometryEntitiesToList(entityGeometryRoot, geometryEntities);
}

void Model::getAllEntities(std::list<EntityBase *> &allEntities)
{
	allEntities.clear();
	addAllEntitiesToList(m_entityRoot, allEntities);
}

void Model::displayMessage(const std::string &message)
{
	Application::instance()->getNotifier()->displayMessage(message);
}

void Model::reportError(const std::string &message)
{
	Application::instance()->getNotifier()->reportError(message);
}

void Model::reportWarning(const std::string &message)
{
	Application::instance()->getNotifier()->reportWarning(message);
}

void Model::reportInformation(const std::string &message)
{
	Application::instance()->getNotifier()->reportInformation(message);
}

void Model::handleShowSelectedShapeInformation()
{
	std::list<EntityBase *> selectedEntities;
	for (ot::UID entityID : Application::instance()->getSelectionHandler().getSelectedEntityIDs())
	{
		selectedEntities.push_back(m_entityMap[entityID]);
	}

	// We need to ensure that we have all necessary geometry information loaded (prefetching)
	std::list<ot::UID> prefetchIds;

	for (auto entity : selectedEntities)
	{
		if (dynamic_cast<EntityGeometry*>(entity))
		{
			EntityGeometry *geometry = dynamic_cast<EntityGeometry*>(entity);
			geometry->addPrefetchingRequirementsForBrep(prefetchIds);
		}
	}

	prefetchDocumentsFromStorage(prefetchIds);

	// Now extract the geometry information
	bool boxSet = false;
	double xmin = 0.0, xmax = 0.0, ymin = 0.0, ymax = 0.0, zmin = 0.0, zmax = 0.0;

	size_t numberTets = 0;
	size_t numberTriangles = 0;

	std::string meshElementsWithoutTriangles;
	std::string meshElementsWithoutTets;

	std::list<double> faceCurvatureRadius;

	std::list<EntityGeometry *> geometryEntities;

	std::string additionalInformation("");

	for (auto entity : selectedEntities)
	{
		double lxmin = 0.0, lxmax = 0.0, lymin = 0.0, lymax = 0.0, lzmin = 0.0, lzmax = 0.0;

		if (entity->getEntityBox(lxmin, lxmax, lymin, lymax, lzmin, lzmax))
		{
			if (!boxSet)
			{
				boxSet = true;

				xmin = lxmin;
				xmax = lxmax;
				ymin = lymin;
				ymax = lymax;
				zmin = lzmin;
				zmax = lzmax;
			}
			else
			{
				xmin = std::min(xmin, lxmin);
				xmax = std::max(xmax, lxmax);
				ymin = std::min(ymin, lymin);
				ymax = std::max(ymax, lymax);
				zmin = std::min(zmin, lzmin);
				zmax = std::max(zmax, lzmax);
			}
		}

		if (dynamic_cast<EntityMeshTetItem*>(entity))
		{
			EntityMeshTetItem *meshItem = dynamic_cast<EntityMeshTetItem*>(entity);

			numberTets += meshItem->getNumberTets();
			numberTriangles += meshItem->getNumberTriangles();

			if (meshItem->getNumberTets() == 0)
			{
				meshElementsWithoutTets += "   " + entity->getName() + "\n";
			}

			if (meshItem->getNumberFaces() == 0)
			{
				meshElementsWithoutTriangles += "   " + entity->getName() + "\n";
			}
		}

		if (dynamic_cast<EntityGeometry*>(entity))
		{
			EntityGeometry *geometry = dynamic_cast<EntityGeometry*>(entity);
			getFaceCurvatureRadius(&(geometry->getBrep()), faceCurvatureRadius);

			// Add the entity to the list for determining the number of triangles
			geometryEntities.push_back(geometry);
		}
	
		EntityMetadataSeries* series =	dynamic_cast<EntityMetadataSeries*>(entity);
		
		if (series != nullptr)
		{
			const MetadataSeries& seriesMetadata = series->getSeries();
			
			ot::JsonDocument document;
			seriesMetadata.addToJsonObject(document, document.GetAllocator());
			
			additionalInformation += ot::json::toPrettyString(document);
		}

	}
	
	std::string message;
	message = "____________________________________________________________\n\n";
	message += "Selected object information: \n\n";
	message += "  Number of selected objects: " + std::to_string(selectedEntities.size()) + "\n\n";

	// Now check whether one parameter is selected
	for (auto entity : selectedEntities)
	{
		EntityParameter *parameter = dynamic_cast<EntityParameter *>(entity);
		if (parameter != nullptr)
		{
			message += "  Dependencies on parameter \"" + parameter->getName().substr(getParameterRootName().size() + 1) + "\":\n";

			std::map<ot::UID, std::map<std::string, bool>> dependencyMap = parameter->getDependencies();

			if (dependencyMap.empty())
			{
				message += "    none\n";
			}
			else
			{
				for (auto &entityDependency : dependencyMap)
				{
					message += "    " + getEntityByID(entityDependency.first)->getName() + "\n";

					for (auto &propertyDependency : entityDependency.second)
					{
						message += "      " + propertyDependency.first + "\n";
					}
				}
			}

			message += "\n";
		}
	}

	if (!additionalInformation.empty())
	{
		message += additionalInformation;
	}

	if (boxSet)
	{
		message += "  X-min/max: " + std::to_string(xmin) + " - " + std::to_string(xmax) + "     Delta X: " + std::to_string(xmax-xmin) + "\n";
		message += "  Y-min/max: " + std::to_string(ymin) + " - " + std::to_string(ymax) + "     Delta Y: " + std::to_string(ymax-ymin) + "\n";
		message += "  Z-min/max: " + std::to_string(zmin) + " - " + std::to_string(zmax) + "     Delta Z: " + std::to_string(zmax-zmin) + "\n\n";

		double diag = sqrt( (xmax - xmin) * (xmax - xmin) + (ymax - ymin) * (ymax - ymin) + (zmax - zmin) * (zmax - zmin));

		message += "  Diagonal: " + std::to_string(diag) + "\n\n";
	}

	size_t numberVisualizationTriangles = getNumberOfVisualizationTriangles(geometryEntities);

	if (numberVisualizationTriangles > 0)
	{
		message += "  Number of visualization triangles: " + std::to_string(numberVisualizationTriangles) + "\n\n";
	}

	if (numberTriangles > 0 || numberTets > 0)
	{
		message += "  Number of triangles: " + std::to_string(numberTriangles) + "\n";
		message += "  Number of tetrahedrons: " + std::to_string(numberTets) + "\n\n";

		if (meshElementsWithoutTriangles != "")
		{
			message += "  Mesh objects without triangles: \n" + meshElementsWithoutTriangles + "\n";
		}

		if (meshElementsWithoutTets != "")
		{
			message += "  Mesh objects without tetrahedrons: \n" + meshElementsWithoutTets + "\n";
		}
	}

	if (!faceCurvatureRadius.empty())
	{
		std::vector<std::pair<std::pair<double, double>, int>> curvatureHistogram = ot::GeometryOperations::getCurvatureRadiusHistogram(faceCurvatureRadius, 20);

		message += "  Curvature radius:\n";

		for (int i = 0; i < curvatureHistogram.size(); i++)
		{
			std::pair<std::pair<double, double>, int> item = curvatureHistogram[i];
			std::string line;
			line = "    [" + std::to_string(item.first.first) + ", " + std::to_string(item.first.second) + "]  :  " + std::to_string(item.second) + "\n";
			message += line;
		}
	}

	message += "\n";

	displayMessage(message);
}

size_t Model::getNumberOfVisualizationTriangles(std::list<EntityGeometry *> geometryEntities)
{
	if (geometryEntities.empty()) return 0;

	DataStorageAPI::DocumentAccessBase docBase("Projects", DataBase::instance().getCollectionName());
	DataStorageAPI::QueryBuilder queryBuilder;

	std::vector<std::string> columnNames;
	columnNames.push_back("NumberOfTriangles");

	auto query = bsoncxx::builder::basic::document{};
	auto queryArray = bsoncxx::builder::basic::array();

	for (auto entity : geometryEntities)
	{
		unsigned long long entityID = entity->getFacetsStorageObjectID();
		unsigned long long entityVersion = m_stateManager->getCurrentEntityVersion(entityID);

		assert(entityVersion != 1); // This is for testing whether still some old version convention is being used somewhere

		auto builder = bsoncxx::builder::basic::document{};
		builder.append(bsoncxx::builder::basic::kvp("EntityID", DataStorageAPI::BsonValuesHelper::getInt64BsonValue(entityID)));
		builder.append(bsoncxx::builder::basic::kvp("Version", DataStorageAPI::BsonValuesHelper::getInt64BsonValue(entityVersion)));

		queryArray.append(builder);
	}

	auto queryBuilderDoc = bsoncxx::builder::basic::document{};
	queryBuilderDoc.append(kvp("$or", queryArray));

	BsonViewOrValue filterQuery = queryBuilderDoc.extract();
	auto projectionQuery = queryBuilder.GenerateSelectQuery(columnNames, false);

	auto results = docBase.GetAllDocument(std::move(filterQuery), std::move(projectionQuery), 0);

	// Now results is an array with all documents found

	size_t numberTriangles = 0;

	for (auto result : results)
	{
		try
		{
			numberTriangles += result["NumberOfTriangles"].get_int64().value;
		}
		catch (std::exception)
		{
			return 0; // At least one document does not have a triangle count assigned
		}
	}

	return numberTriangles;
}

void Model::getFaceCurvatureRadius(const TopoDS_Shape *shape, std::list<double> &faceCurvatureRadius)
{
	// Loop through all faces of the entity and store the maximum curvatures in the list

	TopExp_Explorer exp;

	for (exp.Init(*shape, TopAbs_FACE); exp.More(); exp.Next())
	{
		TopoDS_Face aFace = TopoDS::Face(exp.Current());
		double maxCurvature = ot::GeometryOperations::getMaximumFaceCurvature(aFace);

		if (maxCurvature > 0.0) faceCurvatureRadius.push_back(1.0 / maxCurvature);
	}
}

void Model::entitiesSelected(const std::string &selectionAction, const std::string &selectionInfo, std::map<std::string, std::string> &options)
{
	ot::JsonDocument doc;

	// Parse the document with the json string we have "received"
	doc.Parse(selectionInfo.c_str());

	// Check if the document is an object
	assert(doc.IsObject()); // Doc is not an object

	if (selectionAction == "PORT")
	{
		rapidjson::Value modelID = doc["modelID"].GetArray();
		ot::ConstJsonArray faceName = ot::json::getArray(doc, "faceName");

		std::list<EntityFaceAnnotationData> annotations;

		for (unsigned int i = 0; i < modelID.Size(); i++)
		{
			EntityFaceAnnotationData annotation;
			ot::UID entityID = modelID[i].GetUint64();
			std::string fname = faceName[i].GetString();

			EntityBase *entity = getEntityByID(entityID);
			assert(entity != nullptr);

			if (entity != nullptr)
			{
				annotation.setData(entity->getName(), entityID, fname);
				annotations.push_back(annotation);
			}
		}

		double substrateHeight = 0.;
		if (options.count("MicrostripStep"))
		{
			if (modelID.Empty()) return;
			auto request = [&]() {
				const bool ground = options["MicrostripStep"] == "Ground";
				Application::instance()->getNotifier()->enterEntitySelectionMode(m_visualizationModelID,
					"FACE", false, "", "PORT", ground ?
					"define the ground plane (metal surface or corresponding substrate face)" :
					"define the end of the signal conductor", options);
			};
			auto read = [&](EntityFaceAnnotationData& pick) {
				auto* geometry = dynamic_cast<EntityGeometry*>(getEntityByID(pick.getModelID()));
				if (!geometry) throw std::invalid_argument("Select a geometry face.");
				auto name = pick.getFaceName();
				pick.setData(geometry->getName(), geometry->getEntityID(), name);
				return MicrostripRegion::readFace(*geometry->getFacets(), name);
			};
			try
			{
				substrateHeight = MicrostripSelection::accept(options, annotations, read);
				if (substrateHeight == 0.)
				{
					request();
					return;
				}
			}
			catch (const std::exception& error)
			{
				displayMessage(std::string("Microstrip port: ") + error.what() + "\n");
				request();
				return;
			}
		}
		if (!annotations.empty())
		{
			int valueR = std::stoi(options["colorR"].c_str());
			int valueG = std::stoi(options["colorG"].c_str());
			int valueB = std::stoi(options["colorB"].c_str());

			createFaceAnnotation(annotations, valueR / 255.0, valueG / 255.0, valueB / 255.0, options["BaseName"], options["EntityType"], substrateHeight);
			modelChangeOperationCompleted(options["ModelStateName"]);
		}
	}
	else
	{
		assert(0); // Unknown type
	}
}

void Model::createFaceAnnotation(const std::list<EntityFaceAnnotationData> &annotations, double r, double g, double b, const std::string &baseName, std::string entityType, double substrateHeight)
{		
	std::string annotationName;
	std::map<std::string, ot::UID> entityNameToIDMap = getEntityNameToIDMap();

	int count = 1;
	do
	{
		annotationName = baseName + std::to_string(count);
		count++;

	} while (entityNameToIDMap[annotationName]);

	
	if (entityType.empty()) entityType = "EntityFaceAnnotation";
	EntityFaceAnnotation *annotationEntity = dynamic_cast<EntityFaceAnnotation *>(EntityFactory::instance().create(entityType));
	if (annotationEntity == nullptr)
	{
		assert(0);
		OT_LOG_E("Entity type " + entityType +" is not a sub-class of EntityFaceAnnotation");
		return;
	}

	annotationEntity->setName(annotationName);
	annotationEntity->setColor(r, g, b);
	annotationEntity->setTreeItemEditable(true);
	if (substrateHeight > 0.)
	{
		auto& props = annotationEntity->getProperties();
		EntityPropertiesBoolean::createProperty("Port Geometry", MicrostripRegion::automatic, true, "Microstrip", props)
			->setToolTip("Use ten substrate heights to either side and above the strip. Location 1 is the signal end, location 2 the ground plane.");
		for (auto name : MicrostripRegion::extensions)
			EntityPropertiesDouble::createProperty("Port Geometry", name, 10. * substrateHeight, "Microstrip", props)
				->setToolTip("Clearance in project length units when automatic sizing is off.");
	}

	for (auto annotation : annotations)
	{
		annotationEntity->addFacePick(annotation);
	}

	ot::GeometryOperations::EntityList allNewEntities;
	addEntityToModel(annotationEntity->getName(), annotationEntity, m_entityRoot, true, allNewEntities);

	updateAnnotationGeometry(annotationEntity);

	Application::instance()->getNotifier()->selectObject(m_visualizationModelID, annotationEntity->getEntityID());
}

void Model::updateAnnotationGeometry(EntityFaceAnnotation *annotationEntity)
{
	annotationEntity->renewFacets();
	auto& props = annotationEntity->getProperties();
	if (props.getProperty(MicrostripRegion::automatic))
	{
		try
		{
			auto read = [&](const std::string& suffix) {
				auto* body = dynamic_cast<EntityPropertiesString*>(props.getProperty("Reference entity " + suffix));
				auto* name = dynamic_cast<EntityPropertiesString*>(props.getProperty("Face name " + suffix));
				if (!body || !name) throw std::invalid_argument("Missing face reference.");
				auto* geometry = dynamic_cast<EntityGeometry*>(getEntityByID(getEntityNameToIDMap().at(body->getValue())));
				if (!geometry) throw std::invalid_argument("Missing geometry.");
				return MicrostripRegion::readFace(*geometry->getFacets(), name->getValue());
			};
			const auto rectangle = MicrostripRegion::rectangle(read("(1)"), read("(2)"), props);
			MicrostripRegion::facets(rectangle, *annotationEntity->getFacets());
			const auto& lo = rectangle.low;
			const auto& hi = rectangle.high;
			annotationEntity->getBoundingBox().extend(lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
		}
		catch (const std::exception& error)
		{
			displayMessage(annotationEntity->getName() + ": " + error.what() + "\n");
		}
		if (annotationEntity->getFacets()->getNodeVector().empty()) annotationEntity->clearText();
		else annotationEntity->postGeometryUpdates();
		annotationEntity->storeUpdatedFacets();
		return;
	}

	EntityPropertiesInteger *faceCount = dynamic_cast<EntityPropertiesInteger*>(annotationEntity->getProperties().getProperty("Number of faces"));
	assert(faceCount != nullptr);

	for (int faceIndex = 1; faceIndex <= faceCount->getValue(); faceIndex++)
	{
		std::string index = "(" + std::to_string(faceIndex) + ")";

		// Now create a new visualization node (it may contain no nodes / triangles / edges if anything is invalid)

		EntityPropertiesString *geometryName = dynamic_cast<EntityPropertiesString*>(annotationEntity->getProperties().getProperty("Reference entity " + index));
		assert(geometryName != nullptr);

		ot::UID modelEntityID = getEntityNameToIDMap()[geometryName->getValue()];

		EntityGeometry *geometryEntity = dynamic_cast<EntityGeometry *> (getEntityByID(modelEntityID));

		if (geometryEntity != nullptr)
		{
			// Now find the face in the geometry for the stored position
			std::list<TopoDS_Shape> faces;
			findFacesAtIndexFromShape(annotationEntity, faces, faceIndex, geometryEntity->getBrepEntity());

			if (!faces.empty())
			{
				BRep_Builder builder;
				TopoDS_Compound compound;
				builder.MakeCompound(compound);

				double deflection = DBL_MAX;

				for (auto face : faces)
				{
					// Now determine its bounding box 
					Bnd_Box Box;

					BRepBndLib::Add(face, Box);
					double xmin = 0.0, ymin = 0.0, zmin = 0.0, xmax = 0.0, ymax = 0.0, zmax = 0.0;
					Box.Get(xmin, ymin, zmin, xmax, ymax, zmax);

					annotationEntity->getBoundingBox().extend(xmin, xmax, ymin, ymax, zmin, zmax);

					// Now facet the geometry and store the visualization item

					std::list<EntityBase*> entity;
					entity.push_back(geometryEntity);

					double currentDeflection = calculateDeflectionFromListOfEntities(entity);
					deflection = std::min(deflection, currentDeflection);

					if (!face.IsNull()) {
						builder.Add(compound, face);
					}
				}

				std::string errors;
				ot::GeometryOperations::facetEntity(compound, nullptr, deflection, annotationEntity->getFacets()->getNodeVector(), annotationEntity->getFacets()->getTriangleList(), annotationEntity->getFacets()->getEdgeList(), annotationEntity->getFacets()->getFaceNameMap(), errors);
			}
		}
	}

	annotationEntity->postGeometryUpdates();
	annotationEntity->storeUpdatedFacets();
}

void Model::updateLumpedFDTDPort(EntityLumpedFDTDPort* portEntity)
{
	TopoDS_Shape portShape = portEntity->createShape();

	portEntity->setBrep(portShape);
	portEntity->facetEntity(false);
	portEntity->storeToDataBase();

	portEntity->addVisualizationNodes();
}

void Model::updateMicrostripPort(EntityMicrostripPort* portEntity)
{
	TopoDS_Shape portShape = portEntity->createShape();

	portEntity->setBrep(portShape);
	portEntity->facetEntity(false);
	portEntity->storeToDataBase();

	portEntity->addVisualizationNodes();
}

void Model::updateCoordinateSystem(EntityCoordinateSystem* csEntity)
{
	csEntity->getProperties().forceResetUpdateForAllProperties();
	csEntity->updateVisualizationItem();
}

void Model::findFacesAtIndexFromShape(EntityFaceAnnotation *annotationEntity, std::list<TopoDS_Shape> &facesList, int faceIndex, EntityBrep* brep)
{
	std::string index = "(" + std::to_string(faceIndex) + ")";

	EntityPropertiesString* faceName = dynamic_cast<EntityPropertiesString*>(annotationEntity->getProperties().getProperty("Face name " + index));

	TopExp_Explorer exp;
	for (exp.Init(brep->getBrep(), TopAbs_FACE); exp.More(); exp.Next())
	{
		TopoDS_Face aFace = TopoDS::Face(exp.Current());

		if (brep->getFaceName(aFace) == faceName->getValue())
		{
			facesList.push_back(exp.Current());
		}
	}
}

std::string Model::findMostRecentModelInStorage()
{
	std::map<std::string, bsoncxx::types::value> filterPairs;
	std::vector<std::string> columnNames;

	bsoncxx::types::b_utf8 bschemaType{ "Model" };
	bsoncxx::types::value schemaTypeVal(bschemaType);
	
	filterPairs.insert(std::pair<std::string, bsoncxx::types::value>("SchemaType", schemaTypeVal));

	columnNames.push_back("Version");
	
	auto doc = bsoncxx::builder::basic::document{};
	if (!DataBase::instance().getAllDocumentsFromFilter(filterPairs, columnNames, doc))
	{
		return "";
	}

	auto docView = doc.view();
	bsoncxx::document::element ele = docView["Found"];

	long long maxVersion = 0;
	std::string objectID;

	if (ele && ele.type() == bsoncxx::type::k_array)
	{
		bsoncxx::array::view subarray{ ele.get_array().value };

		for (bsoncxx::array::element msg : subarray)
		{
			bsoncxx::document::view subdoc{ msg.get_document() };

			long long version = DataBase::getIntFromView(subdoc, "Version");

			if (version > maxVersion)
			{
				maxVersion = version;
				objectID   = subdoc["_id"].get_oid().value.to_string();
			}
		}
	}

	return objectID;
}

bool Model::GetDocumentFromEntityID(ot::UID entityID, bsoncxx::builder::basic::document &doc)
{
	ot::UID version = getStateManager()->getCurrentEntityVersion(entityID);

	return DataBase::instance().getDocumentFromEntityIDandVersion(entityID, version, doc);
}

EntityBase *Model::readEntityFromEntityIDandVersion(EntityBase *parent, ot::UID entityID, ot::UID version, std::map<ot::UID, EntityBase *> &entityMap)
{
	auto doc = bsoncxx::builder::basic::document{};

	if (!DataBase::instance().getDocumentFromEntityIDandVersion(entityID, version, doc))
	{
		return nullptr;
	}

	auto doc_view = doc.view()["Found"].get_document().view();

	std::string entityType = doc_view["SchemaType"].get_utf8().value.data();

	EntityBase *entity = EntityFactory::instance().create(entityType);
	if (entity != nullptr)
	{
		entity->restoreFromDataBase(parent, this, getStateManager(), doc_view, entityMap);
	}

	return entity;
}

EntityBase *Model::readEntityFromEntityID(EntityBase *parent, ot::UID entityID, std::map<ot::UID, EntityBase *> &entityMap)
{
	ot::UID version = getStateManager()->getCurrentEntityVersion(entityID);

	return readEntityFromEntityIDandVersion(parent, entityID, version, entityMap);
}

void Model::projectOpen(const std::string& _customVersion)
{
	m_serviceState.setState(ot::ModelServiceState::OpeningProject);

	// First, clear the current content of the model
	clearAll();

	// Ensure that the database collection has a proper index
	try
	{
		DataBase::instance().createIndexIfNecessary();
	}
	catch (...)
	{
	}

	// Now we need to check whether the database is at the right schema and if not, we upgrade the database
	getStateManager()->checkAndUpgradeDataBaseSchema();

	// Load the model state for the latest version
	if (!getStateManager()->openProject(_customVersion))
	{
		// The model state could not be loaded -> the project is new
		resetToNew();

		// Get information about the active coordinate system
		determineActiveCoordinateSystem();

		modelChangeOperationCompleted("");

		// We still try to load the default settings template
		//TemplateDefaultManager::getTemplateDefaultManager()->loadDefaultTemplate();  // Already included in resetToNew();

		// Now setup the UI
		auto ui = Application::instance()->getUiComponent();
		if (ui)
		{
			enableQueuingHttpRequests(true);

			setupUIControls(ui);
			updateVersionGraph();

			enableQueuingHttpRequests(false);
		}

		
		m_serviceState.setProjectIsOpen(true);
		m_serviceState.setState(ot::ModelServiceState::Running);
		return;
	}

	// Make sure that we do not have any unreferenced entities in the data base (e.g. left overy from a previously failed operation)
	getStateManager()->removeDanglingModelEntities();

	// Now get the model content from the storage. The model entity always has entity id 0. The model state manager has already 
	// read the current version of the model

	auto doc = bsoncxx::builder::basic::document{};
	
	if (!GetDocumentFromEntityID(0, doc))
	{
		OT_LOG_E("Failed to read most recent mode from storage. Resetting project to new...");
		displayMessage("ERROR: Unable to read most recent model from storage: " + m_projectName + "\n");
		resetToNew();
		modelChangeOperationCompleted("");

		// We still try to load the default settings template
		//TemplateDefaultManager::getTemplateDefaultManager()->loadDefaultTemplate();  // Already included in resetToNew()

		// Now setup the UI
		auto ui = Application::instance()->getUiComponent();
		if (ui)
		{
			enableQueuingHttpRequests(true);

			setupUIControls(ui);
			updateVersionGraph();

			enableQueuingHttpRequests(false);
		}

		m_serviceState.setProjectIsOpen(true);
		m_serviceState.setState(ot::ModelServiceState::Running);
		return;
	}

	auto doc_view = doc.view()["Found"].get_document().view();

	ot::UID schemaVersion = (ot::UID) DataBase::getIntFromView(doc_view, "SchemaVersion_Model");
	assert(schemaVersion == 2);

	long long entityRootId = doc_view["entityRoot"].get_int64();

	setModelStorageVersion((ot::UID) DataBase::getIntFromView(doc_view, "Version"));

	// Now we read the default template information
	TemplateDefaultManager::getTemplateDefaultManager()->loadDefaultTemplate();

	// Now setup the UI
	auto ui = Application::instance()->getUiComponent();
	if (ui && !m_uiCreated)
	{
		enableQueuingHttpRequests(true);
		
		setupUIControls(ui);

		enableQueuingHttpRequests(false);
	}

	updateVersionGraph();
	
	// Prefetch the topology entries which need to be read in order to build the model
	std::list<ot::UID> prefetchIds;
	getStateManager()->getListOfTopologyEntities(prefetchIds);

	prefetchDocumentsFromStorage(prefetchIds);

	// Now read the root entity (this will implicitly also recursively load all other subentities as well
	if (entityRootId != -1)
	{
		m_entityRoot = dynamic_cast<EntityContainer*>(readEntityFromEntityID(nullptr, entityRootId, m_entityMap));
	}
	
	// Process all entities and store the parameter values
	BlockHandler& blockHandler = Application::instance()->getBlockHandler();

	for (auto &entity : m_entityMap)
	{
		EntityParameter *parameter = dynamic_cast<EntityParameter *>(entity.second);
		if (parameter != nullptr)
		{
			setParameter(parameter->getName(), parameter->getNumericValue(), parameter);
		}
		
		blockHandler.processEntity(entity.second);
	}

	// Get information about the active coordinate system
	determineActiveCoordinateSystem();

	// Reset the modified flag
	resetModified();

	// reset the model data changed flag
	m_anyDataChangeSinceLastWrite = false;

	// update the undo information
	updateUndoRedoStatus();

	m_serviceState.setProjectIsOpen(true);
	m_serviceState.setState(ot::ModelServiceState::Running);
}

void Model::updateVersionGraph()
{
	if (Application::instance()->isUiConnected() && !m_versionGraphCreated && m_visualizationModelID != 0)
	{
		enableQueuingHttpRequests(true);

		const ot::VersionGraphCfg& versionGraph = getStateManager()->getVersionGraph();
		sendVersionGraphToUI(versionGraph, getStateManager()->getModelStateVersion(), getStateManager()->getActiveBranch());

		enableQueuingHttpRequests(false);
	}
}

void Model::storeAllEntitiesToDataBase()
{
	// Recursively store the entities
	if (m_entityRoot != nullptr)
	{
		m_entityRoot->storeToDataBase();
	}
}


void Model::projectSave(const std::string &comment, bool silentlyCreateBranch)
{
	if (m_entityRoot != nullptr)
	{
		if (m_entityRoot->getModified()) setModified();
	}

	if (!getModified())
	{
		return;
	}

	// Enable write caching to database
	DataBase::instance().setWritingQueueEnabled(false);
	DataBase::instance().setWritingQueueEnabled(true);

	// Serialize the model content to the data base

	// First make sure that all entities are updated from their properties
	updateEntityProperties(true);

	// First recursively store the entities
	if (m_entityRoot != nullptr)
	{
		m_entityRoot->storeToDataBase();
	}

	// Now we store the specific information about the model itself

	if (m_anyDataChangeSinceLastWrite)
	{
		bool newModel = (getModelStorageVersion() == 0);
		assert(newModel); // We should have a single model entry only

		setModelStorageVersion(createEntityUID());

		if (newModel)
		{
			// This is the first time that we store the model
			getStateManager()->addNewEntity(0, 0, getModelStorageVersion(), ModelStateEntity::tEntityType::TOPOLOGY);
		}
		else
		{
			// The model has already been stored, so we need to update the version only
			getStateManager()->modifyEntityVersion(0, getModelStorageVersion());
		}

		auto doc = bsoncxx::builder::basic::document{};

		doc.append(bsoncxx::builder::basic::kvp("SchemaType", "Model"),
			bsoncxx::builder::basic::kvp("EntityID", (long long)0),
			bsoncxx::builder::basic::kvp("Version", (long long)getModelStorageVersion()),
			bsoncxx::builder::basic::kvp("SchemaVersion_Model", (long long)2),
			bsoncxx::builder::basic::kvp("ModelType", "Parametric3D"),
			bsoncxx::builder::basic::kvp("ActiveBranch", ""),
			bsoncxx::builder::basic::kvp("ActiveVersion", ""),
			bsoncxx::builder::basic::kvp("entityRoot", (long long)((m_entityRoot == nullptr) ? -1 : m_entityRoot->getEntityID()))
		);

		DataBase::instance().storeDataItem(doc);
		DataBase::instance().flushWritingQueue();

		m_anyDataChangeSinceLastWrite = false;
	}

	// Get the previous Model version
	std::string previousModelVersion = getStateManager()->getModelStateVersion();

	// Check whether we have redo information
	if (getStateManager()->canRedo() && !silentlyCreateBranch) {
		// Disable write caching to database (this will also flush all pending writes)
		DataBase::instance().setWritingQueueEnabled(false);

		if (!ot::Frontend::promptChoice(
			std::string(c_promptActionDiscardRedoInfoAndSave),
			"OpenTwin",
			"There is redo information available which will be discarded if you change the model at this stage. \n\n"
			"Do you want to create a new version branch for these changes?",
			ot::MessageDialogCfg::Question,
			ot::MessageDialogCfg::Yes | ot::MessageDialogCfg::No,
			comment
		))
		{
			OT_LOG_E("Failed to send prompt to frontend");
		}

		return;
	}

	// Save the model state for the latest version
	if (!getStateManager()->saveModelState(false, false, comment))
	{
		OT_LOG_E("Failed to save model state");
		return;
	}

	// Disable write caching to database (this will also flush all pending writes)
	DataBase::instance().setWritingQueueEnabled(false);

	// Add the new state and activate it
	std::string currentModelVersion = getStateManager()->getModelStateVersion();
	std::string activeBranch        = getStateManager()->getActiveBranch();

	if (currentModelVersion != previousModelVersion)  // In case no changed occurred, it may happen that the model state version did not change
	{
		ot::VersionGraphVersionCfg newVersion(currentModelVersion, "", comment);
		newVersion.setParentVersion(previousModelVersion);
		addNewVersionTreeStateAndActivate(activeBranch, newVersion);
	}

	updateUndoRedoStatus();
	resetModified();
}

EntityBase* Model::getEntityByID(ot::UID _entityID) const
{
	auto entityBaseIt = m_entityMap.find(_entityID);
	if (entityBaseIt == m_entityMap.end())
	{
		//assert(0); //Entity was not found -> No assertion since this might happen in some cases and will be handled by the callers
		return nullptr;
	}
	else
	{
		return entityBaseIt->second;
	}
}

void Model::getDebugInformation(ot::JsonObject& _object, ot::JsonAllocator& _allocator) {
	using namespace ot;
	if (m_entityRoot) {
		_object.AddMember("EntityRoot", JsonObject(m_entityRoot->getTreeItem(), _allocator), _allocator);
	}
	else {
		_object.AddMember("EntityRoot", JsonNullValue(), _allocator);
	}

	_object.AddMember("ModelStorageVersion", m_modelStorageVersion, _allocator);
	_object.AddMember("AnyDataChangeSinceLastWrite", m_anyDataChangeSinceLastWrite, _allocator);

	JsonArray entityMapArr;
	for (const auto& it : m_entityMap) {
		JsonObject entityObj;
		entityObj.AddMember("ID", it.first, _allocator);
		if (it.second) {
			entityObj.AddMember("Entity", JsonObject(it.second->getTreeItem(), _allocator), _allocator);
		}
		else {
			entityObj.AddMember("Entity", JsonNullValue(), _allocator);
		}
		entityMapArr.PushBack(entityObj, _allocator);
	}
	_object.AddMember("EntityMap", entityMapArr, _allocator);

	JsonArray pendingEntityUpdatesArr;
	for (const auto& it : m_pendingEntityUpdates) {
		if (it.first) {
			pendingEntityUpdatesArr.PushBack(JsonObject(it.first->getTreeItem(), _allocator), _allocator);
		}
		else {
			pendingEntityUpdatesArr.PushBack(JsonNullValue(), _allocator);
		}
	}
	_object.AddMember("PendingEntityUpdates", pendingEntityUpdatesArr, _allocator);

	JsonObject serviceStateObj;
	m_serviceState.addToJsonObject(serviceStateObj, _allocator);
	_object.AddMember("State", serviceStateObj, _allocator);
	_object.AddMember("VisualizationModelID", m_visualizationModelID, _allocator);
	_object.AddMember("IsModified", m_isModified, _allocator);
	_object.AddMember("ProjectName", JsonString(m_projectName, _allocator), _allocator);
	_object.AddMember("ProjectType", JsonString(m_projectType, _allocator), _allocator);
	_object.AddMember("CollectionName", JsonString(m_collectionName, _allocator), _allocator);

	_object.AddMember("UiCreated", m_uiCreated, _allocator);
	_object.AddMember("VersionGraphCreated", m_versionGraphCreated, _allocator);
	_object.AddMember("NewTableItemName", JsonString(m_newTableItemName, _allocator), _allocator);

	JsonArray meshingActiveArr;
	for (const auto& it : m_meshingActive) {
		meshingActiveArr.PushBack(it.first, _allocator);
	}
	_object.AddMember("MeshingActive", meshingActiveArr, _allocator);

	_object.AddMember("SelectedVersion", JsonString(m_selectedVersion, _allocator), _allocator);

	JsonArray parameterMapArr;
	for (const auto& it : m_parameterMap) {
		JsonObject paramObj;
		paramObj.AddMember("Name", JsonString(it.first, _allocator), _allocator);
		JsonObject entryObj;
		entryObj.AddMember("Value", it.second.first, _allocator);
		if (it.second.second) {
			paramObj.AddMember("Parameter", JsonObject(it.second.second->getTreeItem(), _allocator), _allocator);
		}
		else {
			paramObj.AddMember("Parameter", JsonNullValue(), _allocator);
		}
		parameterMapArr.PushBack(paramObj, _allocator);
	}

	if (m_stateManager) {
		JsonObject stateManagerObj;
		m_stateManager->getDebugInformation(stateManagerObj, _allocator);
		_object.AddMember("StateManager", stateManagerObj, _allocator);
	}
	else {
		_object.AddMember("StateManager", JsonNullValue(), _allocator);
	}
}

void Model::enableQueuingHttpRequests(bool flag)
{
	Application::instance()->getNotifier()->enableQueuingHttpRequests(flag);
}

void Model::prefetchDocumentsFromStorage(std::list<ot::UID> &prefetchIds)
{
	std::list<std::pair<ot::UID, ot::UID>> prefetchIdandVersion;

	for (auto id : prefetchIds)
	{
		ot::UID entityID = id;
		ot::UID entityVersion = getStateManager()->getCurrentEntityVersion(entityID);
		prefetchIdandVersion.push_back(std::pair<ot::UID, ot::UID>(entityID, entityVersion));
	}

	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdandVersion);
}

void Model::setModified() 
{ 
	bool sendNotification = !m_isModified;

	m_isModified = true;

	if (sendNotification && !m_serviceState.getIsShuttingDown())
	{
		Application::instance()->getNotifier()->isModified(m_visualizationModelID, true);
	}
}

void Model::resetModified()
{ 
	bool sendNotification = m_isModified;

	m_isModified = false;

	if (sendNotification && !m_serviceState.getIsShuttingDown())
	{
		Application::instance()->getNotifier()->isModified(m_visualizationModelID, false);
	}
}

void Model::modelChangeOperationCompleted(const std::string &description, bool askForCreationOfBranch)
{
	projectSave(description, !askForCreationOfBranch);
}

void Model::uiIsAvailable(ot::components::UiComponent* _ui)
{
	enableQueuingHttpRequests(true);

	// Create the ui ribbon controls
	// Here we do not create the UI controls anymore, if the project is not open at this time. 
	// Therefore, the template UI configuration has not been read yet and the UI configuration is not yet
	// available. We will create the UI controls when we open the project.

	// setupUIControls();

	// Create the root visualization items 
	//createVisualizationItems();

	// The visualization items themselves will be created when the message setVisualizationModel is received, In case that the message
	// was already sent, we will create the visualization items now.
	if (m_visualizationModelID != 0)
	{
		if (m_entityRoot != nullptr)
		{
			auto raii = m_serviceState.setTemporaryState(ot::ModelServiceState::BuildingNavigationTree);

			m_entityRoot->addVisualizationNodes();
		}

		// Request a view reset
		Application::instance()->getNotifier()->resetAllViews(m_visualizationModelID);
	}

	updateVersionGraph();

	enableQueuingHttpRequests(false);
}

void Model::sendVersionGraphToUI(const ot::VersionGraphCfg& _versionGraph, const std::string& _currentVersion, std::string _activeBranch) {
	if (m_visualizationModelID != 0) {
		m_versionGraphCreated = true;

		// Add the first version to the active branch version so the graph can find the version

		ot::JsonDocument notify;
		notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_SetVersionGraph, notify.GetAllocator()), notify.GetAllocator());

		ot::JsonObject cfgObj;
		_versionGraph.addToJsonObject(cfgObj, notify.GetAllocator());

		notify.AddMember(OT_ACTION_PARAM_Config, cfgObj, notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_UI_GRAPH_ACTIVE, ot::JsonString(_currentVersion, notify.GetAllocator()), notify.GetAllocator());
		notify.AddMember(OT_ACTION_PARAM_UI_GRAPH_BRANCH, ot::JsonString(_activeBranch, notify.GetAllocator()), notify.GetAllocator());

		std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
		Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);

		setActiveVersionTreeState();
	}
}

void Model::setActiveVersionTreeState()
{
	const std::string& currentVersion = getStateManager()->getModelStateVersion();
	const std::string& activeBranch   = getStateManager()->getActiveBranch();

	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_SetVersionGraphActive, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_UI_GRAPH_ACTIVE, ot::JsonString(currentVersion, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_UI_GRAPH_BRANCH, ot::JsonString(activeBranch, notify.GetAllocator()), notify.GetAllocator());

	std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
	Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);
}

void Model::removeVersionGraphVersions(const std::list<std::string> &versions) {
	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_RemoveVersionGraphVersions, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_ID, m_visualizationModelID, notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_List, ot::JsonArray(versions, notify.GetAllocator()), notify.GetAllocator());

	std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
	Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);
}

void Model::addNewVersionTreeStateAndActivate(const std::string& _branch, const ot::VersionGraphVersionCfg& _version) {
	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_AddAndActivateNewVersionGraphVersion, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_UI_GRAPH_BRANCH, ot::JsonString(_branch, notify.GetAllocator()), notify.GetAllocator());

	ot::JsonObject versionObj;
	_version.addToJsonObject(versionObj, notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_Config, versionObj, notify.GetAllocator());

	std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
	Application::instance()->getNotifier()->queuedHttpRequestToUI(notify, prefetchIds);
}

void Model::sendMessageToViewer(ot::JsonDocument &doc, std::list<std::pair<ot::UID, ot::UID>> &prefetchIds) {
	// Here we need to add the information about the visualization model to the document 
	doc.AddMember(OT_ACTION_PARAM_MODEL_ID, m_visualizationModelID, doc.GetAllocator());

	// And sent the message to the viewer
	Application::instance()->getNotifier()->queuedHttpRequestToUI(doc, prefetchIds);
}

void Model::requestConfigForModelDialog(ot::LibraryElementSelectionCfg& _config) {

	// Set additional information for the config dialog (e.g. service URLs)
	_config.setCallBackService(Application::instance()->getServiceURL());
	_config.setUIServiceUrl(Application::instance()->getUiComponent()->getServiceURL());

	// Create Json document for the request
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_LMS_CreateConfig, doc.GetAllocator()), doc.GetAllocator());
	
	// Add the config information to the document
	ot::JsonObject configObj;
	_config.addToJsonObject(configObj, doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Config, configObj, doc.GetAllocator());

	// Add the database information to the document
	doc.AddMember(OT_PARAM_DB_USERNAME, ot::JsonString(DataBase::instance().getUserName(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_PARAM_DB_PASSWORD, ot::JsonString(DataBase::instance().getUserPassword(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_DATABASE_URL, ot::JsonString(DataBase::instance().getDataBaseServerURL(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SENDER_URL, ot::JsonString(Application::instance()->getServiceURL(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SERVICE_URL, ot::JsonString(Application::instance()->getUiComponent()->getServiceURL(), doc.GetAllocator()), doc.GetAllocator());

	Application::instance()->getLibraryManagementWrapper().requestCreateConfig(doc);
}

std::string Model::requestLibraryElement(ot::LibraryElementRequest& _config) {

	// Build the document
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_LMS_LibraryElementRequest, doc.GetAllocator()), doc.GetAllocator());
	// Add the config information to the document
	ot::JsonObject configObj;
	_config.addToJsonObject(configObj, doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Config, configObj, doc.GetAllocator());

	// Add the database information to the document
	doc.AddMember(OT_PARAM_DB_USERNAME, ot::JsonString(DataBase::instance().getUserName(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_PARAM_DB_PASSWORD, ot::JsonString(DataBase::instance().getUserPassword(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_DATABASE_URL, ot::JsonString(DataBase::instance().getDataBaseServerURL(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SENDER_URL, ot::JsonString(Application::instance()->getServiceURL(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_SERVICE_URL, ot::JsonString(Application::instance()->getUiComponent()->getServiceURL(), doc.GetAllocator()), doc.GetAllocator());

	return Application::instance()->getLibraryManagementWrapper().requestCreateConfig(doc);
	//return "";
}

void Model::connectionChanged(EntityBase* _entity)
{
	// This function is called when a block's connectors are modified.
	// We need to update the blockHandler to reflect changes (e.g., removed connectors).

	if (_entity == nullptr)
	{
		return;
	}

	ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(_entity);
	if(block == nullptr)
	{
		return;
	}

	// Get the graphics scene that contains this block
	EntityGraphicsScene* scene = nullptr;

	// Find the parent graphics scene
	EntityBase* parent = _entity->getParent();
	while (parent != nullptr)
	{
		EntityGraphicsScene* graphicsScene = dynamic_cast<EntityGraphicsScene*>(parent);
		if (graphicsScene != nullptr)
		{
			scene = graphicsScene;
			break;
		}
		parent = parent->getParent();
	}

	if (scene == nullptr)
	{
		return;
	}

	// Get all current connectors of this block
	const auto& currentConnectors = block->getAllConnectorsByName();
	std::set<std::string> validConnectorNames;

	for (const auto& connectorPair : currentConnectors) {
		validConnectorNames.insert(connectorPair.first);
	}

	ot::UID blockID = _entity->getEntityID();
	ot::UID sceneID = scene->getEntityID();

	// Get the graphics item map for this scene
	const ot::GraphicsItemMap* itemMap = Application::instance()->getBlockHandler().getGraphicsItemMap(sceneID);
	if (itemMap == nullptr)
	{
		return;
	}

	// Iterate through all connections in this scene and check if they reference this block
	// We need to get all connections from the scene
	const auto& allConnections = itemMap->getItemConnections(blockID);

	// Now we need to check if any of the connections in the scene reference this block and if they are still valid
	// Also make sure that we update the connections of the other blocks that are connected to this block, if the connection is still valid
	for (const auto& connectionCfg : allConnections)
	{
		ot::UID connectionID = connectionCfg.getUid();
		EntityBase* connectionEntity = getEntityByID(connectionID);

		if (connectionEntity == nullptr)
		{
			continue;
		}

		ot::EntityBlockConnection* connection = dynamic_cast<ot::EntityBlockConnection*>(connectionEntity);
		if (connection == nullptr)
		{
			continue;
		}

		// Get the current connection configuration
		ot::GraphicsConnectionCfg connectionCfg_current = connection->getConnectionCfg();
		bool needsUpdate = false;

		// Check if origin connector is invalid and belongs to this block
		if (connectionCfg_current.getOriginUid() == blockID) {
			if (validConnectorNames.find(connectionCfg_current.getOriginConnectable()) == validConnectorNames.end()) {
				// Origin connector was removed - unsnapt it
				connectionCfg_current.setOriginUid(ot::invalidUID);
				connectionCfg_current.setOriginConnectable("");
				needsUpdate = true;
			}
		}

		// Check if destination connector is invalid and belongs to this block
		if (connectionCfg_current.getDestinationUid() == blockID) {
			if (validConnectorNames.find(connectionCfg_current.getDestinationConnectable()) == validConnectorNames.end()) {
				// Destination connector was removed - unsnapt it
				connectionCfg_current.setDestinationUid(ot::invalidUID);
				connectionCfg_current.setDestinationConnectable("");
				needsUpdate = true;
			}
		}

		// Now update the connection with the new (cleaned) information
		if (needsUpdate) {
			ot::GraphicsChangeEvent changeEvent;
			changeEvent.setEditorName(scene->getName());

			// Use the BlockHandler's updateConnection method to update the map and connection
			Application::instance()->getBlockHandler().updateConnectionExplicitly(connectionCfg_current, changeEvent);
		}
	}

	// Finally, update the block handler's connector map for this block
	Application::instance()->getBlockHandler().updateConnectorsExplicitly(blockID, validConnectorNames, sceneID);
}
void Model::requestVisualisation(ot::UID _entityID, ot::VisualisationCfg& _visualisationCfg)
{
	ViewVisualisationHandler& handler = Application::instance()->getVisualisationHandler();
	handler.handleVisualisationRequest(_entityID, _visualisationCfg);
}

void Model::requestVisualisationIfNeeded(ot::UID _entityID)
{
	ViewVisualisationHandler& handler = Application::instance()->getVisualisationHandler();
	handler.requestVisualisationIfNeeded(_entityID);
}

std::optional<std::string> Model::getCollectionName(const std::string& _projectName)
{
	auto& projInfoHandler = Application::instance()->getProjectInformationHandler();
	return projInfoHandler.getCollectionName(_projectName);
}

std::optional<MetadataCampaign> Model::getMetadataCampaign(const std::string& _projectName, std::string& _collectionName)
{
	std::string projectName = _projectName;
	if (EntityPropertiesProjectList::getCurrentProjectPlaceholder() == projectName)
	{
		projectName = Application::instance()->getProjectName();
	}
	return m_metadataHandler.getMetadataCampaign(projectName,_collectionName);
}

ot::DataLakeAccessCfg Model::createDataLakeAccessConfig(const MetadataCampaign& _campaign, const std::string& _collectionName, const DataLakeQueryCfg& _queryCfg)
{
	MetadataHandler metadataHandler;
	return metadataHandler.createConfig(_campaign, _collectionName, _queryCfg);
}

const ot::GraphicsItemMap* Model::getGraphicsItemMap(const std::string& _editorEntityName) const
{
	BlockHandler& handler = Application::instance()->getBlockHandler();
	return handler.getGraphicsItemMap(_editorEntityName);
}

//! @brief Retrieves a pointer to a topology entity by UID from the model's centralized entity map.
//! @warning DO NOT store, cache, or delete this pointer! Topology entities are managed by the model and can be modified or destroyed at any time.
EntityBase* Model::getTopoEntity(ot::UID _entityID)
{
	auto it = m_entityMap.find(_entityID);
	if (it != m_entityMap.end())
	{
		return it->second;
	}
	return nullptr;
}

EntityBase *Model::findEntityFromName(const std::string &name)
{
	if (m_entityRoot == nullptr) return nullptr;

	return m_entityRoot->getEntityFromName(name);
}

std::string Model::getCurrentModelVersion()
{
	return getStateManager()->getModelStateVersion();
}

void Model::activateVersion(const std::string& _version)
{
	std::thread workerThread(&Model::activateVersionWorker, this, _version);
	workerThread.detach();
}

void Model::activateVersionWorker(const std::string& _version)
{
	ot::LockTypes lockFlag(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);
	ot::UILockWrapper uiLock(Application::instance()->getUiComponent(), lockFlag);

	Application::instance()->getUiComponent()->setProgressInformation("Changing version: " + _version, true);

	enableQueuingHttpRequests(true);

	if (getStateManager()->loadModelState(_version))
	{
		OT_LOG_D("Model state loaded { \"Version\": \"" + _version + "\" }");
		updateModelStateForUndoRedo();
	}

	// Refresh the view and send all messages
	refreshAllViews();

	Application::instance()->getUiComponent()->closeProgressInformation();
	enableQueuingHttpRequests(false);
}

void Model::versionSelected(const std::string& _version) {
	ot::PropertyGridCfg cfg;

	const ot::VersionGraphVersionCfg* version = getStateManager()->getVersionGraph().findVersion(_version);
	if (!version) {
		OT_LOG_E("Version not found \"" + _version + "\"");
		return;
	}

	ot::PropertyGroup* generalGroup = new ot::PropertyGroup("Version");
	cfg.addRootGroup(generalGroup);

	ot::PropertyString* nameProp = new ot::PropertyString("Name", version->getName(), ot::PropertyBase::IsReadOnly);
	ot::PropertyString* descriptionProp = new ot::PropertyString("Description", version->getDescription(), ot::PropertyBase::IsReadOnly);
	ot::PropertyString* labelProp = new ot::PropertyString("Label", version->getLabel());

	generalGroup->addProperty(nameProp);
	generalGroup->addProperty(descriptionProp);
	generalGroup->addProperty(labelProp);

	m_selectedVersion = _version;
	Application::instance()->getNotifier()->fillPropertyGrid(cfg);
}

void Model::versionDeselected() {
	m_selectedVersion.clear();
}

std::list<ot::UID> Model::getNewEntityIDs(unsigned long long count)
{
	std::list<ot::UID> newIDs;
	for (unsigned long long i = 1; i <= count; i++)
	{
		newIDs.push_back(createEntityUID());
	}

	return newIDs;
}

std::list<std::string> Model::getListOfFolderItems(const std::string &folder, bool recursive)
{
	std::list<std::string> folderItems;

	EntityBase *item = findEntityFromName(folder);
	if (item != nullptr)
	{
		EntityContainer *container = dynamic_cast<EntityContainer *>(item);
		if (container != nullptr)
		{
			for (auto child : container->getChildrenList())
			{
				folderItems.push_back(child->getName());
				if (recursive)
				{
					std::list<std::string> childrenList = getListOfFolderItems(child->getName(), recursive);
					folderItems.splice(folderItems.end(),childrenList);
				}
			}
		}
	}

	return folderItems;
}

void Model::getIDsOfFolderItemsOfType(EntityContainer *container, const std::string &className, bool recursive, std::list<ot::UID> &itemList)
{
	for (auto child : container->getChildrenList())
	{
		if (child->getClassName() == className)
		{
			itemList.push_back(child->getEntityID());
		}
		
		EntityContainer *itemContainer = dynamic_cast<EntityContainer *>(child);

		if (itemContainer != nullptr)
		{
			if (recursive)
			{
				getIDsOfFolderItemsOfType(itemContainer, className, recursive, itemList);
			}
		}
	}
}

std::list<ot::UID> Model::getIDsOfFolderItemsOfType(const std::string &folder, const std::string &className, bool recursive)
{
	std::list<ot::UID> folderItems;

	EntityBase *item = findEntityFromName(folder);
	if (item != nullptr)
	{
		EntityContainer *container = dynamic_cast<EntityContainer *>(item);
		if (container != nullptr)
		{
			getIDsOfFolderItemsOfType(container, className, recursive, folderItems);
		}
	}

	return folderItems;
}

ot::UIDList Model::getIDsOfFolderItems(const std::string& folder, bool recursive)
{
	ot::UIDList folderItems;
	EntityBase* item = findEntityFromName(folder);
	if (item != nullptr)
	{
		EntityContainer* container = dynamic_cast<EntityContainer*>(item);
		if (container != nullptr)
		{
			for (auto child : container->getChildrenList())
			{
				folderItems.push_back(child->getEntityID());
				if (recursive)
				{
					ot::UIDList childrenList = getIDsOfFolderItems(child->getName(), recursive);
					folderItems.splice(folderItems.end(), childrenList);
				}
			}
		}
	}

	return folderItems;
}


void Model::addEntitiesToModel(const ot::NewModelStateInfo& _modelStateInfo, const std::string& _description, bool _saveModel, bool _askForCreationOfBranch, bool _considerVisualization) {
	addEntitiesToModel(
		_modelStateInfo.getTopologyEntityIDs(),
		_modelStateInfo.getTopologyEntityVersions(),
		_modelStateInfo.getTopologyForceVisible(),
		_modelStateInfo.getDataEntityIDs(),
		_modelStateInfo.getDataEntityVersions(),
		_modelStateInfo.getDataEntityParentIDs(),
		_description, _saveModel, _askForCreationOfBranch, _considerVisualization
	);
}

void Model::addEntitiesToModel(const std::list<ot::UID>& _topologyEntityIDList, const std::list<ot::UID>& _topologyEntityVersionList, const std::list<bool>& _topologyEntityForceVisible,
	const std::list<ot::UID>& _dataEntityIDList, const std::list<ot::UID>& _dataEntityVersionList, const std::list<ot::UID>& _dataEntityParentList, 
	const std::string& _description, bool _saveModel, bool _askForCreationOfBranch, bool _considerVisualization)
{
	enableQueuingHttpRequests(true);

	OTAssert(_topologyEntityIDList.size() == _topologyEntityVersionList.size(), "Topology ID and Version size mismatch");
	OTAssert(_topologyEntityIDList.size() == _topologyEntityForceVisible.size(), "Topology ID and Force Visible size mismatch");
	OTAssert(_dataEntityIDList.size() == _dataEntityVersionList.size(), "Data ID and Version size mismatch");
	OTAssert(_dataEntityIDList.size() == _dataEntityParentList.size(), "Data ID and Parent size mismatch");

	// First of all, we deal with all the data entities and add them to the model state

	auto entityVersion = _dataEntityVersionList.begin();
	auto parentID = _dataEntityParentList.begin();

	for (ot::UID entityID : _dataEntityIDList)
	{
		if (entityID == 0)
		{
			OTAssert(0, "Attempting to add a data entity with ID 0");
			OT_LOG_E("[FATAL] Attempting to add a data entity with ID 0");
		}
		else if (entityID == ot::invalidUID) {
			OTAssert(0, "Attempting to add a data entity with invalid ID");
			OT_LOG_E("[FATAL] Attempting to add a data entity with invalid ID");
		}
		else
		{
			getStateManager()->storeEntity(entityID, *parentID, *entityVersion, ModelStateEntity::tEntityType::DATA);
			setModified();
		}
		entityVersion++;
		parentID++;
	}

	// In a second step, we deal with all the topology entities. We need to load these entities here and add them to the model.
	// If the same entity already exists, the old one needs to be deleted and replaced by the new one.

	// Prefetch all entities for faster loading
	std::list<std::pair<ot::UID, ot::UID>> prefetchIdandVersion;
	auto version = _topologyEntityVersionList.begin();
	for (ot::UID id : _topologyEntityIDList)
	{
		prefetchIdandVersion.push_back(std::pair<ot::UID, ot::UID>(id, *version));
		version++;
	}

	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdandVersion);

	std::list<EntityBase *> entityList;
	std::list<ot::UID> removeFromDisplay;

	version = _topologyEntityVersionList.begin();

	for (ot::UID id : _topologyEntityIDList)
	{
		if (id == 0)
		{
			OTAssert(0, "Attempting to add a topology entity with ID 0");
			OT_LOG_E("[FATAL] Attempting to add a topology entity with ID 0");
		}
		else if (id == ot::invalidUID) {
			OTAssert(0, "Attempting to add a topology entity with invalid ID");
			OT_LOG_E("[FATAL] Attempting to add a topology entity with invalid ID");
		}
		else
		{
			EntityBase* entity = readEntityFromEntityIDandVersion(nullptr, id, *version, m_entityMap);
			assert(entity != nullptr);
			assert(entity->getEntityType() == EntityBase::TOPOLOGY);

			entityList.push_back(entity);

			// Now check whether the entity already exists and if so, delete it and mark if for removal from the display
			EntityBase* oldEntity = findEntityFromName(entity->getName());
			if (oldEntity != nullptr)
			{
				removeFromDisplay.push_back(oldEntity->getEntityID());

				// Remove the entity from the entity map and also from the model state
				removeEntityFromMap(oldEntity, false, false);
				delete oldEntity;
			}
		}

		version++;
	}
	std::set<std::string> newEntitiesNames;
	for (EntityBase* newEntity : entityList)
	{
		const std::string entityName = newEntity->getName();
		if (newEntitiesNames.find(entityName) == newEntitiesNames.end())
		{
			newEntitiesNames.insert(entityName);
		}
		else
		{
			OT_LOG_E("Tried to store an entity with the same name twice. Entity name: " + entityName);
			assert(0);
			return;
		}
	}

	// Remove the "old" elements from the display
	if (!removeFromDisplay.empty() && _considerVisualization)
	{
		removeShapesFromVisualization(removeFromDisplay);
	}

	addTopologyEntitiesToModel(entityList, _topologyEntityForceVisible, _considerVisualization);

	// Finally refresh the views and save the new model state
	
	refreshAllViews();
	enableQueuingHttpRequests(false);

	if (_saveModel)
	{
		modelChangeOperationCompleted(_description, _askForCreationOfBranch);
	}
}

void Model::evaluateParameterExpressions(const ot::UIDList& parameterIDs)
{
	// Mark all pasted parameters as modified, so that they will be evaluated in the next step
	for(ot::UID parameterID : parameterIDs)
	{
		EntityBase* entity = getEntityByID(parameterID);
		if(entity == nullptr)
		{
			OT_LOG_E("Could not find Entity with ID: " + std::to_string(parameterID));
			continue;
		}

		EntityParameter* parameter = dynamic_cast<EntityParameter*>(getEntityByID(parameterID));
		if(parameter == nullptr)
		{
			continue;
		}

		EntityPropertiesBase* valueProp = parameter->getProperties().getProperty("Value", "General");
		if(valueProp == nullptr)
		{
			OT_LOG_E("Could not find Value property for parameter with ID: " + std::to_string(parameterID));
			continue;
		}
		valueProp->setNeedsUpdate();
		setEntityOutdated(parameter);
	}

	// Evluate queued parameters and propagate changed numeric values to dependent parameters
	while (!m_pendingEntityUpdates.empty())
	{
		EntityBase* entity = nullptr;
		for (auto& ent : m_pendingEntityUpdates) {
			if (dynamic_cast<EntityParameter*>(ent.first) != nullptr) {
				entity = ent.first;
				break;
			}
		}

		if (entity == nullptr) {
			entity = m_pendingEntityUpdates.begin()->first;
		}

		EntityParameter* parameter = dynamic_cast<EntityParameter*>(entity);
		const double oldValue = (parameter != nullptr) ? parameter->getNumericValue() : 0.0;

		updateEntity(entity);
		setEntityUpdated(entity);

		if (parameter != nullptr && std::isfinite(parameter->getNumericValue()) && parameter->getNumericValue() != oldValue) {
			for (const auto& entityDependency : parameter->getDependencies()) {
				EntityBase* dependentEntity = getEntityByID(entityDependency.first);
				if (dependentEntity == nullptr)
				{
					continue;
				}
				for (const auto& propertyDependency : entityDependency.second)
				{
					EntityPropertiesBase* prop = dependentEntity->getProperties().getProperty(propertyDependency.first);
					if (prop != nullptr)
					{
						prop->setNeedsUpdate();
					}
				}
				dependentEntity->setModified();
				setEntityOutdated(dependentEntity);
			}
		}
	}
}

void Model::getListOfAllChildEntities(EntityBase* entity, std::list<std::pair<ot::UID, ot::UID>>& childrenEntities)
{
	EntityContainer* container = dynamic_cast<EntityContainer*>(entity);

	if (container != nullptr)
	{
		for (auto child : container->getChildrenList())
		{
			childrenEntities.push_back(std::pair<ot::UID, ot::UID>(child->getEntityID(), child->getEntityStorageVersion()));

			getListOfAllChildEntities(child, childrenEntities);
		}
	}
}

void Model::addChildrenEntitiesToList(EntityGeometry *entity, std::list<std::pair<ot::UID, ot::UID>> &childrenEntities)
{
	childrenEntities.push_back(std::pair<ot::UID, ot::UID>(entity->getEntityID(), entity->getEntityStorageVersion()));

	for (auto child : entity->getChildrenList())
	{
		EntityGeometry *geomChild = dynamic_cast<EntityGeometry*>(child);
		addChildrenEntitiesToList(geomChild, childrenEntities);
	}
}

void Model::recursiveReplaceEntityName(EntityBase *entity, const std::string &oldName, const std::string &newName, std::list<EntityBase*> &entityList)
{
	// Here we replace the part "oldName" in the name string by the "newName"
	std::string name = entity->getName();
	
	assert(name.size() >= oldName.size());
	assert(name.substr(0, oldName.size()) == oldName);

	name = name.substr(oldName.size());
	name = newName + name;

	entity->setName(name);

	entityList.push_back(entity);

	EntityContainer *container = dynamic_cast<EntityContainer*>(entity);

	if (container != nullptr)
	{
		for (auto child : container->getChildrenList())
		{
			recursiveReplaceEntityName(child, oldName, newName, entityList);
		}
	}
}

void Model::recursivelyAddEntityInfo(EntityBase *entity, std::map<ot::UID, ot::UID> &entityVersionMap)
{
	assert(entity != nullptr);

	EntityGeometry *geometry = dynamic_cast<EntityGeometry *>(entity);
	if (geometry != nullptr)
	{
		entityVersionMap[geometry->getBrepStorageObjectID()]    = getStateManager()->getCurrentEntityVersion(geometry->getBrepStorageObjectID());
		entityVersionMap[geometry->getFacetsStorageObjectID()] = getStateManager()->getCurrentEntityVersion(geometry->getFacetsStorageObjectID());

		for (auto child : geometry->getChildrenList())
		{
			recursivelyAddEntityInfo(child, entityVersionMap);
		}
	}
}

void Model::addGeometryOperation(ot::UID geomEntityID, ot::UID geomEntityVersion, const std::string &geomEntityName,
							     std::list<ot::UID> &dataEntityIDList, std::list<ot::UID> &dataEntityVersionList, std::list<ot::UID> &dataEntityParentList, std::list<std::string> &childrenList,
								 const std::string &description)
{
	enableQueuingHttpRequests(true);

	// Get list of children entities
	std::list<EntityBase *> childrenEntityList;
	std::map<std::string, EntityBase *> childrenNameMap;
	std::map<ot::UID, ot::UID> entityVersionMap;
	for (auto childName : childrenList)
	{
		EntityBase *entity = findEntityFromName(childName);

		if (entity != nullptr)
		{
			childrenNameMap[childName] = entity;
			childrenEntityList.push_back(entity);

			recursivelyAddEntityInfo(entity, entityVersionMap);
		}
	}

	// Remove children entities from model, display, statemanager 
	std::list<ot::UID> removeFromDisplay;

	for (auto entity : childrenEntityList)
	{
		removeFromDisplay.push_back(entity->getEntityID());

		// Remove the entity from the entity map and also from the model state
		std::list<EntityBase*> removedEntityList;
		removeEntityWithChildrenFromMap(entity, false, true, removedEntityList);  // In this operation, we are removing the entity from the model. However, it will be added back again
																				  // in a later step, so the dependecy of the entityID on the parameter remains. Therefore, we keep it here.
		
		if (entity->getParent() != nullptr)
		{
			entity->getParent()->removeChild(entity);
			entity->setParent(nullptr);
		}
	}

	removeShapesFromVisualization(removeFromDisplay);

	// Load the new topology entity, get its name and add it to the model (using addEntitiesToModel function)
	std::list<ot::UID> topologyEntityIDList = {geomEntityID};
	std::list<ot::UID> topologyEntityVersionList = {geomEntityVersion};
	std::list<bool> topologyEntityForceVisible = {false};
	addEntitiesToModel(topologyEntityIDList, topologyEntityVersionList, topologyEntityForceVisible, dataEntityIDList, dataEntityVersionList, dataEntityParentList, description, false, true, true);

	// for all children, change the name and the names of the children

	std::list<EntityBase*> allChildrenList;
	bool isBaseShape = true;
	for (auto childName : childrenList)
	{
		assert(childrenNameMap.count(childName) > 0);

		// Remove all path from the child
		size_t index = childName.rfind('/');

		std::string childNameWithoutPath = childName.substr(index+1);

		if (isBaseShape)
		{
			EntityGeometry *geomEntity = dynamic_cast<EntityGeometry *>(childrenNameMap[childName]);
			if (geomEntity != nullptr)
			{
				ot::NavigationTreeItemIcon icons = geomEntity->getTreeItemIcons();
				icons.setVisibleIcon(icons.getVisibleIcon() + "Base");
				icons.setHiddenIcon(icons.getHiddenIcon() + "Base");
				geomEntity->setTreeItemIcons(icons);
				geomEntity->removeGroupProperties();
			}

			isBaseShape = false;
		}
		else
		{
			EntityGeometry* geomEntity = dynamic_cast<EntityGeometry*>(childrenNameMap[childName]);
			geomEntity->removeGroupProperties();
		}

		// add the new children path
		std::string newChildName = geomEntityName + "/" + childNameWithoutPath;

		recursiveReplaceEntityName(childrenNameMap[childName], childName, newChildName, allChildrenList);
	}

	// Add the children entities to the model at the new position (including the children)
	for (auto entity : allChildrenList)
	{
		// Since allChildrenList contains all children, we need to insert the entities one by one. This implies that
		// all hierarchical functionality on the entity needs to be turned off. Therefore, we need to detach the 
		// entity from its parent and also remove all pointers to the children. This information will automatically be
		// rebuilt by the addEntityToModel operation.
		entity->detachFromHierarchy();

		// The children should no longer control the parent visibility
		entity->setTreeItemSelectChildren(false);
		entity->setManageChildVisibility(false);
		entity->setManageParentVisibility(false);

		// Next, add the entity to the model again (at a new position)
		std::list<EntityBase*> newEntities;
		addEntityToModel(entity->getName(), entity, m_entityRoot, true, newEntities);

		// Register the data entities in the model state
		EntityGeometry *geometry = dynamic_cast<EntityGeometry *>(entity);
		if (geometry != nullptr)
		{
			geometry->setShowWhenSelected(true);

			getStateManager()->storeEntity(geometry->getBrepStorageObjectID(), entity->getEntityID(), entityVersionMap[geometry->getBrepStorageObjectID()], ModelStateEntity::tEntityType::DATA);
			getStateManager()->storeEntity(geometry->getFacetsStorageObjectID(), entity->getEntityID(), entityVersionMap[geometry->getFacetsStorageObjectID()], ModelStateEntity::tEntityType::DATA);
		}

		// Finally add the entity to the visualization
		entity->setInitiallyHidden(true);
		entity->addVisualizationNodes();
	}

	// refresh the view and save the model
	Application::instance()->getNotifier()->selectObject(m_visualizationModelID, geomEntityID);
	refreshAllViews();
	enableQueuingHttpRequests(false);

	modelChangeOperationCompleted(description);
}

void Model::deleteEntitiesFromModel(const ot::UIDList& _entityIDList, bool _saveModel) {
	std::list<EntityBase*> entityList;
	for (ot::UID id : _entityIDList) {
		auto it = m_entityMap.find(id);
		if (it != m_entityMap.end()) {
			entityList.push_back(it->second);
		}
	}

	deleteEntitiesFromModel(entityList, _saveModel);
}

void Model::deleteEntitiesFromModel(const std::list<std::string>& _entityNameList, bool _saveModel)
{
	std::list<EntityBase *> entityList;
	for (const std::string& name : _entityNameList)
	{
		EntityBase *entity = findEntityFromName(name);
		
		if (entity != nullptr)
		{
			entityList.push_back(entity);
		}
	}

	deleteEntitiesFromModel(entityList, _saveModel);
}

void Model::deleteEntitiesFromModel(const std::list<EntityBase*>& _entityList, bool _saveModel) {
	if (_entityList.empty()) {
		return;
	}

	// Remove all children from the list
	std::list<EntityBase*> topLevelEntities = removeChildrenFromList(_entityList);

	// Now we remove all entities from the visualizaton and delete them afterward 
	std::list<ot::UID> removeFromDisplay;

	for (EntityBase* entity : topLevelEntities) {
		removeFromDisplay.push_back(entity->getEntityID());
		Application::instance()->getBlockHandler().collectHiddenConnectorIDs(entity, removeFromDisplay);

		Application::instance()->getBlockHandler().entityRemoved(entity,topLevelEntities);

		// Remove the entity from the entity map and also from the model state
		removeEntityFromMap(entity, false, false);

		delete entity;
	}

	removeShapesFromVisualization(removeFromDisplay);

	Application::instance()->getBlockHandler().mergeRedundantCircuitConnectors();

	setModified();

	if (_saveModel) {
		modelChangeOperationCompleted("delete objects");
	}
}

void Model::setMeshingActive(ot::UID meshEntityID, bool flag)
{
	m_meshingActive[meshEntityID] = flag;
}

bool Model::getMeshingActive(ot::UID meshEntityID)
{
	const auto it = m_meshingActive.find(meshEntityID);
	if (it == m_meshingActive.end())
	{
		return false;
	}
	else
	{
		return it->second;
	}
}

void Model::updateVisualizationEntity(ot::UID visEntityID, ot::UID visEntityVersion, ot::UID binaryDataItemID, ot::UID binaryDataItemVersion, const std::string &colorRampData)
{
	// We add the binaryData items as childs to the visualization entity id and update this entity. This function is called as part of the 
	// update process, so the modelChangeOperationCompleted function will be called later.

	EntityVis2D3D *visEntity = dynamic_cast<EntityVis2D3D *>(getEntityByID(visEntityID));
	assert(visEntity != nullptr);
	if (visEntity == nullptr) return;

	ot::UID oldDataItemID = visEntity->getDataID();
	ot::UID oldDataItemVersion = visEntity->getDataVersion();

	if (oldDataItemID > 0)
	{
		getStateManager()->removeEntity(oldDataItemID);

		std::list<std::pair<ot::UID, ot::UID>> deleteDocuments;
		deleteDocuments.push_back(std::pair<ot::UID, ot::UID>(oldDataItemID, oldDataItemVersion));

		// Now we remove the old display entity to avoid unnecessary growth in data base
		DataBase::instance().deleteDocuments(deleteDocuments);
	}

	visEntity->setDataID(binaryDataItemID);
	visEntity->setDataVersion(binaryDataItemVersion);
	visEntity->setColorRampData(colorRampData);

	if (binaryDataItemID > 0)
	{
		getStateManager()->addNewEntity(binaryDataItemID, visEntity->getEntityID(), binaryDataItemVersion, ModelStateEntity::tEntityType::DATA);
	}

	std::list<std::pair<ot::UID, ot::UID>> prefetchIds;
	prefetchIds.push_back(std::pair<ot::UID, ot::UID>(visEntity->getEntityID(), visEntityVersion));

	visEntity->storeToDataBase();

	// Now send the update view message to the viewer
	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_UpdateVis2D3DNode, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityID, visEntity->getEntityID(), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_PROJECT_NAME, ot::JsonString(DataBase::instance().getCollectionName(), notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_DataID, binaryDataItemID, notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_DataVersion, binaryDataItemVersion, notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_ColorRamp, ot::JsonString(colorRampData, notify.GetAllocator()), notify.GetAllocator());

	sendMessageToViewer(notify, prefetchIds);
}

void Model::updateGeometryEntity(ot::UID geomEntityID, ot::UID brepEntityID, ot::UID brepEntityVersion, ot::UID facetsEntityID, ot::UID facetsEntityVersion, bool overrideGeometry, const ot::PropertyGridCfg& _configuration, bool updateProperties)
{
	EntityGeometry *geomEntity = dynamic_cast<EntityGeometry *>(getEntityByID(geomEntityID));
	if (geomEntity == nullptr)
	{
		assert(0); // The geometry entity does not exist
		return;
	}

	// Update the properties, if requested
	if (updateProperties)
	{
		geomEntity->getProperties().buildFromConfiguration(_configuration, getRootNode(), EntityProperties::All);
	}

	// Release the brep and facets (if loaded)
	geomEntity->releaseBrep();
	geomEntity->releaseFacets();

	if (overrideGeometry)
	{
		// Delete the previous (temporary) geometry entity from the data base
		std::list<std::pair<ot::UID, ot::UID>> deleteDocuments;
		deleteDocuments.push_back(std::pair<ot::UID, ot::UID>(geomEntity->getEntityID(), geomEntity->getEntityStorageVersion()));
		DataBase::instance().deleteDocuments(deleteDocuments);

		//geomEntity->setEntityStorageVersion(geomEntity->getEntityStorageVersion() - 1);
	}

	// Now remove the previous brep and facets from the model state
	getStateManager()->removeEntity(geomEntity->getBrepStorageObjectID());
	getStateManager()->removeEntity(geomEntity->getFacetsStorageObjectID());

	// Add the new brep and facets to the model state
	getStateManager()->addNewEntity(brepEntityID, geomEntityID, brepEntityVersion, ModelStateEntity::DATA);
	getStateManager()->addNewEntity(facetsEntityID, geomEntityID, facetsEntityVersion, ModelStateEntity::DATA);

	// Update the data in the geom entity
	geomEntity->replaceBrepStorageID(brepEntityID);
	geomEntity->replaceFacetsStorageID(facetsEntityID);

	// Reset the properties needs update flags
	geomEntity->getProperties().forceResetUpdateForAllProperties();

	// Finally save the new geom entity state
	geomEntity->storeToDataBase();

	// Update the display
	geomEntity->addVisualizationNodes();
}

void Model::updateTopologyEntities(const ot::NewModelStateInfo& _modelStateInfo, const std::string& _comment, bool _considerVisualization, bool _updateSelfDependencies) {
	updateTopologyEntities(_modelStateInfo.getTopologyEntityIDs(), _modelStateInfo.getTopologyEntityVersions(), _comment, _considerVisualization, _updateSelfDependencies);
}

void Model::updateTopologyEntities(const ot::UIDList& _topoEntityID, const ot::UIDList& _topoEntityVersion, const std::string& _comment, bool _considerVisualization, bool _updateSelfDependencies)
{
	enableQueuingHttpRequests(true);

	std::list<std::pair<ot::UID, ot::UID>> prefetchIdandVersion;
	auto version = _topoEntityVersion.begin();
	for (auto id : _topoEntityID)
	{
		prefetchIdandVersion.push_back(std::pair<ot::UID, ot::UID>(id, *version));
		version++;
	}
	DataBase::instance().prefetchDocumentsFromStorage(prefetchIdandVersion);

	//std::list<bool> topologyEntityForceVisible;
	//std::list<ot::UID> removeFromDisplay;
	std::list<EntityBase*> entityList;
	const bool considerDependingDataEntities = false;
	auto topoEntityVersion = _topoEntityVersion.begin();
	for (ot::UID topoEntityID : _topoEntityID)
	{
		std::map<ot::UID, EntityBase*> map;
		EntityBase* newEntity = readEntityFromEntityIDandVersion(nullptr, topoEntityID, *topoEntityVersion, map);
		if (_updateSelfDependencies)
		{
			newEntity->setUpdateSelfDependency(true);
		}

		topoEntityVersion++;
		EntityBase* oldEntity = findEntityFromName(newEntity->getName());
		if (oldEntity != nullptr)
		{
			newEntity->setParent(oldEntity->getParent());
			oldEntity->setParent(nullptr);
			oldEntity->setObserver(nullptr);
			updateMapEntries(newEntity);
			EntityContainer* oldContainer = dynamic_cast<EntityContainer*>(oldEntity);
			if (oldContainer != nullptr)
			{
				EntityContainer* newContainer = dynamic_cast<EntityContainer*>(newEntity);
				assert(newContainer != nullptr);
				newContainer->takeOverChildren(oldContainer);
				for (EntityBase* child : newContainer->getChildrenList())
				{
					child->setParent(newContainer);
				}
			}
		}

		delete oldEntity;
		oldEntity = nullptr;

		entityList.push_back(newEntity);
		//topologyEntityForceVisible.push_back(false);
	}

	if (_topoEntityID.size() > 0)
	{
		setModified();
	}

	ot::UIDList entityIDs = _topoEntityID;
	if (!entityList.empty() && _considerVisualization)
	{
		removeShapesFromVisualization(entityIDs);
	}

	std::list<EntityBase*> topLevelEntities = getTopLevelEntitiesByName(entityList);
	
	// Required vis steps from addTopologyEntitiesToModel(entityList, topologyEntityForceVisible, _considerVisualization);
	if (_considerVisualization) {
		for (EntityBase* entity : topLevelEntities) {
			entity->addVisualizationNodes();
		}
	}


	// Here we need to ensure that the entities with the force visible flag are visible

	//ot::UIDList visibleEntityID;
	//for (EntityBase* entity : entityList)
	//{
	//	if (forceEntityVisible[entity] && entity->getInitiallyHidden())
	//	{
	//		// Ensure that this entity is visible
	//		visibleEntityID.push_back(entity->getEntityID());
	//	}
	//}

	//if (!visibleEntityID.empty())
	//{
	//	ot::UIDList hiddenEntityID;
	//	setShapeVisibility(visibleEntityID, hiddenEntityID);
	//}

	
	refreshAllViews();
	enableQueuingHttpRequests(false);
	modelChangeOperationCompleted(_comment);
}

void Model::requestUpdateVisualizationEntity(ot::UID visEntityID)
{
	// We add the binaryData items as childs to the visualization entity id and update this entity. This function is called as part of the 
	// update process, so the modelChangeOperationCompleted function will be called later.

	EntityVis2D3D *visEntity = dynamic_cast<EntityVis2D3D *>(getEntityByID(visEntityID));
	if (visEntity == nullptr)
	{
		assert(0); // Unknown type
		return;
	}
	assert(visEntity != nullptr);
	
	std::list<ot::UID> entityIDs;
	std::list<ot::UID> entityVersions;
	std::list<ot::UID> brepVersions;

	entityIDs.push_back(visEntity->getEntityID());
	entityVersions.push_back(visEntity->getEntityStorageVersion());
	brepVersions.push_back(0);

	std::thread workerThread(&Model::performUpdateVisualizationEntity, this, entityIDs, entityVersions, brepVersions, visEntity->getServicesForCallback(EntityBase::Callback::DataNotify));
	workerThread.detach();
}

void Model::performUpdateVisualizationEntity(std::list<ot::UID> entityIDs, std::list<ot::UID> entityVersions, std::list<ot::UID> brepVersions, std::list<std::string> _callbackServices)
{
	ot::LockTypes lockFlag(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);
	ot::UILockWrapper uiLock(Application::instance()->getUiComponent(), lockFlag);

	ot::JsonDocument notify;
	ot::JsonArray changedEntitiesInfos;
	for (ot::UID& entityID : entityIDs)
	{
		auto changedEntityByID = m_entityMap.find(entityID);
		assert(changedEntityByID != m_entityMap.end());
		ot::EntityInformation entityInfo(changedEntityByID->second);
		ot::JsonObject entityInfoSerialised;
		entityInfo.addToJsonObject(entityInfoSerialised, notify.GetAllocator());
		changedEntitiesInfos.PushBack(entityInfoSerialised, notify.GetAllocator());
	}

	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_PropertyChanged, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityInfo, changedEntitiesInfos, notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityIDList, ot::JsonArray(entityIDs, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityVersionList, ot::JsonArray(entityVersions, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_BrepVersionList, ot::JsonArray(brepVersions, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_ItemsVisible, true, notify.GetAllocator());

	for (const std::string& owningService : _callbackServices) {
		Application::instance()->getNotifier()->sendMessageToService(false, owningService, notify);
	}
}

void Model::getEntityVersions(std::list<ot::UID> &entityIDList, std::list<ot::UID> &entityVersions)
{
	entityVersions.clear();

	for (auto entity : entityIDList)
	{
		entityVersions.push_back(getStateManager()->getCurrentEntityVersion(entity));
	}
}

void Model::getEntityNames(std::list<ot::UID> &entityIDList, std::list<std::string> &entityNames)
{
	entityNames.clear();

	for (auto entity : entityIDList)
	{
		EntityBase *baseEntity = getEntityByID(entity);

		if (baseEntity != nullptr)
		{
			entityNames.push_back(baseEntity->getName());
		}
		else
		{
			entityNames.push_back(""); // Unknown name
		}
	}
}

void Model::getEntityTypes(std::list<ot::UID> &entityIDList, std::list<std::string> &entityTypes)
{
	entityTypes.clear();

	for (auto entity : entityIDList)
	{
		EntityBase *baseEntity = getEntityByID(entity);

		if (baseEntity != nullptr)
		{
			entityTypes.push_back(baseEntity->getClassName());
		}
		else
		{
			entityTypes.push_back(""); // Unknown type
		}
	}
}

std::list<ot::UID> Model::getAllGeometryEntitiesForMeshing()
{
	std::list<EntityGeometry *> geometryEntities;
	getAllGeometryEntities(geometryEntities);

	std::list<ot::UID> meshingEntities;

	for (auto entity : geometryEntities)
	{
		EntityPropertiesBoolean *considerForMeshing = dynamic_cast<EntityPropertiesBoolean*>(entity->getProperties().getProperty("Consider for meshing"));

		if (considerForMeshing != nullptr)
		{
			if (considerForMeshing->getValue())
			{
				meshingEntities.push_back(entity->getEntityID());
			}
		}
		else
		{
			meshingEntities.push_back(entity->getEntityID());
		}
	}

	return meshingEntities;
}

void Model::handleUndoLastOperation()
{
	enableQueuingHttpRequests(true);

	if (getStateManager()->undoLastOperation())
	{
		updateModelStateForUndoRedo();
	}
	//else
	//{
	//	// remove all entities except for the templates
	//	//removeAllNonTemplateEntities();

	//	// No undo information available -> reset the project to an empty project
	//	resetToNew();
	//	modelChangeOperationCompleted("");

	//	resetModified();
	//}

	// Refresh the view and send all messages
	refreshAllViews();

	enableQueuingHttpRequests(false);
}

void Model::handleRedoNextOperation()
{
	enableQueuingHttpRequests(true);

	if (getStateManager()->redoNextOperation())
	{
		updateModelStateForUndoRedo();
	}

	// Refresh the view and send all messages
	refreshAllViews();

	enableQueuingHttpRequests(false);
}

void Model::removeAllNonTemplateEntities()
{
	DataStorageAPI::DocumentAccessBase docBase("Projects", DataBase::instance().getCollectionName());

	auto deleteDoc = bsoncxx::builder::stream::document{}
		<< "SchemaType" << bsoncxx::builder::stream::open_document << "$ne" << "DefaultTemplate"
		<< bsoncxx::builder::stream::close_document << bsoncxx::builder::stream::finalize;

	docBase.DeleteDocuments(std::move(deleteDoc));
}

void Model::updateModelStateForUndoRedo()
{
	// Loop through all entities of the current model and check whether they are part of the model state and up-to-date
	std::list<ot::UID> removeFromDisplay;

	std::map<ot::UID, EntityBase *> entityMapTmp = m_entityMap;

	for (const auto& entity : entityMapTmp)
	{
		// The item might have already been deleted as a child of a previously deleted item. Therefore, we need to check
		// here if the item is still in the map before deleting it.
		if (m_entityMap.find(entity.first) == m_entityMap.end())
		{
			continue;
		}

		long long version = getStateManager()->getCurrentEntityVersion(entity.first);
		if (version == -1 || version != entity.second->getEntityStorageVersion())
		{
			// The entity is not part of the current model state or not at the right version -> delete the entity

			// Check whether we are deleting a paramter. If so, remove it from the list
			if (dynamic_cast<EntityParameter*>(entity.second) != nullptr)
			{
				removeParameter(entity.second->getName());
			}

			if (entity.second == m_entityRoot)
			{
				// We are deleting the top level entity
				for (auto child : m_entityRoot->getChildrenList())
				{
					removeFromDisplay.push_back(child->getEntityID());
				}

				delete entity.second;
				m_entityRoot = nullptr;
			}
			else
			{
				removeFromDisplay.push_back(entity.second->getEntityID());

				removeEntityFromMap(entity.second, true, true);

				delete entity.second;
			}
		}
	}
	
	Application::instance()->getNotifier()->setTreeStateRecording(m_visualizationModelID, true);

	removeShapesFromVisualization(removeFromDisplay);

	if (m_entityMap.empty())
	{
		// We need to reload the entire project
		projectOpen();

		//createVisualizationItems();

		m_entityRoot->addVisualizationNodes();
	}
	else
	{
		// Load all entities which are new in the model state and not part of the model yet
		std::list<ot::UID> topologyEntitiesLeft;
		getStateManager()->getListOfTopologyEntities(topologyEntitiesLeft);

		// Now we check, which of the entities has not been loaded yet
		std::list<ot::UID> prefetchIds;
		for (auto entity : topologyEntitiesLeft)
		{
			if (m_entityMap.count(entity) == 0)
			{
				// This entity is currenty not loaded
				prefetchIds.push_back(entity);
			}
		}

		// Prefetch all entities which are needed below
		prefetchDocumentsFromStorage(prefetchIds);

		if (m_entityMap.empty()) {
			OT_LOG_E("Entity map is empty after initialization");
		}

		do
		{
			std::list<ot::UID> topologyEntities = topologyEntitiesLeft;
			topologyEntitiesLeft.clear();

			for (auto entity : topologyEntities)
			{
				if (entity != 0 && m_entityMap.count(entity) == 0)
				{
					// This entity needs to be loaded

					ot::UID parentID = getStateManager()->getCurrentEntityParent(entity);
					if (parentID != 0 && getStateManager()->getCurrentEntityVersion(parentID) != -1)
					{
						if (m_entityMap.count(parentID) == 0)
						{
							// The parent of the current entity has not been loaded yet -> we need to repeat once the parent is loaded
							topologyEntitiesLeft.push_back(entity);
						}
						else
						{
							EntityBase *parentEntity = getEntityByID(parentID);

							if (m_entityMap.empty()) {
								OT_LOG_E("Entity map is empty before reading entity");
							}

							EntityBase *newEntity = readEntityFromEntityID(parentEntity, entity, m_entityMap);
							if(newEntity != nullptr) 
							{
								newEntity->addVisualizationNodes();

								if (dynamic_cast<EntityContainer*>(parentEntity) != nullptr)
								{
									dynamic_cast<EntityContainer*>(parentEntity)->addChild(newEntity);
								}

								// Check whether we are adding a parameter. If so, add it to the map
								if (dynamic_cast<EntityParameter*>(newEntity) != nullptr)
								{
									EntityParameter *parameter = dynamic_cast<EntityParameter*>(newEntity);
									setParameter(parameter->getName(), parameter->getNumericValue(), parameter);
								}

								if (m_entityMap.empty()) {
									OT_LOG_E("Entity map is empty after reading entity");
								}
							}
							else
							{
								OT_LOG_W("Failed to read entity during undo/redo operation");
							}
						}
					}
					else
					{
						if (parentID == 0) {
							// This should not happen
							OT_LOG_E("The top level ID affected by an undo operation");
						}
					}
				}
			}
		} while (!topologyEntitiesLeft.empty());
	}

	// Clear the whole m_viewBlockConnectionsMap to ensure that no remove is missed and that the map is filled up correctly
	Application::instance()->getBlockHandler().clearMap();
	// Now reset the modified flag for all entities and the model itself
	for (auto entity : m_entityMap)
	{
		entity.second->resetModified();

		// Need to process all entities to ensure that the map is being filled up after the removing of entities
		Application::instance()->getBlockHandler().processEntity(entity.second);
	}

	// Get information about the active coordinate system
	determineActiveCoordinateSystem();

	resetModified();
	updateUndoRedoStatus();
	setActiveVersionTreeState();

	Application::instance()->getNotifier()->setTreeStateRecording(m_visualizationModelID, false);
}

void Model::hideEntities(std::list<ot::UID> &hiddenEntityIDs)
{
	if (m_visualizationModelID != 0)
	{
		Application::instance()->getNotifier()->hideEntities(m_visualizationModelID, hiddenEntityIDs);
	}
}

void Model::loadDefaultMaterials()
{
	std::string error = TemplateDefaultManager::getTemplateDefaultManager()->loadDefaultMaterials();

	if (!error.empty())
	{
		Application::instance()->getNotifier()->displayMessage(error);
	}

	for (auto material : TemplateDefaultManager::getTemplateDefaultManager()->getDefaultMaterials())
	{
		std::string materialName = getMaterialRootName() + "/" + material.first;

		
		EntityMaterial *materialItem =  MaterialHandler::createNewMaterial(materialName);

		for (auto prop : material.second)
		{
			std::string propertyName = prop.first;
			DefaultValue propertyValue = prop.second;

			EntityPropertiesBase *prop = materialItem->getProperties().getProperty(propertyName);

			if (prop == nullptr)
			{
				Application::instance()->getNotifier()->displayMessage("ERROR: Invalid property for material:" + materialName + ", property: " + propertyName + "\n");
				continue;
			}
		
			switch (propertyValue.type)
			{
			case DefaultValue::BOOL:
			{
				EntityPropertiesBoolean *boolProp = dynamic_cast<EntityPropertiesBoolean *>(prop);
				if (boolProp == nullptr)
				{
					Application::instance()->getNotifier()->displayMessage("ERROR: Incorrect data type for material:" + materialName + ", property: " + propertyName + "\n");
				}
				else
				{
					boolProp->setValue(propertyValue.b);
				}
			}
			break;
			case DefaultValue::DOUBLE:
			{
				EntityPropertiesDouble *doubleProp = dynamic_cast<EntityPropertiesDouble *>(prop);
				if (doubleProp == nullptr)
				{
					Application::instance()->getNotifier()->displayMessage("ERROR: Incorrect data type for material:" + materialName + ", property: " + propertyName + "\n");
				}
				else
				{
					doubleProp->setValue(propertyValue.d);
				}
			}
			break;
			case DefaultValue::STRING:
			{
				EntityPropertiesString *stringProp = dynamic_cast<EntityPropertiesString *>(prop);
				if (stringProp == nullptr)
				{
					EntityPropertiesSelection *selProp = dynamic_cast<EntityPropertiesSelection *>(prop);

					if (selProp == nullptr)
					{
						Application::instance()->getNotifier()->displayMessage("ERROR: Incorrect data type for material:" + materialName + ", property: " + propertyName + "\n");
					}
					else
					{
						selProp->setValue(propertyValue.s);
					}
				}
				else
				{
					stringProp->setValue(propertyValue.s);
				}
			}
			break;
			case DefaultValue::LONG:
			{
				EntityPropertiesInteger *intProp = dynamic_cast<EntityPropertiesInteger *>(prop);
				if (intProp == nullptr)
				{
					Application::instance()->getNotifier()->displayMessage("ERROR: Incorrect data type for material:" + materialName + ", property: " + propertyName + "\n");
				}
				else
				{
					intProp->setValue(propertyValue.l);
				}
			}
			break;
			case DefaultValue::COLOR:
			{
				EntityPropertiesColor *colorProp = dynamic_cast<EntityPropertiesColor *>(prop);
				if (colorProp == nullptr)
				{
					Application::instance()->getNotifier()->displayMessage("ERROR: Incorrect data type for material:" + materialName + ", property: " + propertyName + "\n");
				}
				else
				{
					colorProp->setColorRGB(propertyValue.c[0], propertyValue.c[1], propertyValue.c[2]);
				}
			}
			break;
			default:
				assert(0); // Unknown property type
			}
		}
	}
}

std::string Model::checkParentUpdates(std::list<ot::UID> &modifiedEntities)
{
	std::list<ot::UID> affectedParentList;
	std::map<ot::UID, bool> affectedParentMap;

	// First, we build a unique list of all parent geometry entities which need to be updated.
	// Here we consider only one level up, since we will then update their parents in a second round.
	for (auto entityID : modifiedEntities)
	{
		EntityBase *entity = getEntityByID(entityID);
		assert(entity != nullptr);

		EntityBase *parent = entity->getParent();
		if (parent != nullptr)
		{
			if (dynamic_cast<EntityGeometry *>(parent) != nullptr)
			{
				// this is a geometry entity as parent of the updated entity -> needs to be updated

				if (affectedParentMap.count(parent->getEntityID()) != 0)
				{
					// We only need to add each entity once
					affectedParentList.remove(parent->getEntityID());
				}

				affectedParentList.push_back(parent->getEntityID());
				affectedParentMap[parent->getEntityID()] = true;
			}
		}
	}

	// Now we send the update message to the Modeling Service
	std::list<ot::UID> entityIDs;
	std::list<ot::UID> entityVersions;
	std::list<ot::UID> entityInfoIDList;
	std::list<ot::UID> entityInfoVersionList;

	for (auto entityID : affectedParentList)
	{
		EntityGeometry *entity = dynamic_cast<EntityGeometry *>(getEntityByID(entityID));
		assert(entity != nullptr);

		if (entity != nullptr)
		{
			entityIDs.push_back(entity->getEntityID());
			entityVersions.push_back(entity->getEntityStorageVersion());
		}

		determineIDandVersionForEntityWithChildren(entity, entityInfoIDList, entityInfoVersionList);
	}

	if (affectedParentList.empty())
	{
		// No further update is required. Refresh selection
		Application::instance()->getNotifier()->refreshSelection(m_visualizationModelID);
		return "";
	}

	ot::JsonDocument notify;
	notify.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_ParentNeedsUpdate, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityIDList, ot::JsonArray(entityIDs, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityVersionList, ot::JsonArray(entityVersions, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityInfoID, ot::JsonArray(entityInfoIDList, notify.GetAllocator()), notify.GetAllocator());
	notify.AddMember(OT_ACTION_PARAM_MODEL_EntityInfoVersion, ot::JsonArray(entityInfoVersionList, notify.GetAllocator()), notify.GetAllocator());

	return notify.toJson();
}

int Model::getServiceID()
{
	return Application::instance()->getServiceID();
}

int Model::getSessionCount()
{
	return Application::instance()->getSessionCount();
}

ModelState * Model::getStateManager()
{
	if (m_stateManager == nullptr) {
		m_stateManager = new ModelState(getSessionCount(), static_cast<unsigned int>(getServiceID()));
	}
	return m_stateManager;
}

void Model::setStateMangager(ModelState* state)
{
	m_entityMap.clear();

	m_stateManager = state;
	if (!m_stateManager->openProject())
	{
		OT_LOG_E("Failed to open project in model state manager");
	}

	auto doc = bsoncxx::builder::basic::document{};

	if (!GetDocumentFromEntityID(0, doc))
	{
		displayMessage("ERROR: Unable to read most recent model from storage: " + m_projectName + "\n");
		return;
	}

	auto doc_view = doc.view()["Found"].get_document().view();

	ot::UID schemaVersion = (ot::UID)DataBase::getIntFromView(doc_view, "SchemaVersion_Model");
	assert(schemaVersion == 2);

	long long entityRootId = doc_view["entityRoot"].get_int64();
	setModelStorageVersion((ot::UID)DataBase::getIntFromView(doc_view, "Version"));
	
	std::list<ot::UID> prefetchIds;
	getStateManager()->getListOfTopologyEntities(prefetchIds);
	OT_LOG_D("Loading entities of model state.");
	prefetchDocumentsFromStorage(prefetchIds);
	OT_LOG_D("Building model state.");
	// Now read the root entity (this will implicitly also recursively load all other subentities as well
	if (entityRootId != -1)
	{
		m_entityRoot = dynamic_cast<EntityContainer*>(readEntityFromEntityID(nullptr, entityRootId, m_entityMap));
	}
}

void Model::determineIDandVersionForEntityWithChildren(EntityBase *entity, std::list<ot::UID> &entityInfoIDList, std::list<ot::UID> &entityInfoVersionList)
{	
	entityInfoIDList.push_back(entity->getEntityID());
	entityInfoVersionList.push_back(getStateManager()->getCurrentEntityVersion(entity->getEntityID()));

	EntityGeometry *geometryEntity = dynamic_cast<EntityGeometry *>(entity);

	if (geometryEntity != nullptr)
	{
		entityInfoIDList.push_back(geometryEntity->getBrepStorageObjectID());
		entityInfoVersionList.push_back(getStateManager()->getCurrentEntityVersion(geometryEntity->getBrepStorageObjectID()));

		entityInfoIDList.push_back(geometryEntity->getFacetsStorageObjectID());
		entityInfoVersionList.push_back(getStateManager()->getCurrentEntityVersion(geometryEntity->getFacetsStorageObjectID()));
	}

	EntityContainer *containerEntity = dynamic_cast<EntityContainer *>(entity);

	if (containerEntity != nullptr)
	{
		for (auto child : containerEntity->getChildrenList())
		{
			determineIDandVersionForEntityWithChildren(child, entityInfoIDList, entityInfoVersionList);
		}
	}
}

void Model::determineActiveCoordinateSystem()
{
	EntityContainer* container = dynamic_cast<EntityContainer*>(findEntityFromName(getCoordinateSystemsRootName()));
	if (container != nullptr)
	{
		std::list<ot::UID> csList;
		getIDsOfFolderItemsOfType(container, "EntityCoordinateSystem", true, csList);

		std::string activeCoordinateSystem;

		for (auto& item : csList)
		{
			EntityCoordinateSystem* csItem = dynamic_cast<EntityCoordinateSystem*>(getEntityByID(item));
			if (csItem->getActive()) activeCoordinateSystem = csItem->getName();
		}

		ot::JsonDocument doc;
		doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_ActivateCS, doc.GetAllocator()), doc.GetAllocator());
		doc.AddMember(OT_ACTION_PARAM_ObjectName, ot::JsonString(activeCoordinateSystem, doc.GetAllocator()), doc.GetAllocator());

		std::string response;
		Application::instance()->sendMessage(false, OT_INFO_SERVICE_TYPE_ModelingService, doc, response);
	}
}
