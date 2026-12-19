// @otlicense
// File: BlockHandler.cpp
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

#include <stdafx.h>

// Service header
#include "Model.h"
#include "Application.h"
#include "Handler/BlockHandler.h"

// OpenTwin header
#include "OTCore/String.h"
#include "OTCore/EntityName.h"
#include "OTCore/FolderNames.h"
#include "OTCore/ContainerHelper.h"
#include "OTCore/Logging/Logger.h"
#include "OTGui/Graphics/GraphicsConnectionCfg.h"
#include "OTGui/Graphics/GraphicsItemCfgFactory.h"
#include "OTCommunication/ActionTypes.h"
#include "OTBlockEntities/EntityBlock.h"
#include "OTBlockEntities/EntityBlockConnection.h"
#include "OTBlockEntities/Pipeline/EntityBlockPython.h"
#include "OTModelEntities/Properties/PropertyHelper.h"
#include "OTModelEntities/EntityGraphicsScene.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitElement.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitConnector.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitSubCircuit.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitTerminal.h"

// std header
#include <queue>

BlockHandler::BlockHandler()
{
	m_actionHandler.connectAction(OT_ACTION_CMD_MODEL_GetGraphicsItemMap, this, &BlockHandler::handleGetGraphicsItemMap);
}

void BlockHandler::processEntity(EntityBase* _entBase) {
	if (_entBase == nullptr) {
		OT_LOG_E("EntityBase pointer is null");
		return;
	}
	
	EntityGraphicsScene* entGraphicsScene = dynamic_cast<EntityGraphicsScene*>(_entBase);
	if (entGraphicsScene) {
		addEditor(entGraphicsScene);
		return;
	}

	ot::EntityBlock* entBlock = dynamic_cast<ot::EntityBlock*>(_entBase);
	if (entBlock) {
		EntityGraphicsScene* editor = findElementGraphicsScene(entBlock->getName());
		if (!editor) {
			OT_LOG_E("Failed to determine EntityGraphicsScene for block { \"BlockID\": " + std::to_string(entBlock->getEntityID()) + " }");
			return;
		}
		addBlock(editor->getEntityID(), entBlock);
		return;
	}

	ot::EntityBlockConnection* entBlockConnection = dynamic_cast<ot::EntityBlockConnection*>(_entBase);
	if (entBlockConnection) {
		EntityGraphicsScene* editor = findElementGraphicsScene(entBlockConnection->getName());
		if (!editor) {
			OT_LOG_E("Failed to determine EntityGraphicsScene for connection { \"ConnectionID\": " + std::to_string(entBlockConnection->getEntityID()) + " }");
			return;
		}
		addConnection(editor->getEntityID(), *entBlockConnection);
		return;
	}
}

void BlockHandler::updateConnectionExplicitly(const ot::GraphicsConnectionCfg& _changedConnection, const ot::GraphicsChangeEvent& _changeEvent)
{
	if (!updateConnection(_changedConnection, _changeEvent)) {
		OT_LOG_E("Could not handle connection changed event");
		return;
	}
}

void BlockHandler::updateConnectorsExplicitly(ot::UID _blockID, std::set<std::string>& _validConnectors, ot::UID _sceneID)
{

	auto& itemMap = getOrCreateGraphicsItemMap(_sceneID);
	// Add new valid connectors
	for (const auto& connectorName : _validConnectors)
	{
		if (!itemMap.hasConnector(_blockID, connectorName))
		{
			// Connector is not present in the map, add it
			itemMap.addConnector(_blockID, connectorName);
		}
	}

	// Remove invalid connectors
	const auto& allConnectors = itemMap.getItemConnectors(_blockID);
	std::vector<std::string> connectorsToRemove;

	for (const auto& connectorPair : allConnectors)
	{
		const std::string& connectorName = connectorPair.first;
		if (_validConnectors.find(connectorName) == _validConnectors.end())
		{
			// Connector is no longer valid, mark it for removal
			connectorsToRemove.push_back(connectorName);
		}
	}

	// Remove all marked connectors
	for (const auto& connectorName : connectorsToRemove)
	{
		itemMap.removeConnector(_blockID, connectorName);
	}
}

void BlockHandler::updateItemMapWithNewConnectionCfg(ot::UID _blockID, const ot::GraphicsConnectionCfg& _changedConnection, ot::UID _sceneID)
{
	// In this function we will update the item map for the given block ID with the new connection configuration
	auto& itemMap = getOrCreateGraphicsItemMap(_sceneID);
	const auto& connectors = itemMap.getItemConnectors(_blockID);

	if(connectors.find(_changedConnection.getOriginConnectable()) != connectors.end())
	{
		itemMap.removeConnectionFromItem(_blockID, _changedConnection.getOriginConnectable(), _changedConnection.getUid());
		itemMap.addConnection(_changedConnection);
	}
	else if(connectors.find(_changedConnection.getDestinationConnectable()) != connectors.end())
	{
		itemMap.removeConnectionFromItem(_blockID, _changedConnection.getDestinationConnectable(), _changedConnection.getUid());
		itemMap.addConnection(_changedConnection);
	}
}

void BlockHandler::addConnection(ot::UID _editorId, const ot::EntityBlockConnection& _toBeAddedConnection) {
	auto& itemMap = getOrCreateGraphicsItemMap(_editorId);

	itemMap.addConnection(_toBeAddedConnection.getConnectionCfg());

	std::list<EntityBase*> entitiesToNotify;
	Model* model = Application::instance()->getModel();
	const auto cfg = _toBeAddedConnection.getConnectionCfg();
	if (cfg.getOriginUid() != ot::invalidUID) {
		EntityBase* originEntity = model->getEntityByID(cfg.getOriginUid());
		if (originEntity) {
			entitiesToNotify.push_back(originEntity);
		}
	}
	if (cfg.getDestinationUid() != ot::invalidUID) {
		EntityBase* destinationEntity = model->getEntityByID(cfg.getDestinationUid());
		if (destinationEntity) {
			entitiesToNotify.push_back(destinationEntity);
		}
	}
	notifyBlocksAboutConnectionChange(entitiesToNotify);
}

void BlockHandler::addBlock(ot::UID _editorId, const ot::EntityBlock* _block) {
	OTAssertNullptr(_block);
	auto& itemMap = getOrCreateGraphicsItemMap(_editorId);

	const auto& connectorMap = _block->getAllConnectorsByName();
	itemMap.addItem(_block->getEntityID(), ot::ContainerHelper::getKeys(connectorMap));
}

void BlockHandler::addEditor(const EntityGraphicsScene* _editor) {
	OTAssertNullptr(_editor);
	getOrCreateGraphicsItemMap(_editor->getEntityID());
}

void BlockHandler::removeFromMap(EntityBase* _entBase) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	
	if (_entBase->getEntityID() == ot::invalidUID) {
		OT_LOG_E("Invalid UID");
		return;
	}

	// Check if editor with id exists - if yes remove the whole entry
	EntityGraphicsScene* entGraphicsScene = dynamic_cast<EntityGraphicsScene*>(_entBase);
	if (entGraphicsScene) {
		m_sceneMap.erase(entGraphicsScene->getEntityID());
		return;
	}

	// Check if block with id exists - if yes remove the block with its connections
	ot::EntityBlock* entBlock = dynamic_cast<ot::EntityBlock*>(_entBase);
	if (entBlock) {
		for (auto& it : m_sceneMap)
		{
			it.second.removeItem(entBlock->getEntityID());
		}
		return;
	}

	// Check if connection with id exists - if yes remove the connection
	ot::EntityBlockConnection* entBlockConnection = dynamic_cast<ot::EntityBlockConnection*>(_entBase);
	if (entBlockConnection) {
		for (auto& it : m_sceneMap)
		{
			it.second.removeConnection(entBlockConnection->getEntityID());
		}

		const auto cfg = entBlockConnection->getConnectionCfg();
		std::list<EntityBase*> entitiesToNotify;
		if (cfg.getOriginUid() != ot::invalidUID) {
			EntityBase* originEntity = model->getEntityByID(cfg.getOriginUid());
			if (originEntity) {
				entitiesToNotify.push_back(originEntity);
			}
		}
		if (cfg.getDestinationUid() != ot::invalidUID) {
			EntityBase* destinationEntity = model->getEntityByID(cfg.getDestinationUid());
			if (destinationEntity) {
				entitiesToNotify.push_back(destinationEntity);
			}
		}

		notifyBlocksAboutConnectionChange(entitiesToNotify);
		return;
	}
}

