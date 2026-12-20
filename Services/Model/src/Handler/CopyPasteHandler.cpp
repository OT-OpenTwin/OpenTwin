// @otlicense
// File: CopyPasteHandler.cpp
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
#include "QueuingHttpRequestsRAII.h"
#include "Handler/BlockHandler.h"
#include "Handler/SelectionHandler.h"
#include "Handler/CopyPasteHandler.h"

// OpenTwin header
#include "OTCore/Logging/Logger.h"
#include "OTCore/ReturnMessage.h"
#include "OTGui/CopyInformation.h"
#include "OTCommunication/ActionTypes.h"
#include "OTBlockEntities/EntityBlock.h"
#include "OTBlockEntities/EntityBlockConnection.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitConnector.h"
#include "OTModelEntities/EntityGraphicsScene.h"
#include "OTModelEntities/EntityParameter.h"

// std header
#include <algorithm>
#include <limits>
#include <vector>

#pragma warning(disable:4996)

CopyPasteHandler::CopyPasteHandler() {
	connectAction(OT_ACTION_CMD_SelectedEntitiesSerialise, this, &CopyPasteHandler::selectedEntitiesSerialiseAction);
	connectAction(OT_ACTION_CMD_PasteEntities, this, &CopyPasteHandler::pasteEntitiesAction);
}

void CopyPasteHandler::markAllChildren(EntityBase* entity, std::set<ot::UID> &childEntities)
{
	EntityContainer *container = dynamic_cast<EntityContainer*>(entity);
	if (container != nullptr)
	{
		for (auto& child : container->getChildrenList())
		{
			childEntities.emplace(child->getEntityID());
			markAllChildren(child, childEntities);
		}
	}
}

std::map<ot::UID, EntityBase*> CopyPasteHandler::getParentEntities(std::map<ot::UID, EntityBase*>& _newEntitiesByName)
{
	// Flag all chilren
	std::set<ot::UID> childEntities;
	for (auto& entity : _newEntitiesByName)
	{
		markAllChildren(entity.second, childEntities);
	}

	std::map<ot::UID, EntityBase*> parentEntities;

	for (auto& entity : _newEntitiesByName)
	{
		if (entity.second->getEntityType() == EntityBase::entityType::TOPOLOGY)
		{
			if (childEntities.count(entity.first) == 0)
			{
				// This entity is a parent entity
				parentEntities[entity.first] = entity.second;
			}
		}
	}

	return parentEntities;
}

void CopyPasteHandler::recursivelyRenameChildren(const std::string &oldName, const std::string &newName, EntityBase *parentEntity)
{
	EntityContainer* container = dynamic_cast<EntityContainer*>(parentEntity);
	if (container != nullptr)
	{
		for (auto& child : container->getChildrenList())
		{
			// Rename the child (only the first part of the name needs to be changed
			assert(child->getName().size() > oldName.size());
			assert(child->getName().substr(0, oldName.size() + 1) == oldName + "/");

			std::string newChildName = newName + child->getName().substr(oldName.size());
			child->setName(newChildName);

			// Process the children of the child
			recursivelyRenameChildren(oldName, newName, child);
		}
	}
}

void CopyPasteHandler::collectImplicitBlockAndConnectionEntities(std::set<ot::UID>& _entitiesToCopy) const
{
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	BlockHandler& blockHandler = Application::instance()->getBlockHandler();

	std::set<ot::UID> copiedBlockIDs;
	std::map<ot::UID, const ot::GraphicsItemMap*> sceneMapsByBlockID;

	for (ot::UID uid : _entitiesToCopy) {
		EntityBase* entity = model->getEntityByID(uid);
		ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(entity);
		if (block == nullptr) {
			continue;
		}

		copiedBlockIDs.insert(uid);

		EntityGraphicsScene* scene = blockHandler.findElementGraphicsScene(block->getName());
		if (scene == nullptr) {
			continue;
		}

		const ot::GraphicsItemMap* itemMap = blockHandler.getGraphicsItemMap(scene->getEntityID());
		if (itemMap != nullptr) {
			sceneMapsByBlockID[uid] = itemMap;
		}
	}

	if (copiedBlockIDs.empty()) {
		return;
	}

	// Fixed-point loop: include hidden EntityBlockCircuitConnectors with >= 2 connections to copied blocks/connectors
	bool addedConnector = true;
	while (addedConnector) {
		addedConnector = false;
		std::map<ot::UID, std::set<ot::UID>> connectorAttachedConnections;

		for (ot::UID blockID : copiedBlockIDs) {
			auto mapIt = sceneMapsByBlockID.find(blockID);
			if (mapIt == sceneMapsByBlockID.end()) {
				continue;
			}

			const std::list<ot::GraphicsConnectionInfo> connections = mapIt->second->getItemConnections(blockID);
			for (const ot::GraphicsConnectionInfo& connInfo : connections) {
				const ot::UID otherID = (connInfo.getOriginUid() == blockID) ? connInfo.getDestinationUid() : connInfo.getOriginUid();
				if (otherID == ot::invalidUID || copiedBlockIDs.find(otherID) != copiedBlockIDs.end()) {
					continue;
				}

				EntityBase* otherEntity = model->getEntityByID(otherID);
				if (dynamic_cast<ot::EntityBlockCircuitConnector*>(otherEntity) != nullptr) {
					connectorAttachedConnections[otherID].insert(connInfo.getUid());
				}
			}
		}

		for (const auto& connectorEntry : connectorAttachedConnections) {
			if (connectorEntry.second.size() >= 2) {
				const ot::UID connectorID = connectorEntry.first;
				copiedBlockIDs.insert(connectorID);
				_entitiesToCopy.insert(connectorID);
				addedConnector = true;

				EntityBase* connectorEntity = model->getEntityByID(connectorID);
				ot::EntityBlock* connectorBlock = dynamic_cast<ot::EntityBlock*>(connectorEntity);
				if (connectorBlock != nullptr) {
					EntityGraphicsScene* scene = blockHandler.findElementGraphicsScene(connectorBlock->getName());
					if (scene != nullptr) {
						const ot::GraphicsItemMap* itemMap = blockHandler.getGraphicsItemMap(scene->getEntityID());
						if (itemMap != nullptr) {
							sceneMapsByBlockID[connectorID] = itemMap;
						}
					}
				}
			}
		}
	}

	// Include all connections whose origin and destination are both in copiedBlockIDs
	for (ot::UID blockID : copiedBlockIDs) {
		auto mapIt = sceneMapsByBlockID.find(blockID);
		if (mapIt == sceneMapsByBlockID.end()) {
			continue;
		}

		const std::list<ot::GraphicsConnectionInfo> connections = mapIt->second->getItemConnections(blockID);
		for (const ot::GraphicsConnectionInfo& connInfo : connections) {
			if (copiedBlockIDs.find(connInfo.getOriginUid()) != copiedBlockIDs.end() &&
				copiedBlockIDs.find(connInfo.getDestinationUid()) != copiedBlockIDs.end()) {
				_entitiesToCopy.insert(connInfo.getUid());
			}
		}
	}
}

void CopyPasteHandler::remapPastedConnections(std::map<ot::UID, EntityBase*>& _newEntitiesByName, const std::map<ot::UID, EntityBase*>& _oldUidToNewEntity, const ot::Point2DD& _positionDelta) const
{
	for (auto& newEntityEntry : _newEntitiesByName) {
		ot::EntityBlockConnection* connection = dynamic_cast<ot::EntityBlockConnection*>(newEntityEntry.second);
		if (connection == nullptr) {
			continue;
		}

		ot::GraphicsConnectionCfg cfg = connection->getConnectionCfg();

		auto originIt = _oldUidToNewEntity.find(cfg.getOriginUid());
		if (originIt != _oldUidToNewEntity.end() && originIt->second != nullptr) {
			cfg.setOriginUid(originIt->second->getEntityID());
			if (dynamic_cast<ot::EntityBlockCircuitConnector*>(originIt->second) != nullptr) {
				cfg.setOriginConnectable(originIt->second->getName());
			}
		}
		else {
			cfg.setOriginUid(ot::invalidUID);
			cfg.setOriginConnectable("");
		}

		auto destIt = _oldUidToNewEntity.find(cfg.getDestinationUid());
		if (destIt != _oldUidToNewEntity.end() && destIt->second != nullptr) {
			cfg.setDestinationUid(destIt->second->getEntityID());
			if (dynamic_cast<ot::EntityBlockCircuitConnector*>(destIt->second) != nullptr) {
				cfg.setDestinationConnectable(destIt->second->getName());
			}
		}
		else {
			cfg.setDestinationUid(ot::invalidUID);
			cfg.setDestinationConnectable("");
		}

		cfg.setOriginPos(cfg.getOriginPos() + _positionDelta);
		cfg.setDestinationPos(cfg.getDestinationPos() + _positionDelta);

		connection->setConnectionCfg(cfg);
	}
}