void BlockHandler::entityRemoved(EntityBase* _entityToRemove, const std::list<EntityBase*>& _otherEntitiesToRemove) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	if (_entityToRemove->getEntityID() == ot::invalidUID) {
		OT_LOG_E("Invalid UID");
		return;
	}

	ot::EntityBlock* blockToRemove = dynamic_cast<ot::EntityBlock*>(_entityToRemove);
	if (blockToRemove) {
		// Go through all editors
		for (auto& it : m_sceneMap)
		{
			auto connections = it.second.getItemConnections(blockToRemove->getEntityID());
			for (const auto& connection : connections) {
				EntityBase* connectionEntity = model->getEntityByID(connection.getUid());
				if (!connectionEntity) {
					OT_LOG_E("EditorBlockConnections map is not sychronized with entity map { \"SceneID\": " + std::to_string(it.first) + ", \"ConnectionID\": " + std::to_string(connection.getUid()) + " }");
					continue;
				}

				// Only modify connection if the connection entity is not also removed
				if (std::find(_otherEntitiesToRemove.begin(), _otherEntitiesToRemove.end(), connectionEntity) == _otherEntitiesToRemove.end()) {
					modifyConnection(connectionEntity->getEntityID(), _entityToRemove);
				}
			}
		}

		// If a terminal block was removed, notify referencing subcircuits to refresh their terminals
		if (dynamic_cast<EntityBlockCircuitTerminal*>(blockToRemove) != nullptr) {
			notifySubcircuitsAboutTerminalChange(blockToRemove->getName());
		}
	}

	ot::EntityBlockConnection* connectionToRemove = dynamic_cast<ot::EntityBlockConnection*>(_entityToRemove);
	if (connectionToRemove)
	{
		// Notify blocks about the connection removal
		std::list<EntityBase*> entitiesToNotify;
		const auto cfg = connectionToRemove->getConnectionCfg();
		if (cfg.getOriginUid() != ot::invalidUID) {
			EntityBase* originEntity = model->getEntityByID(cfg.getOriginUid());
			if (originEntity) {
				if (std::find(_otherEntitiesToRemove.begin(), _otherEntitiesToRemove.end(), originEntity) == _otherEntitiesToRemove.end()) {
					entitiesToNotify.push_back(originEntity);
					if (!m_isMergingConnectors && dynamic_cast<ot::EntityBlockCircuitConnector*>(originEntity) != nullptr) {
						m_pendingMergeConnectorIDs.insert(originEntity->getEntityID());
					}
				}
			}
		}
		if (cfg.getDestinationUid() != ot::invalidUID) {
			EntityBase* destinationEntity = model->getEntityByID(cfg.getDestinationUid());
			if (destinationEntity) {
				if (std::find(_otherEntitiesToRemove.begin(), _otherEntitiesToRemove.end(), destinationEntity) == _otherEntitiesToRemove.end()) {
					entitiesToNotify.push_back(destinationEntity);
					if (!m_isMergingConnectors && dynamic_cast<ot::EntityBlockCircuitConnector*>(destinationEntity) != nullptr) {
						m_pendingMergeConnectorIDs.insert(destinationEntity->getEntityID());
					}
				}
			}
		}

		notifyBlocksAboutConnectionChange(entitiesToNotify);
	}
}

void BlockHandler::mergeRedundantCircuitConnectors() {
	if (m_isMergingConnectors || m_pendingMergeConnectorIDs.empty()) {
		return;
	}

	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	std::set<ot::UID> connectorIDs = std::move(m_pendingMergeConnectorIDs);
	m_pendingMergeConnectorIDs.clear();

	m_isMergingConnectors = true;
	struct MergeGuard {
		bool& flag;
		~MergeGuard() { flag = false; }
	} guard{ m_isMergingConnectors };

	struct ConnectionEndpoint {
		ot::UID uid = ot::invalidUID;
		std::string connectable;
		ot::Point2DD pos;
	};

	auto getOtherEndpoint = [](const ot::GraphicsConnectionCfg& _cfg, ot::UID _connectorID) -> ConnectionEndpoint {
		ConnectionEndpoint ep;
		if (_cfg.getOriginUid() == _connectorID) {
			ep.uid = _cfg.getDestinationUid();
			ep.connectable = _cfg.getDestinationConnectable();
			ep.pos = _cfg.getDestinationPos();
		}
		else {
			ep.uid = _cfg.getOriginUid();
			ep.connectable = _cfg.getOriginConnectable();
			ep.pos = _cfg.getOriginPos();
		}
		return ep;
	};

	for (ot::UID connectorID : connectorIDs) {
		ot::EntityBlockCircuitConnector* connectorEntity = dynamic_cast<ot::EntityBlockCircuitConnector*>(model->getEntityByID(connectorID));
		if (!connectorEntity) {
			continue;
		}

		// Find scene containing this connector
		ot::UID sceneID = ot::invalidUID;
		std::list<ot::GraphicsConnectionInfo> remainingConnections;
		for (const auto& sceneEntry : m_sceneMap) {
			if (sceneEntry.second.hasItem(connectorID)) {
				sceneID = sceneEntry.first;
				remainingConnections = sceneEntry.second.getItemConnections(connectorID);
				break;
			}
		}

		if (sceneID == ot::invalidUID) {
			continue;
		}

		EntityGraphicsScene* scene = dynamic_cast<EntityGraphicsScene*>(model->getEntityByID(sceneID));
		if (!scene) {
			continue;
		}

		// Deduplicate connection IDs in case a connection touches the connector on both ends
		std::vector<ot::UID> uniqueConnectionIDs;
		for (const auto& connInfo : remainingConnections) {
			if (std::find(uniqueConnectionIDs.begin(), uniqueConnectionIDs.end(), connInfo.getUid()) == uniqueConnectionIDs.end()) {
				uniqueConnectionIDs.push_back(connInfo.getUid());
			}
		}

		if (uniqueConnectionIDs.size() <= 1) {
			const std::list<std::string> entitiesToDelete = { connectorEntity->getName() };
			model->deleteEntitiesFromModel(entitiesToDelete, false);
			continue;
		}

		if (uniqueConnectionIDs.size() != 2) {
			continue;
		}

		ot::EntityBlockConnection* connA = dynamic_cast<ot::EntityBlockConnection*>(model->getEntityByID(uniqueConnectionIDs[0]));
		ot::EntityBlockConnection* connB = dynamic_cast<ot::EntityBlockConnection*>(model->getEntityByID(uniqueConnectionIDs[1]));
		if (!connA || !connB) {
			continue;
		}

		const ot::GraphicsConnectionCfg cfgA = connA->getConnectionCfg();
		const ot::GraphicsConnectionCfg cfgB = connB->getConnectionCfg();

		const ConnectionEndpoint endA = getOtherEndpoint(cfgA, connectorID);
		const ConnectionEndpoint endB = getOtherEndpoint(cfgB, connectorID);

		// Avoid creating a self-pin loop
		if (endA.uid != ot::invalidUID && endA.uid == endB.uid && endA.connectable == endB.connectable) {
			continue;
		}

		ot::GraphicsConnectionCfg mergedCfg = cfgA;
		mergedCfg.setUid(model->createEntityUID());
		mergedCfg.setOriginUid(endA.uid);
		mergedCfg.setOriginConnectable(endA.connectable);
		mergedCfg.setOriginPos(endA.pos);
		mergedCfg.setDestinationUid(endB.uid);
		mergedCfg.setDestinationConnectable(endB.connectable);
		mergedCfg.setDestinationPos(endB.pos);

		std::unique_ptr<ot::EntityBlockConnection> mergedEntity(new ot::EntityBlockConnection(mergedCfg.getUid(), nullptr, nullptr, nullptr));
		mergedEntity->createProperties();
		mergedEntity->setCallbackData(scene->getCallbackData());
		mergedEntity->setGraphicsPickerKey(scene->getGraphicsPickerKey());
		mergedEntity->setGraphicsScenePackageChildName(m_connectionsFolder);
		mergedEntity->setConnectionCfg(mergedCfg);
		mergedEntity->setLineShape(mergedCfg.getLineShape());

		const std::string connectionsFolder = scene->getName() + "/" + m_connectionsFolder;
		const std::list<std::string> folderContent = model->getListOfFolderItems(connectionsFolder, true);
		const std::string mergedName = ot::EntityName::createUniqueEntityName(connectionsFolder, folderContent, "Connection");
		mergedEntity->setName(mergedName);

		mergedEntity->storeToDataBase();
		ot::NewModelStateInfo modelStateInfo;
		modelStateInfo.addTopologyEntity(*mergedEntity);

		const std::list<std::string> entitiesToDelete = {
			connectorEntity->getName(),
			connA->getName(),
			connB->getName()
		};
		model->enableQueuingHttpRequests(true);
		model->deleteEntitiesFromModel(entitiesToDelete, false);

		addConnection(sceneID, *mergedEntity);
		model->addEntitiesToModel(modelStateInfo, "Merged circuit branch", false, false, true);
	}
}

void BlockHandler::collectHiddenConnectorIDs(EntityBase* _entity, std::list<ot::UID>& _targetIDs) const
{
	EntityContainer* container = dynamic_cast<EntityContainer*>(_entity);
	if (container == nullptr) {
		return;
	}

	for (EntityBase* child : container->getChildrenList()) {
		if (dynamic_cast<ot::EntityBlockCircuitConnector*>(child) != nullptr) {
			_targetIDs.push_back(child->getEntityID());
		}
		collectHiddenConnectorIDs(child, _targetIDs);
	}
}

void BlockHandler::removeConnectionIfUnsnapped(EntityGraphicsScene* _editor, ot::EntityBlockConnection* _connectionEntity, const ot::GraphicsConnectionCfg& _changedConnection) {
	const ot::GraphicsConnectionCfg currentCfg = _connectionEntity->getConnectionCfg();
	const ot::UID origin = _changedConnection.getOriginUid();
	const ot::UID destination = _changedConnection.getDestinationUid();

	for (auto& sceneIt : m_sceneMap)
	{
		if (sceneIt.first != _editor->getEntityID()) {
			continue;
		}

		if (origin == ot::invalidUID)
		{
			sceneIt.second.removeConnectionFromItem(currentCfg.getOriginUid(), currentCfg.getOriginConnectable(), _connectionEntity->getEntityID());
		}

		if (destination == ot::invalidUID)
		{
			sceneIt.second.removeConnectionFromItem(currentCfg.getDestinationUid(), currentCfg.getDestinationConnectable(), _connectionEntity->getEntityID());
		}
	}
}

void BlockHandler::clearMap() {
	m_sceneMap.clear();
}

bool BlockHandler::blockExists(ot::UID _blockID) {
	for (const auto& it : m_sceneMap)
	{
		if (it.second.hasItem(_blockID)) {
			return true;
		}
	}

	return false;
}

bool BlockHandler::blockExists(ot::UID _editorID, ot::UID _blockID) {
	auto sceneIt = m_sceneMap.find(_editorID);
	if (sceneIt == m_sceneMap.end()) {
		OT_LOG_E("Editor not found { \"EntityID\": " + std::to_string(_editorID) + " }");
		return false;
	}

	return sceneIt->second.hasItem(_blockID);
}

EntityGraphicsScene* BlockHandler::findElementGraphicsScene(const std::string& _graphicsElementName) {
	std::string parentName = ot::EntityName::getParentPath(_graphicsElementName);
	if(parentName.empty()) {
		OT_LOG_E("Could not extract root name from graphics element { \"Name\": \"" + _graphicsElementName + "\" }");
		return nullptr;
	}
	EntityBase* editorBase = Application::instance()->getModel()->findEntityFromName(parentName);
	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(editorBase);
	if(!editor){
		editor = findElementGraphicsScene(parentName);
	}
	return editor;
}

void BlockHandler::getDebugInformation(ot::JsonObject& _object, ot::JsonAllocator& _allocator) const {
	using namespace ot;
	JsonArray sceneArr;
	for (const auto& it : m_sceneMap) {
		JsonObject viewObj;
		viewObj.AddMember("ViewID", it.first, _allocator);
		JsonObject mapObj;
		it.second.addToJsonObject(mapObj, _allocator);
		viewObj.AddMember("Map", mapObj, _allocator);
		sceneArr.PushBack(viewObj, _allocator);
	}
	_object.AddMember("SceneMap", sceneArr, _allocator);
}

const ot::GraphicsItemMap* BlockHandler::getGraphicsItemMap(ot::UID _editorID)
{
	auto it = m_sceneMap.find(_editorID);
	if (it != m_sceneMap.end()) {
		return &it->second;
	}
	else {
		OT_LOG_E("Editor not found { \"EntityID\": " + std::to_string(_editorID) + " }");
		return nullptr;
	}
}

const ot::GraphicsItemMap* BlockHandler::getGraphicsItemMap(const std::string& _editorEntityName)
{
	EntityBase* editorBase = Application::instance()->getModel()->findEntityFromName(_editorEntityName);
	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(editorBase);
	if (!editor) {
		OT_LOG_E("Editor not found { \"Name\": \"" + _editorEntityName + "\" }");
		return nullptr;
	}
	return getGraphicsItemMap(editor->getEntityID());
}

void BlockHandler::notifySubcircuitsAboutCircuitChange(const std::string& _circuitSceneName)
{
	Model* model = Application::instance()->getModel();
	if (!model) return;

	std::string targetCircuitName = _circuitSceneName;
	if (targetCircuitName.rfind("Circuits/", 0) != 0) {
		targetCircuitName = "Circuits/" + targetCircuitName;
	}

	std::vector<ot::UID> subcircuitsToRefresh;

	for (const auto& it : model->getAllEntitiesByUID())
	{
		EntityBlockCircuitSubcircuit* subcircuit = dynamic_cast<EntityBlockCircuitSubcircuit*>(it.second);
		if (subcircuit)
		{
			std::string subcircuitRef = subcircuit->getSubcircuitName();
			if (!subcircuitRef.empty() && subcircuitRef.rfind("Circuits/", 0) != 0) {
				subcircuitRef = "Circuits/" + subcircuitRef;
			}

			if (subcircuitRef == targetCircuitName)
			{
				subcircuitsToRefresh.push_back(subcircuit->getEntityID());
			}
		}
	}

	// Request visualization update for referencing subcircuit blocks using GraphicsItemVisualiser
	for (ot::UID subcircuitID : subcircuitsToRefresh)
	{
		model->requestVisualisationIfNeeded(subcircuitID);
	}
}

void BlockHandler::notifySubcircuitsAboutTerminalChange(const std::string& _terminalEntityName)
{
	EntityGraphicsScene* scene = findElementGraphicsScene(_terminalEntityName);
	if (scene) {
		notifySubcircuitsAboutCircuitChange(scene->getName());
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Callbacks

ot::ReturnMessage BlockHandler::handleGetGraphicsItemMap(ot::JsonDocument& _requestDocument)
{
	ot::ReturnMessage result;
	
	ot::UID editorId = ot::invalidUID;
	if (_requestDocument.HasMember(OT_ACTION_PARAM_NAME))
	{
		std::string editorName = ot::json::getString(_requestDocument, OT_ACTION_PARAM_NAME);

		EntityBase* editorBase = Application::instance()->getModel()->findEntityFromName(editorName);
		EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(editorBase);
		if (!editor) {
			OT_LOG_E("Editor not found { \"Name\": \"" + editorName + "\" }");
			result = "Could not find editor for provided name";
			result = ot::ReturnMessage::Failed;
			return result;
		}

		editorId = editor->getEntityID();
	}
	else if (_requestDocument.HasMember(OT_ACTION_PARAM_UID))
	{
		editorId = ot::json::getUInt64(_requestDocument, OT_ACTION_PARAM_UID);
	}
	else
	{
		OT_LOG_E("No editor identifier provided in request");
		result = "No editor identifier provided in request";
		result = ot::ReturnMessage::Failed;
		return result;
	}

	const ot::GraphicsItemMap* itemMap = getGraphicsItemMap(editorId);
	if (itemMap)
	{
		ot::JsonDocument doc;
		itemMap->addToJsonObject(doc, doc.GetAllocator());
		result = doc.toJson();
		result = ot::ReturnMessage::Ok;
	}
	else {
		OT_LOG_E("Editor not found { \"EntityID\": " + std::to_string(editorId) + " }");
		result = "Could not find editor for provided ID";
		result = ot::ReturnMessage::Failed;
	}

	return result;
}

ot::ReturnMessage BlockHandler::graphicsItemRequested(const ot::GraphicsItemDropEvent& _eventData) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(model->findEntityFromName(_eventData.getEditorName()));
	if (!editor) {
		OT_LOG_E("Could not find graphics editor entity { \"ViewName\": \"" + _eventData.getEditorName() + "\" }");
		return ot::ReturnMessage::Failed;
	}

	// Check if any service wants to handle this change
	if (!_eventData.isEventFlagSet(ot::GuiEvent::ForceHandle)) {
		std::list<std::string> handlingServices = editor->getServicesForCallback(EntityBase::Callback::DataHandle);
		if (!handlingServices.empty()) {
			ot::GraphicsItemDropEvent fwdEvent(_eventData);
			fwdEvent.setForwarding();
			ot::JsonDocument doc = ot::GraphicsActionHandler::createItemRequestedDocument(fwdEvent);
			Application::instance()->sendMessageAsync(true, handlingServices, doc);
			return ot::ReturnMessage::Ok;
		}
	}

	ot::NewModelStateInfo modelStateInfo;

	std::shared_ptr<ot::EntityBlock> createdBlock = createBlockEntity(editor, _eventData.getScenePos(), _eventData.getItemName(), modelStateInfo);
	if (createdBlock == nullptr) {
		OT_LOG_E("Could not create block entity { \"BlockName\": \"" + _eventData.getItemName() + "\" }");
		return ot::ReturnMessage::Failed;
	}

	// Add the created block to the model
	model->addEntitiesToModel(modelStateInfo, "Added block", true, true, true);

	// If a terminal block was added to a circuit scene, notify any referencing subcircuits
	if (dynamic_cast<EntityBlockCircuitTerminal*>(createdBlock.get()) != nullptr) {
		notifySubcircuitsAboutCircuitChange(editor->getName());
	}

	// Check if any service wants to be notified about this change
	if (!_eventData.isEventFlagSet(ot::GuiEvent::IgnoreNotify)) {
		std::list<std::string> notifyServices = createdBlock->getServicesForCallback(EntityBase::Callback::DataNotify);
		if (!notifyServices.empty()) {
			ot::GraphicsItemDropEvent fwdEvent(_eventData);
			fwdEvent.setForwarding();
			ot::JsonDocument doc = ot::GraphicsActionHandler::createItemRequestedDocument(fwdEvent);
			Application::instance()->sendMessageAsync(false, notifyServices, doc);
		}
	}

	return ot::ReturnMessage::Ok;
}

ot::ReturnMessage BlockHandler::graphicsItemClicked(const ot::GraphicsClickEvent& _eventData)
{
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	ot::GraphicsClickEvent fwdEvent(_eventData);
	fwdEvent.setForwarding();

	const ot::JsonDocument fwdDoc = ot::GraphicsActionHandler::createItemClickedDocument(fwdEvent);

	ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(model->getEntityByID(_eventData.getItemUid()));
	if (!block)
	{
		OT_LOG_E("Could not find block entity { \"UID\": " + std::to_string(_eventData.getItemUid()) + " }");
		return ot::ReturnMessage::Failed;
	}

	if (!_eventData.isEventFlagSet(ot::GuiEvent::ForceHandle))
	{
		std::list<std::string> handlingServices = block->getServicesForCallback(EntityBase::Callback::DataHandle);
		if (!handlingServices.empty())
		{
			Application::instance()->sendMessageAsync(true, handlingServices, fwdDoc);
			return ot::ReturnMessage::Ok;
		}
	}

	if (!_eventData.isEventFlagSet(ot::GuiEvent::IgnoreNotify))
	{
		std::list<std::string> notifyServices = block->getServicesForCallback(EntityBase::Callback::DataNotify);
		if (!notifyServices.empty())
		{
			Application::instance()->sendMessageAsync(false, notifyServices, fwdDoc);
		}
	}

	return ot::ReturnMessage::Ok;
}

ot::ReturnMessage BlockHandler::graphicsItemDoubleClicked(const ot::GraphicsDoubleClickEvent& _eventData) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	ot::GraphicsDoubleClickEvent fwdEvent(_eventData);
	fwdEvent.setForwarding();

	const ot::JsonDocument fwdDoc = ot::GraphicsActionHandler::createItemDoubleClickedDocument(fwdEvent);

	ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(model->getEntityByID(_eventData.getItemUid()));
	if (!block) {
		OT_LOG_E("Could not find block entity { \"UID\": " + std::to_string(_eventData.getItemUid()) + " }");
		return ot::ReturnMessage::Failed;
	}

	if (!_eventData.isEventFlagSet(ot::GuiEvent::ForceHandle)) {
		std::list<std::string> handlingServices = block->getServicesForCallback(EntityBase::Callback::DataHandle);
		if (!handlingServices.empty()) {
			Application::instance()->sendMessageAsync(true, handlingServices, fwdDoc);
			return ot::ReturnMessage::Ok;
		}
	}

	if (!_eventData.isEventFlagSet(ot::GuiEvent::IgnoreNotify)) {
		std::list<std::string> notifyServices = block->getServicesForCallback(EntityBase::Callback::DataNotify);
		if (!notifyServices.empty()) {
			Application::instance()->sendMessageAsync(false, notifyServices, fwdDoc);
		}
	}

	return ot::ReturnMessage::Ok;
}