void CopyPasteHandler::retargetPastedGraphicsEntities(std::map<ot::UID, EntityBase*>& _entityMap, const ot::CopyInformation& _copyInformation) const
{
	if (_copyInformation.getDestinationViewInfo().getViewType() != ot::WidgetViewBase::ViewGraphics) {
		return;
	}

	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	BlockHandler& blockHandler = Application::instance()->getBlockHandler();

	const std::string destinationSceneName = _copyInformation.getDestinationViewInfo().getEntityName();
	if (destinationSceneName.empty()) {
		return;
	}

	EntityGraphicsScene* destScene = dynamic_cast<EntityGraphicsScene*>(model->findEntityFromName(destinationSceneName));
	if (destScene == nullptr) {
		return;
	}

	std::string originViewSceneName;
	if (_copyInformation.getOriginViewInfo().getViewType() == ot::WidgetViewBase::ViewGraphics) {
		originViewSceneName = _copyInformation.getOriginViewInfo().getEntityName();
	}

	const std::string destPickerKey = destScene->getGraphicsPickerKey();

	for (auto& entry : _entityMap) {
		EntityBase* entity = entry.second;
		if (entity == nullptr) {
			continue;
		}

		ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(entity);
		ot::EntityBlockConnection* connection = dynamic_cast<ot::EntityBlockConnection*>(entity);
		if (block == nullptr && connection == nullptr) {
			continue;
		}

		const std::string entityPickerKey = (block != nullptr) ? block->getGraphicsPickerKey() : connection->getGraphicsPickerKey();
		if (!destPickerKey.empty() && !entityPickerKey.empty() && entityPickerKey != destPickerKey) {
			continue;
		}

		const std::string entityName = entity->getName();
		std::string originSceneName;
		if (!originViewSceneName.empty() &&
			entityName.size() > originViewSceneName.size() &&
			entityName.compare(0, originViewSceneName.size() + 1, originViewSceneName + "/") == 0) {
			originSceneName = originViewSceneName;
		}
		else {
			EntityGraphicsScene* originScene = blockHandler.findElementGraphicsScene(entityName);
			if (originScene != nullptr) {
				originSceneName = originScene->getName();
			}
		}

		if (originSceneName.empty() || originSceneName == destinationSceneName) {
			continue;
		}

		if (entityName.size() <= originSceneName.size() ||
			entityName.compare(0, originSceneName.size() + 1, originSceneName + "/") != 0) {
			continue;
		}

		entity->setName(destinationSceneName + entityName.substr(originSceneName.size()));
		entity->setCallbackData(destScene->getCallbackData());
		if (block != nullptr) {
			block->setGraphicsPickerKey(destPickerKey);
		}
		else {
			connection->setGraphicsPickerKey(destPickerKey);
		}
	}
}

void CopyPasteHandler::storeEntities(std::map<ot::UID, EntityBase*>& _newEntitiesByName, const std::map<ot::UID, EntityBase*>& _oldUidToNewEntity, const ot::Point2DD& _positionDelta)
{
	Model* model = Application::instance()->getModel();
	auto entityNames = model->getListOfEntityNames();

	// First, we build a re-naming map from all containers in the pasted entity list
	std::map<std::string, std::string> renamingMap;

	for (auto& newEntityByName : _newEntitiesByName)
	{
		if (dynamic_cast<EntityContainer*>(newEntityByName.second) != nullptr)
		{
			EntityBase* newEntity = newEntityByName.second;
			const std::string oldName = newEntity->getName();
			std::string newName = oldName;

			if (entityNames.find(newName) != entityNames.end())
			{
				int counter = 1;
				do
				{
					newName = oldName + "_" + std::to_string(counter);
					counter++;

				} while (entityNames.find(newName) != entityNames.end());

				renamingMap[oldName + "/"] = newName + "/";
			}
		}
	}

	std::map<ot::UID, EntityBase*> parentEntities = getParentEntities(_newEntitiesByName);

	const uint32_t safetyLimit = 100000;

	for (auto& newEntityByName : parentEntities)
	{
		EntityBase* newEntity = newEntityByName.second;
		const std::string oldName = newEntity->getName();
		uint32_t counter(1);
		std::string newName = oldName;
		// Check, whether this entity is in the renaming map
		for (auto renameInfo : renamingMap)
		{
			if (renameInfo.first == newName.substr(0, renameInfo.first.size()))
			{
				// This item must be renamed
				newName = renameInfo.second + newName.substr(renameInfo.first.size());
			}
		}

		if (entityNames.find(newName) != entityNames.end())
		{
			newName = oldName + "_" + std::to_string(counter);
			while (entityNames.find(newName) != entityNames.end() && counter < safetyLimit)
			{
				counter++;
				newName = oldName + "_" + std::to_string(counter);
			}
		}
		if (counter == safetyLimit)
		{
			OT_LOG_E("Infinite loop protection. Failed to execute a paste of " + oldName+ " because of entities number of entities with the same postfix exceed number of : " + std::to_string(safetyLimit));
		}
		else
		{
			entityNames[newName] = true;

			if (newEntity->getName() != newName)
			{
				newEntity->setName(newName);
				recursivelyRenameChildren(oldName, newName, newEntity);
			}
		}
	}

	// Remap connection endpoints and coordinates after unique renaming so connector names are final
	this->remapPastedConnections(_newEntitiesByName, _oldUidToNewEntity, _positionDelta);

	// Now we add all new entities (including children and data entities) to the storage
	ot::UIDList nonConnTopoEntID, nonConnTopoEntVers;
	std::list<bool> nonConnForceVis;
	ot::UIDList connTopoEntID, connTopoEntVers;
	std::list<bool> connForceVis;
	ot::UIDList dataEntID, dataEntVers, dataEntParent;
	ot::UIDList pastedParameterIDs;

	for (auto& newEntityByName : _newEntitiesByName)
	{
		EntityBase* newEntity = newEntityByName.second;

		EntityContainer* container = dynamic_cast<EntityContainer*>(newEntity);
		if (container != nullptr)
		{
			// Here we need to remove the parent / child relationships, since this will be added during the actual insertion of the entities into the model
			// (based on the names)
			std::list<EntityBase*> childrenList = container->getChildrenList();
			while (!childrenList.empty())
			{
				childrenList.front()->setParent(nullptr);
				container->removeChild(childrenList.front());
				childrenList = container->getChildrenList();
			}
		}

		newEntity->storeToDataBase();

		if (newEntity->getEntityType() == EntityBase::entityType::TOPOLOGY)
		{
			if (dynamic_cast<ot::EntityBlockConnection*>(newEntity) != nullptr) {
				connTopoEntID.push_back(newEntity->getEntityID());
				connTopoEntVers.push_back(newEntity->getEntityStorageVersion());
				connForceVis.push_back(false);
			}
			else {
				nonConnTopoEntID.push_back(newEntity->getEntityID());
				nonConnTopoEntVers.push_back(newEntity->getEntityStorageVersion());
				nonConnForceVis.push_back(false);
			}

			if (dynamic_cast<EntityParameter*>(newEntity) != nullptr) {
				pastedParameterIDs.push_back(newEntity->getEntityID());
			}
		}
		else
		{
			dataEntID.push_back(newEntity->getEntityID());
			dataEntVers.push_back(newEntity->getEntityStorageVersion());
			EntityBase* parent = newEntity->getParent();
			assert(parent != nullptr);
			dataEntParent.push_back(parent->getEntityID());
		}
	}

	if (connTopoEntID.empty()) {
		if (pastedParameterIDs.empty()) {
			model->addEntitiesToModel(nonConnTopoEntID, nonConnTopoEntVers, nonConnForceVis, dataEntID, dataEntVers, dataEntParent, "Copy+Paste Entities", true, false, true);
		}
		else {
			model->addEntitiesToModel(nonConnTopoEntID, nonConnTopoEntVers, nonConnForceVis, dataEntID, dataEntVers, dataEntParent, "Copy+Paste Entities", false, false, true);
			model->evaluateParameterExpressions(pastedParameterIDs);
			model->modelChangeOperationCompleted("Copy+Paste Entities", false);
		}
	}
	else {
		{
			QueuingHttpRequestsRAII queue;
			if (!nonConnTopoEntID.empty() || !dataEntID.empty()) {
				model->addEntitiesToModel(nonConnTopoEntID, nonConnTopoEntVers, nonConnForceVis, dataEntID, dataEntVers, dataEntParent, "Copy+Paste Entities", false, false, true);
			}

			model->addEntitiesToModel(connTopoEntID, connTopoEntVers, connForceVis, {}, {}, {}, "Copy+Paste Entities", pastedParameterIDs.empty(), false, true);
		}

		if (!pastedParameterIDs.empty()) {
			model->evaluateParameterExpressions(pastedParameterIDs);
			model->modelChangeOperationCompleted("Copy+Paste Entities", false);
		}
	}
	
}