ot::ReturnMessage BlockHandler::graphicsConnectionRequested(const ot::GraphicsConnectionDropEvent& _eventData) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	std::string viewName = _eventData.getEditorName();

	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(model->findEntityFromName(viewName));
	if (!editor) {
		OT_LOG_E("Could not find graphics editor entity { \"ViewName\": \"" + viewName + "\" }");
		return ot::ReturnMessage::Failed;
	}

	// Check if any service wants to handle this change
	if (!_eventData.isEventFlagSet(ot::GuiEvent::ForceHandle)) {
		std::list<std::string> handlingServices = editor->getServicesForCallback(EntityBase::Callback::DataHandle);
		if (!handlingServices.empty()) {
			ot::GraphicsConnectionDropEvent fwdEvent(_eventData);
			fwdEvent.setForwarding();
			const ot::JsonDocument doc = ot::GraphicsActionHandler::createConnectionRequestedDocument(fwdEvent);
			Application::instance()->sendMessageAsync(true, handlingServices, doc);
			return ot::ReturnMessage::Ok;
		}
	}

	// Ensure that both origin and destination are set
	if (!_eventData.getConnectionCfg().hasOrigin() || !_eventData.getConnectionCfg().hasDestination()) {
		OT_LOG_D("Ignoring connection request, no origin or destination entity set");
		return ot::ReturnMessage::Ok;
	}

	// Get origin and destination entities
	EntityBase* originEntityBase = model->getEntityByID(_eventData.getConnectionCfg().getOriginUid());
	if (!originEntityBase) {
		OT_LOG_E("Could not find origin entity for connection { \"OriginUID\": " + std::to_string(_eventData.getConnectionCfg().getOriginUid()) + " }");
		return ot::ReturnMessage::Failed;
	}

	EntityBase* destinationEntityBase = model->getEntityByID(_eventData.getConnectionCfg().getDestinationUid());
	if (!destinationEntityBase) {
		OT_LOG_E("Could not find destination entity for connection { \"DestinationUID\": " + std::to_string(_eventData.getConnectionCfg().getDestinationUid()) + " }");
		return ot::ReturnMessage::Failed;
	}

	// Check connection type
	ot::EntityBlockConnection* originConnection = dynamic_cast<ot::EntityBlockConnection*>(originEntityBase);
	if (originConnection)
	{
		ot::EntityBlockConnection* destinationConnection = dynamic_cast<ot::EntityBlockConnection*>(destinationEntityBase);
		if (destinationConnection) {
			// Conenction to connection
			OT_LOG_W("Connection to connection not supported yet");
		}
		else {
			// Block to connection (reversed)
			ot::EntityBlock* destinationBlock = dynamic_cast<ot::EntityBlock*>(destinationEntityBase);
			if (!destinationBlock) {
				OT_LOG_E("Could not cast to EntityBlock { \"EntityUID\": " + std::to_string(destinationEntityBase->getEntityID()) + "\" }");
				return ot::ReturnMessage::Failed;
			}
			if (!createBlockToConnectionConnection(editor, destinationBlock, originConnection, _eventData, true)) {
				OT_LOG_E("Could not handle block to connection (reversed) connection");
				return ot::ReturnMessage::Failed;
			}
		}
	}
	else {
		ot::EntityBlock* originBlock = dynamic_cast<ot::EntityBlock*>(originEntityBase);
		if (!originBlock) {
			OT_LOG_E("Could not cast to EntityBlock { \"EntityUID\": " + std::to_string(originEntityBase->getEntityID()) + "\" }");
			return ot::ReturnMessage::Failed;
		}

		ot::EntityBlockConnection* destinationConnection = dynamic_cast<ot::EntityBlockConnection*>(destinationEntityBase);
		if (destinationConnection) {
			// Block to connection
			if (!createBlockToConnectionConnection(editor, originBlock, destinationConnection, _eventData, false)) {
				OT_LOG_E("Could not handle block to connection connection");
				return ot::ReturnMessage::Failed;
			}
		}
		else {
			// Block to block
			ot::EntityBlock* destinationBlock = dynamic_cast<ot::EntityBlock*>(destinationEntityBase);
			if (!destinationBlock) {
				OT_LOG_E("Could not cast to EntityBlock { \"EntityUID\": " + std::to_string(destinationEntityBase->getEntityID()) + "\" }");
				return ot::ReturnMessage::Failed;
			}
			if (!createBlockToBlockConnection( editor, originBlock, destinationBlock, _eventData)) {
				OT_LOG_E("Could not handle block to block connection");
				return ot::ReturnMessage::Failed;
			}
		}
	}

	// Check if any service wants to be notified about this change
	if (!_eventData.isEventFlagSet(ot::GuiEvent::IgnoreNotify)) {
		std::list<std::string> notifyServices = editor->getServicesForCallback(EntityBase::Callback::DataNotify);
		if (!notifyServices.empty()) {
			ot::GraphicsConnectionDropEvent fwdEvent(_eventData);
			fwdEvent.setForwarding();
			const ot::JsonDocument doc = ot::GraphicsActionHandler::createConnectionRequestedDocument(fwdEvent);
			Application::instance()->sendMessageAsync(false, notifyServices, doc);
		}
	}
	
	return ot::ReturnMessage::Ok;
}