std::string CopyPasteHandler::selectedEntitiesSerialiseAction(ot::JsonDocument& _document) {
	ot::CopyInformation info = ot::json::getObject(_document, OT_ACTION_PARAM_Config);

	if (!info.getEntities().empty()) {
		OT_LOG_E("Provided copy information already contains entities. This is unexpected here and the existing information will be replaced");
		info.clearEntities();
	}

	SelectionHandler& selectionHandler = Application::instance()->getSelectionHandler();
	ot::UIDList selectedEntities = selectionHandler.getSelectedEntityIDs();
	
	Model* model = Application::instance()->getModel();

	std::set<ot::UID> entitiesToCopy(selectedEntities.begin(), selectedEntities.end());

	// Add parent plots and child curves implicitly
	for (ot::UID uid : selectedEntities) {
		EntityBase* entity = model->getEntityByID(uid);
		if (!entity) continue;

		if (entity->getClassName() == "EntityResult1DCurve") {
			EntityBase* parent = entity->getParent();
			if (parent && parent->getClassName() == "EntityResult1DPlot") {
				entitiesToCopy.insert(parent->getEntityID());
			}
		}
		else if (entity->getClassName() == "EntityResult1DPlot") {
			EntityContainer* container = dynamic_cast<EntityContainer*>(entity);
			if (container) {
				for (EntityBase* child : container->getChildrenList()) {
					if (child->getClassName() == "EntityResult1DCurve") {
						entitiesToCopy.insert(child->getEntityID());
					}
				}
			}
		}
		else if (entity->getName() == model->getParameterRootName()) {
			// Top-level "Parameters" folder itself is not serialized
			// copy all contained parameters instead

			entitiesToCopy.erase(uid);
			EntityContainer* container = dynamic_cast<EntityContainer*>(entity);
			if (container) {
				for(EntityBase* child : container->getChildrenList()) {
					if (child->getClassName() == "EntityParameter") {
						entitiesToCopy.insert(child->getEntityID());
					}
				}
			}
		}
	}

	this->collectImplicitBlockAndConnectionEntities(entitiesToCopy);

	for (ot::UID uid : entitiesToCopy) {
		// Find entity
		EntityBase* entity = model->getEntityByID(uid);
		OTAssertNullptr(entity);
		if (entity->getIsCopyable()) {
			std::string serialisedEntity = entity->serialiseAsJSON();
			if (!serialisedEntity.empty()) {
				ot::CopyEntityInformation entityInfo;
				entityInfo.setName(entity->getName());
				entityInfo.setUid(entity->getEntityID());
				entityInfo.setRawData(std::move(serialisedEntity));
				info.addEntity(std::move(entityInfo));
			}
			else {
				OT_LOG_E("Failed to create copy information for Entity \"" + entity->getName() + "\".");
			}
		}
	}
	
	ot::JsonDocument responseDocument;
	info.addToJsonObject(responseDocument, responseDocument.GetAllocator());
	return ot::ReturnMessage(ot::ReturnMessage::Ok, responseDocument.toJson()).toJson();
}

std::string CopyPasteHandler::pasteEntitiesAction(ot::JsonDocument& _document) {
	ot::CopyInformation info(ot::json::getObject(_document, OT_ACTION_PARAM_Config));

	// Get class factory
	Model* model = Application::instance()->getModel();
	OTAssertNullptr(model);
	EntityFactory& factory = EntityFactory::instance();
	std::map<ot::UID, EntityBase*> entityMap;
	std::map<ot::UID, EntityBase*> oldUidToNewEntity;

	std::vector<std::pair<const ot::CopyEntityInformation*, ot::JsonDocument>> parsedEntries;
	std::map<ot::UID, ot::Point2DD> origPosByOldUid;
	bool hasBlockAnchor = false;
	double minBlockX = std::numeric_limits<double>::max();
	double minBlockY = std::numeric_limits<double>::max();
	bool hasConnectionAnchor = false;
	double minConnX = std::numeric_limits<double>::max();
	double minConnY = std::numeric_limits<double>::max();

	// Pass 1: parse serialised entities and compute anchor position to preserve relative layout
	for (const ot::CopyEntityInformation& entityInfo : info.getEntities()) {
		const std::string serialisedEntities = entityInfo.getRawData();
		if (serialisedEntities.empty()) {
			OT_LOG_E("No data for pasting an entity.");
			continue;
		}

		ot::JsonDocument document;
		document.fromJson(serialisedEntities);

		if (document.HasMember("SerialisationOfPosition") && document["SerialisationOfPosition"].IsObject()) {
			const ot::ConstJsonObject posObj = ot::json::getObject(document, "SerialisationOfPosition");
			if (posObj.HasMember("LocationX") && posObj.HasMember("LocationY")) {
				const double x = ot::json::getDouble(posObj, "LocationX");
				const double y = ot::json::getDouble(posObj, "LocationY");
				origPosByOldUid[entityInfo.getUid()] = ot::Point2DD(x, y);
				minBlockX = std::min(minBlockX, x);
				minBlockY = std::min(minBlockY, y);
				hasBlockAnchor = true;
			}
		}
		else if (document.HasMember("OriginPosX") && document.HasMember("OriginPosY") &&
			document.HasMember("DestinationPosX") && document.HasMember("DestinationPosY")) {
			const double ox = ot::json::getDouble(document, "OriginPosX");
			const double oy = ot::json::getDouble(document, "OriginPosY");
			const double dx = ot::json::getDouble(document, "DestinationPosX");
			const double dy = ot::json::getDouble(document, "DestinationPosY");
			minConnX = std::min({ minConnX, ox, dx });
			minConnY = std::min({ minConnY, oy, dy });
			hasConnectionAnchor = true;
		}

		parsedEntries.emplace_back(&entityInfo, std::move(document));
	}

	ot::Point2DD positionDelta(20.0, 20.0);
	if (info.getDestinationScenePosSet()) {
		if (hasBlockAnchor) {
			positionDelta = info.getDestinationScenePos() - ot::Point2DD(minBlockX, minBlockY);
		}
		else if (hasConnectionAnchor) {
			positionDelta = info.getDestinationScenePos() - ot::Point2DD(minConnX, minConnY);
		}
	}

	// Pass 2: deserialise entities, record old-to-new UID mapping, and apply relative block positions
	for (const auto& entry : parsedEntries) {
		const ot::CopyEntityInformation& entityInfo = *entry.first;
		std::string entityType = ot::json::getString(entry.second, "SchemaType");
		std::unique_ptr<EntityBase> entity(factory.create(entityType));

		if (entity != nullptr) {
			bool serialisedSuccessfully = entity->deserialiseFromJSON(entry.second.getConstObject(), info, entityMap);
			if (serialisedSuccessfully) {
				EntityBase* rawEntity = entity.release();
				oldUidToNewEntity[entityInfo.getUid()] = rawEntity;

				ot::EntityBlock* block = dynamic_cast<ot::EntityBlock*>(rawEntity);
				if (block != nullptr && block->getCoordinateEntity() != nullptr) {
					auto posIt = origPosByOldUid.find(entityInfo.getUid());
					if (posIt != origPosByOldUid.end()) {
						block->getCoordinateEntity()->setCoordinates(posIt->second + positionDelta);
					}
				}
			}
			else {
				OT_LOG_E("Failed to create entity from paste information.");
			}
		}
		else {
			OT_LOG_E("Failed to create entity from paste information.");
		}
	}

	this->retargetPastedGraphicsEntities(entityMap, info);
	storeEntities(entityMap, oldUidToNewEntity, positionDelta);
	return ot::ReturnMessage().toJson();
}