ot::ReturnMessage BlockHandler::graphicsChangeEvent(const ot::GraphicsChangeEvent& _changeEvent) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);


	std::string viewName = _changeEvent.getEditorName();

	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(model->findEntityFromName(viewName));
	if (!editor) {
		OT_LOG_E("Could not find graphics editor entity { \"ViewName\": \"" + viewName + "\" }");
		return ot::ReturnMessage::Failed;
	}

	// Check if any service wants to handle this change
	if (!_changeEvent.isEventFlagSet(ot::GuiEvent::ForceHandle)) {
		std::list<std::string> handlingServices = editor->getServicesForCallback(EntityBase::Callback::DataHandle);
		if (!handlingServices.empty()) {
			ot::GraphicsChangeEvent fwdEvent(_changeEvent);
			fwdEvent.setForwarding();
			ot::JsonDocument doc = ot::GraphicsActionHandler::createChangeEventDocument(fwdEvent);
			Application::instance()->sendMessageAsync(true, handlingServices, doc);
			return ot::ReturnMessage::Ok;
		}
	}

	// Fist handle the block changed requests
	const std::list<ot::GraphicsItemCfg*>& changedItems = _changeEvent.getChangedItems();
	if (!changedItems.empty()) {
		for (const ot::GraphicsItemCfg* item : changedItems) {
			OTAssertNullptr(item);
			if (!updateBlock(item, _changeEvent)) {
				OT_LOG_E("Could not handle block changed event");
				return ot::ReturnMessage::Failed;
			}
		}
	}

	// Now handle the connection changed requests
   const std::list<ot::GraphicsConnectionCfg>& changedConnections = _changeEvent.getChangedConnections();
	if(!changedConnections.empty()) {
		for(const ot::GraphicsConnectionCfg& connectionCfg : changedConnections) {
			if(!updateConnection(connectionCfg, _changeEvent)) {
				OT_LOG_E("Could not handle connection changed event");
				return ot::ReturnMessage::Failed;
			}
		}
	}

	// Now handle the snap requests
	const std::list<ot::GraphicsChangeEvent::SnapInfo>& snapInfos = _changeEvent.getSnapInfos();
	if(!snapInfos.empty()) {
		ot::NewModelStateInfo modelStateInfo;
		std::set<ot::EntityBlockConnection*> processedConnections;
		ot::GraphicsConnectionCfg connectionCfg;
		for (const ot::GraphicsChangeEvent::SnapInfo& snapInfo : snapInfos) {
			if (!snapConnection(editor, snapInfo, connectionCfg, processedConnections)) {
				OT_LOG_E("Could not handle snap event");
				return ot::ReturnMessage::Failed;
			}
		}

		for (ot::EntityBlockConnection* conn : processedConnections) {
			conn->storeToDataBase();
			modelStateInfo.addTopologyEntity(*conn);
		}
		model->addEntitiesToModel(modelStateInfo, "Snapped connections", false, false, true);
	}

	mergeRedundantCircuitConnectors();

	model->setModified();
	model->modelChangeOperationCompleted("Items and connections changed");

	// Check if any service wants to be notified about this change
	if (!_changeEvent.isEventFlagSet(ot::GuiEvent::IgnoreNotify)) {
		std::list<std::string> notifyServices = editor->getServicesForCallback(EntityBase::Callback::DataNotify);
		if (!notifyServices.empty()) {
			ot::GraphicsChangeEvent fwdEvent(_changeEvent);
			fwdEvent.setForwarding();
			ot::JsonDocument doc = ot::GraphicsActionHandler::createChangeEventDocument(fwdEvent);
			Application::instance()->sendMessageAsync(false, notifyServices, doc);
		}
	}

	return ot::ReturnMessage::Ok;
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private: Helper

bool BlockHandler::createBlockToBlockConnection(EntityGraphicsScene* _scene, ot::EntityBlock* _originBlock, ot::EntityBlock* _destinationBlock, const ot::GraphicsConnectionDropEvent& _eventData) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	ot::NewModelStateInfo modelStateInfo;
	std::list<bool> forceVis;

	// Get connectionCfg
	ot::GraphicsConnectionCfg connection = _eventData.getConnectionCfg();
	
	if (_originBlock->getClassName() == ot::EntityBlockCircuitConnector::className() ||
		_destinationBlock->getClassName() == ot::EntityBlockCircuitConnector::className()) {

		// EntityBlockCircuitConnector uses BasicGraphicsIntersectionItem where the entire item is connectable
		// (ItemIsConnectable flag). It has no registered connectors in m_connectorsByName, so we only validate
		// the connector type of the non-connector block (if it has registered connectors).
		// The circuit connector itself acts as a junction point and accepts any connection direction.

		ot::EntityBlock* nonConnectorBlock = nullptr;
		std::string nonConnectorConnectable;

		if (_originBlock->getClassName() != ot::EntityBlockCircuitConnector::className()) {
			nonConnectorBlock = _originBlock;
			nonConnectorConnectable = connection.getOriginConnectable();
		}
		else if (_destinationBlock->getClassName() != ot::EntityBlockCircuitConnector::className()) {
			nonConnectorBlock = _destinationBlock;
			nonConnectorConnectable = connection.getDestinationConnectable();
		}
		// If both are circuit connectors, no validation needed - just allow the connection.

		if (nonConnectorBlock) {
			auto connectorIt = nonConnectorBlock->getAllConnectorsByName().find(nonConnectorConnectable);
			if (connectorIt == nonConnectorBlock->getAllConnectorsByName().end()) {
				OT_LOG_E("Could not find connector for connection on non-connector block { \"BlockID\": " + std::to_string(nonConnectorBlock->getEntityID()) + ", \"Connectable\": \"" + nonConnectorConnectable + "\" }");
				return false;
			}
		}
	}
	
	ot::EntityName::NamingBehavior connectionNaming;
	connection.setUid(model->createEntityUID());
	std::unique_ptr<ot::EntityBlockConnection> createdConnection = createConnection(_scene, _originBlock, connection, connectionNaming, false, modelStateInfo);
	
	if (createdConnection) {
		// Add the created connection to the model
		model->addEntitiesToModel(modelStateInfo, "Added Connection", true, true, true);

		return true;
	}
	else {
		return false;
	}
}

bool BlockHandler::createBlockToConnectionConnection(EntityGraphicsScene* _scene, ot::EntityBlock* _originBlock, ot::EntityBlockConnection* _destinationConnection, const ot::GraphicsConnectionDropEvent& _eventData, bool _connectionReversed) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	// Ensure connection on connection is allowed
	if (!_scene->getSceneFlags().has(EntityGraphicsScene::AllowConnectionsOnConnections)) {
		return true; // Ingore processing but return success
	}

	// Here I want to get all block/connection entities
	std::map<ot::UID, ot::EntityBlock*> blockEntities;
	std::map<ot::UID, ot::EntityBlockConnection*> connectionEntities;
	std::list<std::string> entitiesToDelete;
	std::list<ot::GraphicsConnectionCfg> newConnections;

	std::queue<std::pair<std::string, ot::EntityBlock*>> connectedElements;
	auto blocks = model->getListOfFolderItems(_scene->getName(), true);
	auto connections = model->getListOfFolderItems(_scene->getName() + "/" + m_connectionsFolder, true);

	for (auto& block : blocks) {
		EntityBase* baseEntity = model->findEntityFromName(block);
		if (!baseEntity) {
			OT_LOG_E("Could not find block entity { \"Name\": \"" + block + "\" }");
			return false;
		}
		ot::EntityBlock* blockEntity = dynamic_cast<ot::EntityBlock*>(baseEntity);
		if (!blockEntity) {
			//OT_LOG_E("Could not cast to EntityBlock { \"Name\": \"" + block + "\" }");
			continue;
		}
		blockEntities.insert_or_assign(blockEntity->getEntityID(), blockEntity);
	}

	for(auto & connection : connections) {
		EntityBase* baseEntity = model->findEntityFromName(connection);
		if (!baseEntity) {
			OT_LOG_E("Could not find connection entity { \"Name\": \"" + connection + "\" }");
			return false;
		}
		ot::EntityBlockConnection* connectionEntity = dynamic_cast<ot::EntityBlockConnection*>(baseEntity);
		if (!connectionEntity) {
			//OT_LOG_E("Could not cast to EntityBlockConnection { \"Name\": \"" + connection + "\" }");
			continue;
		}
		connectionEntities.insert_or_assign(connectionEntity->getEntityID(), connectionEntity);
	}

	// The connection to be added
	ot::GraphicsConnectionCfg requestedConnection = _eventData.getConnectionCfg();

	// Add the intersection item
	ot::NewModelStateInfo _modelStateInfo;
	
	// The destination connection is the connection to be deleted
    // Get connection cfg
	ot::GraphicsConnectionCfg connectionCfg = _destinationConnection->getConnectionCfg();

	// First get the connection which needs to be deleted by the new connection
	std::unique_ptr<ot::EntityBlock> connector = nullptr;
	if (!_connectionReversed) {
		//Saving connected Element and connector
		connectedElements.push(std::make_pair(requestedConnection.getOriginConnectable(), blockEntities[requestedConnection.getOriginUid()]));
		connector = createBlockEntity(_scene, requestedConnection.getDestinationPos(), ot::EntityBlockCircuitConnector::className(), _modelStateInfo);
	}
	else {
		// Saving connected Element and connector
		connectedElements.push(std::make_pair(requestedConnection.getDestinationConnectable(), blockEntities[requestedConnection.getDestinationUid()]));
		connector = createBlockEntity(_scene, requestedConnection.getOriginPos(), ot::EntityBlockCircuitConnector::className(), _modelStateInfo);
	}

	if (!connector) {
		OT_LOG_E("Failed to create BlockEntity");
		return false;
	}

	// Check if the the blocks which are connected to the connection exist
	if (blockEntities.find(connectionCfg.getDestinationUid()) == blockEntities.end() ||
		blockEntities.find(connectionCfg.getOriginUid()) == blockEntities.end()) {
		OT_LOG_E("BlockEntity not found { \"OriginID\": " + std::to_string(connectionCfg.getOriginUid()) + ", \"DestinationID\": " + std::to_string(connectionCfg.getDestinationUid()) + " }");
		return false;
	}

	// Saving connected Elements and connectors
	connectedElements.push(std::make_pair(connectionCfg.getDestinationConnectable(), blockEntities[connectionCfg.getDestinationUid()]));
	connectedElements.push(std::make_pair(connectionCfg.getOriginConnectable(), blockEntities[connectionCfg.getOriginUid()]));

	entitiesToDelete.push_back(_destinationConnection->getName());
	// Delete the connection
	model->deleteEntitiesFromModel(entitiesToDelete, false);

	// Create a GraphicsConnectionCfg for all elements
	while (!connectedElements.empty()) {
		ot::GraphicsConnectionCfg temp(_eventData.getConnectionCfg());
		temp.setDestinationUid(connector->getEntityID());
		temp.setDestinationConnectable(connector->getName());
		temp.setOriginUid(connectedElements.front().second->getEntityID());
		temp.setOriginConnectable(connectedElements.front().first);
		temp.setLineShape(_originBlock->getDefaultConnectionShape());
		newConnections.push_back(temp);
		connectedElements.pop();
	}

	ot::EntityName::NamingBehavior connectionNaming;
	for (auto& connectionCfg : newConnections) {
		connectionCfg.setUid(model->createEntityUID());
		createConnection(_scene, _originBlock, connectionCfg, connectionNaming, true, _modelStateInfo);
	}

	model->addEntitiesToModel(_modelStateInfo, "Added Connection to Connection", true, true, true);
	return true;
}

bool BlockHandler::updateBlock(const ot::GraphicsItemCfg* _changedBlock, const ot::GraphicsChangeEvent& _changeEvent) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	// Get uid and transform
	const ot::UID blockID = _changedBlock->getUid();
	const ot::Transform transform = _changedBlock->getTransform();

	// Get EntityBlock
	auto entBase = model->getEntityByID(blockID);
	ot::EntityBlock* blockEnt = dynamic_cast<ot::EntityBlock*>(entBase);
	if (!blockEnt) {
		OT_LOG_E("BlockEntity not found { \"EntityID\": " + std::to_string(blockID) + " }");
		return false;
	}

	bool storeTopologyEntity = false;

	// Here i will update the rotation
	if (PropertyHelper::hasProperty(blockEnt, "Rotation")) {
		EntityPropertiesDouble* propertyRotation = PropertyHelper::getDoubleProperty(blockEnt, "Rotation");
		if (propertyRotation->getValue() != transform.getRotation()) {
			propertyRotation->setValue(transform.getRotation());
			storeTopologyEntity = true;
		}
	}

	// Here i update the flip
	std::map<ot::Transform::FlipState, std::string > stringFlipMap;
	stringFlipMap.insert_or_assign(ot::Transform::NoFlip, "NoFlip");
	stringFlipMap.insert_or_assign(ot::Transform::FlipVertically, "FlipVertically");
	stringFlipMap.insert_or_assign(ot::Transform::FlipHorizontally, "FlipHorizontally");

	if(PropertyHelper::hasProperty(blockEnt, "Flip")) {
		EntityPropertiesSelection* propertyFlip = PropertyHelper::getSelectionProperty(blockEnt, "Flip");
		auto propertyBaseFlip = blockEnt->getProperties().getProperty("Flip");
		if (transform.getFlipStateFlags() & ot::Transform::FlipHorizontally) {
			if (propertyFlip->getValue() != stringFlipMap[static_cast<ot::Transform::FlipState>(transform.getFlipStateFlags() & ot::Transform::FlipHorizontally)]) {
				propertyFlip->setValue(stringFlipMap[ot::Transform::FlipHorizontally]);
				storeTopologyEntity = true;
			}
		}

		if (transform.getFlipStateFlags() & ot::Transform::FlipVertically) {
			if (propertyFlip->getValue() != stringFlipMap[static_cast<ot::Transform::FlipState>(transform.getFlipStateFlags() & ot::Transform::FlipVertically)]) {
				propertyFlip->setValue(stringFlipMap[ot::Transform::FlipVertically]);
				storeTopologyEntity = true;
			}
		}
	}

	// Here update block positition
	ot::UID positionID = blockEnt->getCoordinateEntityID();
	std::map<ot::UID, EntityBase*> map;
	auto coordinateEntBase = model->readEntityFromEntityID(blockEnt, positionID, map);

	EntityCoordinates2D* coordinateEntity = dynamic_cast<EntityCoordinates2D*>(coordinateEntBase);
	if (!coordinateEntity) {
		OT_LOG_E("Coordinate Entity not found { \"EntityID\": " + std::to_string(positionID) + " }");
		return false;
	}
	
	if (coordinateEntity->getCoordinates() != _changedBlock->getPosition()) {
		coordinateEntity->setCoordinates(_changedBlock->getPosition());
		coordinateEntity->storeToDataBase();
		blockEnt->setCoordinateEntity(*coordinateEntity);
		model->getStateManager()->modifyEntityVersion(*coordinateEntity);
		storeTopologyEntity = true;
	}
	
	if (storeTopologyEntity) {
		blockEnt->storeToDataBase();
		model->getStateManager()->modifyEntityVersion(*blockEnt);
	}
	return true;
}

bool BlockHandler::updateConnection(const ot::GraphicsConnectionCfg& _changedConnection, const ot::GraphicsChangeEvent& _changeEvent) {
    Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	EntityBase* baseEditor = model->findEntityFromName(_changeEvent.getEditorName());
	if(!baseEditor) {
		OT_LOG_E("Could not find graphics editor entity { \"ViewName\": \"" + _changeEvent.getEditorName() + "\" }");
		return false;
	}
	EntityGraphicsScene* editor = dynamic_cast<EntityGraphicsScene*>(baseEditor);
	if(!editor) {
		OT_LOG_E("Could not cast to EntityGraphicsScene { \"ViewName\": \"" + _changeEvent.getEditorName() + "\" }");
		return false;
	}

	// Get uid of changed connection
	const ot::UID connectionID = _changedConnection.getUid();

	// Get connection entity
	auto entBase = model->getEntityByID(connectionID);
	ot::EntityBlockConnection* connectionEntity = dynamic_cast<ot::EntityBlockConnection*>(entBase);
	if (!connectionEntity) {
		OT_LOG_E("BlockEntity not found { \"EntityID\": " + std::to_string(connectionID) + " }");
		return false;
	}

	std::list<EntityBase*> blocksToNotify;

	// Ui does not update the connectionCfg anymore means that originUid/destinationUid could exist even if the block with corresponding uid does not exits
	// Only update the position of the connections means no need of checking if originUid or destinationUid exists
	ot::GraphicsConnectionCfg connectionCfg = connectionEntity->getConnectionCfg();

	if(_changedConnection.getOriginUid() == ot::invalidUID || blockExists(_changedConnection.getOriginUid())) {
		if (connectionCfg.getOriginUid() != ot::invalidUID)
		{
			EntityBase* oldOriginEntity = model->getEntityByID(connectionCfg.getOriginUid());
			blocksToNotify.push_back(oldOriginEntity);
			if (!m_isMergingConnectors &&
				connectionCfg.getOriginUid() != _changedConnection.getOriginUid() &&
				dynamic_cast<ot::EntityBlockCircuitConnector*>(oldOriginEntity) != nullptr) {
				m_pendingMergeConnectorIDs.insert(connectionCfg.getOriginUid());
			}
		}
		connectionCfg.setOriginUid(_changedConnection.getOriginUid());
		connectionCfg.setOriginConnectable(_changedConnection.getOriginConnectable());
	}

	if(_changedConnection.getDestinationUid() == ot::invalidUID || blockExists(_changedConnection.getDestinationUid())) {
		if (connectionCfg.getDestinationUid() != ot::invalidUID)
		{
			EntityBase* oldDestinationEntity = model->getEntityByID(connectionCfg.getDestinationUid());
			blocksToNotify.push_back(oldDestinationEntity);
			if (!m_isMergingConnectors &&
				connectionCfg.getDestinationUid() != _changedConnection.getDestinationUid() &&
				dynamic_cast<ot::EntityBlockCircuitConnector*>(oldDestinationEntity) != nullptr) {
				m_pendingMergeConnectorIDs.insert(connectionCfg.getDestinationUid());
			}
		}
		connectionCfg.setDestinationUid(_changedConnection.getDestinationUid());
		connectionCfg.setDestinationConnectable(_changedConnection.getDestinationConnectable());
	}

	removeConnectionIfUnsnapped(editor, connectionEntity, _changedConnection);

	connectionCfg.setOriginPos(_changedConnection.getOriginPos());
	connectionCfg.setDestinationPos(_changedConnection.getDestinationPos());
	connectionEntity->setConnectionCfg(connectionCfg);
	connectionEntity->storeToDataBase();
	model->getStateManager()->modifyEntityVersion(*connectionEntity);

	notifyBlocksAboutConnectionChange(blocksToNotify);

	// Update the item map with the new connection configuration
	updateItemMapWithNewConnectionCfg(_changedConnection.getDestinationUid(), _changedConnection, editor->getEntityID());
	updateItemMapWithNewConnectionCfg(_changedConnection.getOriginUid(), _changedConnection, editor->getEntityID());

	return true;
}

std::unique_ptr<ot::EntityBlock> BlockHandler::createBlockEntity(EntityGraphicsScene* _editor, const ot::Point2DD& _scenePos, const std::string& _itemName, ot::NewModelStateInfo& _newModelStateInfo) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	
	// Create block entity
	EntityBase* entBase = EntityFactory::instance().create(_itemName);
	if (entBase == nullptr) {
		OT_LOG_E("Failed to create Entity { \"ClassName\": \"" + _itemName + "\" }");
		return nullptr;
	}

	std::unique_ptr<ot::EntityBlock> blockEnt(dynamic_cast<ot::EntityBlock*>(entBase));
	if (blockEnt == nullptr) {
		OT_LOG_E("Could not cast to EntityBlock { \"EntityID\": " + std::to_string(entBase->getEntityID()) + " }");
		return nullptr;
	}

	// Determine unique name
	std::string blockFolderName;
	if (!blockEnt->getBlockFolderName().empty()) {
		blockFolderName = "/" + blockEnt->getBlockFolderName();
	}
	else {
		blockFolderName = blockEnt->getBlockFolderName();
	}

	std::string folderName = _editor->getName() + blockFolderName;

	std::list<std::string> blocks = model->getListOfFolderItems(folderName, true);
	std::list<std::string> existingBlockNames = blocks;
	for (const auto& blockName : blocks)
	{
		size_t pos = blockName.rfind(" (");
		if (pos != std::string::npos && blockName.back() == ')') {
			existingBlockNames.push_back(blockName.substr(0, pos));
		}
	}
	std::string entName = ot::EntityName::createUniqueEntityName(folderName, existingBlockNames, blockEnt->getBlockTitle(), blockEnt->getNamingBehavior());


	// Setup block entity
	blockEnt->setName(entName);
	blockEnt->setTreeItemEditable(true);
	blockEnt->setGraphicsPickerKey(_editor->getGraphicsPickerKey());
	blockEnt->setCallbackData(_editor->getCallbackData());
	blockEnt->setEntityID(model->createEntityUID());
	blockEnt->setGraphicsScenePackageChildName(blockEnt->getBlockFolderName());

	// Create coordinate entity
	EntityCoordinates2D* blockCoordinates = new EntityCoordinates2D(model->createEntityUID(), nullptr, nullptr, nullptr);
	blockCoordinates->setCoordinates(_scenePos);
	blockCoordinates->storeToDataBase();
	_newModelStateInfo.addDataEntity(*blockEnt, *blockCoordinates);

	// Link block and coordinate entity
	blockEnt->setCoordinateEntityID(blockCoordinates->getEntityID());
	blockEnt->createProperties();

	// Special handling for python blocks
	if (blockEnt->getClassName() == "EntityBlockPython") {
		EntityBlockPython* pythonBlock = dynamic_cast<EntityBlockPython*>(blockEnt.get());
		if (pythonBlock == nullptr) {
			OT_LOG_E("Could not cast to EntityBlockPython { \"EntityID\": " + std::to_string(blockEnt->getEntityID()) + " }");
			return nullptr;
		}
		ot::EntityInformation entityInfo;
		EntityBase* scriptFolder = model->findEntityFromName(ot::FolderNames::PythonScriptFolder);
		EntityBase* manifestFolder = model->findEntityFromName(ot::FolderNames::PythonManifestFolder);
		if (manifestFolder == nullptr || scriptFolder == nullptr)
		{
			OT_LOG_E(std::string("Python folders not found { \"ScriptFolderFound\": ") + (scriptFolder ? "true" : "false") + ", \"ManifestFolderFound\": " + (manifestFolder ? "true" : "false") + " }");
			return nullptr;
		}
		pythonBlock->setScriptFolder(scriptFolder->getEntityID());
		pythonBlock->setManifestFolder(manifestFolder->getEntityID());
	}
	else if (EntityBlockCircuitElement* circuitElement = dynamic_cast<EntityBlockCircuitElement*>(blockEnt.get())) {
		EntityBase* circuitModelsFolder = model->findEntityFromName(ot::FolderNames::CircuitModelsFolder + "/" + circuitElement->getFolderName());
		if (circuitModelsFolder != nullptr) {
			circuitElement->setCircuitModelFolder(circuitModelsFolder->getEntityID());
		}
	}


	// Store block entity
	blockEnt->storeToDataBase();
	_newModelStateInfo.addTopologyEntity(*blockEnt);

	// Add Block to Map
	addBlock(_editor->getEntityID(), blockEnt.get());

	return blockEnt;
}

std::unique_ptr<ot::EntityBlockConnection> BlockHandler::createConnection( EntityGraphicsScene* _scene, ot::EntityBlock* _originBlock, const ot::GraphicsConnectionCfg& _connectionCfg, ot::EntityName::NamingBehavior& _namingBehavior, bool _explicitNaming, ot::NewModelStateInfo& _newModelStateInfo) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	// Create connection entity
	std::unique_ptr<ot::EntityBlockConnection> connectionEntity(new ot::EntityBlockConnection(_connectionCfg.getUid(), nullptr, nullptr, nullptr));
	connectionEntity->createProperties();
	connectionEntity->setCallbackData(_scene->getCallbackData());
	connectionEntity->setGraphicsPickerKey(_scene->getGraphicsPickerKey());
	connectionEntity->setGraphicsScenePackageChildName(m_connectionsFolder);
	connectionEntity->setConnectionCfg(_connectionCfg);
	connectionEntity->setLineShape(_originBlock->getDefaultConnectionShape());

	if (_explicitNaming) {
		std::list<std::string> connectionItems = model->getListOfFolderItems(_scene->getName() + "/" + m_connectionsFolder, true);

		// Use a manual counter because all connections are added to the model at the end.
		// CreateNewUniqueEntityName only considers connections already in the model,
		// which could otherwise result in duplicate names.
		std::string connectionName;
		int counter = _namingBehavior.startNumber;
		do {
			connectionName = _scene->getName() + "/" + m_connectionsFolder + "/Connection" + std::to_string(counter);
			counter++;
		} while (std::find(connectionItems.begin(), connectionItems.end(), connectionName) != connectionItems.end());
		connectionEntity->setName(connectionName);
		_namingBehavior.startNumber = counter;
	}
	else {
		// Determine unique name
		auto connectionsFolder = _scene->getName() + "/" + m_connectionsFolder;
		auto folderContent = model->getListOfFolderItems(connectionsFolder, true);
		const std::string connectionName = ot::EntityName::createUniqueEntityName(connectionsFolder, folderContent, "Connection");
		connectionEntity->setName(connectionName);
	}

	connectionEntity->storeToDataBase();
	_newModelStateInfo.addTopologyEntity(*connectionEntity);

	// Add connection to map
	addConnection(_scene->getEntityID(), *connectionEntity);

	return connectionEntity;
}

void BlockHandler::modifyConnection(const ot::UID& _connectionID, EntityBase* _connectedBlockEntity){
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	OTAssertNullptr(_connectedBlockEntity);

	auto entBase = model->getEntityByID(_connectionID);
	if (!entBase) {
		OT_LOG_E("Entity not found { \"ConnectionID\": " + std::to_string(_connectionID) + " }");
		return;
	}
	ot::EntityBlockConnection* connectionEntity = dynamic_cast<ot::EntityBlockConnection*>(entBase);
	if (!connectionEntity) {
		OT_LOG_E("EntityBlockConnection cast failed { \"ConnectionID\": " + std::to_string(_connectionID) + " }");
		return;
	}

	ot::EntityBlock* blockEnt = dynamic_cast<ot::EntityBlock*>(_connectedBlockEntity);
	if (!blockEnt) {
		OT_LOG_E("EntityBlock cast failed { \"EntityID\": " + std::to_string(_connectedBlockEntity->getEntityID()) + " }");
		return;
	}

	ot::GraphicsConnectionCfg oldConnectionCfg = connectionEntity->getConnectionCfg();
	if (oldConnectionCfg.getOriginUid() == _connectedBlockEntity->getEntityID()) {
		oldConnectionCfg.setOriginUid(ot::invalidUID);
		oldConnectionCfg.setOriginConnectable("");
	}
	else if (oldConnectionCfg.getDestinationUid() == _connectedBlockEntity->getEntityID()) {
		oldConnectionCfg.setDestinationUid(ot::invalidUID);
		oldConnectionCfg.setDestinationConnectable("");
	}
	else {
		OT_LOG_E("Origin and destination differ for existing connection, can not modify "
			"{ \"ConnectedBlockID\": " + std::to_string(_connectedBlockEntity->getEntityID()) +
			", \"ConnectionID\": " + std::to_string(_connectionID) +
			", \"ConnectionOriginID\": " + std::to_string(oldConnectionCfg.getOriginUid()) +
			", \"ConnectionDestinationID\": " + std::to_string(oldConnectionCfg.getDestinationUid()) +
			" }"
		);
		return;
	}
	
	connectionEntity->setConnectionCfg(oldConnectionCfg);
	connectionEntity->storeToDataBase();
	model->getStateManager()->modifyEntityVersion(*connectionEntity);
}

bool BlockHandler::snapConnection(EntityGraphicsScene* _scene, const ot::GraphicsChangeEvent::SnapInfo& _snapInfo, ot::GraphicsConnectionCfg& _connectionCfg, std::set<ot::EntityBlockConnection*>& _processedConnections) {
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);

	//First get the connection entity from the snapinfo
	EntityBase* baseEnt = model->getEntityByID(_snapInfo.connectionCfg.getUid());
	if (baseEnt == nullptr) {
		OT_LOG_E("Could not find EntityBase { \"EntityID\": " + std::to_string(_snapInfo.connectionCfg.getUid()) + " }");
		return false;
	}

	//Cast to EntityBlockConnection
	ot::EntityBlockConnection* connectionEnt = dynamic_cast<ot::EntityBlockConnection*>(baseEnt);
	if (!connectionEnt) {
		OT_LOG_E("Could not cast to EntityBlockConnection { \"EntityID\": " + std::to_string(_snapInfo.connectionCfg.getUid()) + " }");
		return false;
	}

	// Now the the connection cfg from snap info
	ot::GraphicsConnectionCfg connectionCfg = _snapInfo.connectionCfg;
	ot::GraphicsConnectionCfg newConnectionCfg;
	auto itConnection = _processedConnections.find(connectionEnt);

	// If the connection has already been processed, use the updated cfg
	if (itConnection != _processedConnections.end()) {
		newConnectionCfg = (*itConnection)->getConnectionCfg();
	}
	else {
		newConnectionCfg = connectionEnt->getConnectionCfg();
	}

	const bool isOrigin = _snapInfo.isOrigin;

	// Determine UIDs and connector names based on isOrigin once
	const ot::UID snapUid = isOrigin ? connectionCfg.getOriginUid() : connectionCfg.getDestinationUid();
	const ot::UID otherUid = isOrigin ? connectionCfg.getDestinationUid() : connectionCfg.getOriginUid();
	const std::string& snapConnectable = isOrigin ? connectionCfg.getOriginConnectable() : connectionCfg.getDestinationConnectable();
	const std::string& otherConnectable = isOrigin ? connectionCfg.getDestinationConnectable() : connectionCfg.getOriginConnectable();

	// Get the snapped entity
	EntityBase* snapEntity = model->getEntityByID(snapUid);
	if (!snapEntity) {
		OT_LOG_E((isOrigin ? "Origin" : "Destination") + std::string(" entity not found { \"EntityID\": ") + std::to_string(snapUid) + " }");
		return false;
	}

	ot::EntityBlock* snapBlock = dynamic_cast<ot::EntityBlock*>(snapEntity);
	if (!snapBlock) {
		OT_LOG_E("BlockEntity cast failed { \"EntityID\": " + std::to_string(snapEntity->getEntityID()) + " }");
		return false;
	}

	// Check if the other entity exists
	bool bothItemsExist = true;
	ot::EntityBlock* otherBlock = nullptr;
	if (!blockExists(_scene->getEntityID(), otherUid)) {
		if (isOrigin) {
			connectionCfg.setDestinationUid(ot::invalidUID);
			connectionCfg.setDestinationConnectable("");
		}
		else {
			connectionCfg.setOriginUid(ot::invalidUID);
			connectionCfg.setOriginConnectable("");
		}
		bothItemsExist = false;
	}
	else {
		EntityBase* otherEntity = model->getEntityByID(otherUid);
		if (!otherEntity) {
			OT_LOG_E((isOrigin ? "Destination" : "Origin") + std::string(" entity not found { \"EntityID\": ") + std::to_string(otherUid) + " }");
			return false;
		}
		otherBlock = dynamic_cast<ot::EntityBlock*>(otherEntity);
		if (!otherBlock) {
			OT_LOG_E("BlockEntity cast failed { \"EntityID\": " + std::to_string(otherEntity->getEntityID()) + " }");
			return false;
		}
	}

	// Validate connector types if both items exist and neither is a circuit connector
	if (bothItemsExist && snapBlock->getClassName() != "EntityBlockCircuitConnector" && otherBlock->getClassName() != "EntityBlockCircuitConnector") {
		// Determine which block is origin and which is destination
		ot::EntityBlock* originBlock = isOrigin ? snapBlock : otherBlock;
		ot::EntityBlock* destBlock = isOrigin ? otherBlock : snapBlock;
		const std::string& originConnectorName = isOrigin ? snapConnectable : otherConnectable;
		const std::string& destConnectorName = isOrigin ? otherConnectable : snapConnectable;

		auto originConnectorIt = originBlock->getAllConnectorsByName().find(originConnectorName);
		auto destConnectorIt = destBlock->getAllConnectorsByName().find(destConnectorName);

		if (originConnectorIt != originBlock->getAllConnectorsByName().end() &&
			destConnectorIt != destBlock->getAllConnectorsByName().end()) {
			ot::ConnectorType originConnectorType = originConnectorIt->second.getConnectorType();
			ot::ConnectorType destConnectorType = destConnectorIt->second.getConnectorType();

			if (originConnectorType == ot::ConnectorType::UNKNOWN || destConnectorType == ot::ConnectorType::UNKNOWN) {
				OT_LOG_E("Could not determine connector types for connection");
				return false;
			}

			if ((originConnectorType == ot::ConnectorType::In || originConnectorType == ot::ConnectorType::InOptional) &&
				(destConnectorType == ot::ConnectorType::In || destConnectorType == ot::ConnectorType::InOptional)) {
				Application::instance()->getUiComponent()->displayMessage("Cannot create connection. One port needs to be an ingoing port while the other is an outgoing port.\n");
				return true;
			}
			else if (originConnectorType == ot::ConnectorType::Out && destConnectorType == ot::ConnectorType::Out) {
				Application::instance()->getUiComponent()->displayMessage("Cannot create connection. One port needs to be an ingoing port while the other is an outgoing port.\n");
				return true;
			}
		}
	}

	// Update connection configuration
	if (isOrigin) {
		newConnectionCfg.setOriginConnectable(connectionCfg.getOriginConnectable());
		newConnectionCfg.setOriginUid(connectionCfg.getOriginUid());
	}
	else {
		newConnectionCfg.setDestinationConnectable(connectionCfg.getDestinationConnectable());
		newConnectionCfg.setDestinationUid(connectionCfg.getDestinationUid());
	}

	connectionEnt->setConnectionCfg(newConnectionCfg);
	addConnection(_scene->getEntityID(), *connectionEnt);
	_processedConnections.insert(connectionEnt);
	return true;
}

ot::GraphicsItemMap& BlockHandler::getOrCreateGraphicsItemMap(ot::UID _sceneID)
{
	auto it = m_sceneMap.find(_sceneID);
	if (it == m_sceneMap.end()) {
		return m_sceneMap.insert_or_assign(_sceneID, ot::GraphicsItemMap()).first->second;
	}
	else {
		return it->second;
	}
}

void BlockHandler::notifyBlocksAboutConnectionChange(const std::list<EntityBase*>& _entities)
{
	for (EntityBase* entity : _entities)
	{
		ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(entity);
		if (block)
		{
			block->connectionsHaveChanged();
		}
	}
}
