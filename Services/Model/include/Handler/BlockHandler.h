// @otlicense
// File: BlockHandler.h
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
#include "OTCore/EntityName.h"
#include "OTGui/Graphics/GraphicsItemMap.h"
#include "OTGuiAPI/GraphicsActionHandler.h"
#include "OTServiceFoundation/BusinessLogicHandler.h"
#include "OTModelEntities/NewModelStateInfo.h"

//std header
#include <set>

namespace ot {
	class EntityBlock;
	class EntityBlockConnection;
}

class EntityGraphicsScene;

class BlockHandler : public BusinessLogicHandler, public ot::GraphicsActionHandler {
	OT_DECL_NOCOPY(BlockHandler)
	OT_DECL_NOMOVE(BlockHandler)
public:
	BlockHandler();
	~BlockHandler() = default;

	// Fill map functions

	void processEntity(EntityBase* entBase);
	void updateConnectionExplicitly(const ot::GraphicsConnectionCfg& _changedConnection, const ot::GraphicsChangeEvent& _changeEvent);
	void updateConnectorsExplicitly(ot::UID _blockID, std::set<std::string>& _validConnectors, ot::UID _sceneID);
	void updateItemMapWithNewConnectionCfg(ot::UID _blockID, const ot::GraphicsConnectionCfg& _changedConnection, ot::UID _sceneID);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Setter

	void addConnection(ot::UID _editorId, const ot::EntityBlockConnection& _toBeAddedConnection);
	void addBlock(ot::UID _editorId, const ot::EntityBlock* _block);
	void addEditor(const EntityGraphicsScene* _editor);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Remover

	void removeFromMap(EntityBase* entBase);
	void entityRemoved(EntityBase* _entity, const std::list<EntityBase*>& _otherEntitiesToRemove);
	//! @brief Cleans up affected circuit connectors by removing orphaned connectors (<= 1 connections) and merging connectors with exactly two remaining connections into one.
	void mergeRedundantCircuitConnectors();

	//! @brief Recursively collects UIDs of hidden circuit junction connectors below a container being deleted.
	//! @param _entity Root entity to inspect.
	//! @param _targetIDs Output list receiving matching connector UIDs.
	void collectHiddenConnectorIDs(EntityBase* _entity, std::list<ot::UID>& _targetIDs) const;
	void removeConnectionIfUnsnapped(EntityGraphicsScene* _editor, ot::EntityBlockConnection* _connectionEntity, const ot::GraphicsConnectionCfg& _changedConnection);
	void clearMap();

	// ###########################################################################################################################################################################################################################################################################################################################

	// Finder

	bool blockExists(ot::UID _blockID);
	bool blockExists(ot::UID _editorID, ot::UID _blockID);
	void getDebugInformation(ot::JsonObject& _object, ot::JsonAllocator& _allocator) const;

	const ot::GraphicsItemMap* getGraphicsItemMap(ot::UID _editorID);
	const ot::GraphicsItemMap* getGraphicsItemMap(const std::string& _editorEntityName);

	EntityGraphicsScene* findElementGraphicsScene(const std::string& _graphicsElementName);

	//! @brief Notifies referencing subcircuits when a circuit scene's terminals have changed (added, removed, renamed).
	//! Triggers a refresh via requestVisualisationIfNeeded on the parent scenes without stealing focus.
	//! @param _circuitSceneName The name of the circuit scene that changed.
	void notifySubcircuitsAboutCircuitChange(const std::string& _circuitSceneName);

	//! @brief Notifies referencing subcircuits when a terminal entity changes (renamed or property changed).
	//! Automatically resolves the containing circuit scene and refreshes parent scenes.
	//! @param _terminalEntityName The name of the terminal entity that changed.
	void notifySubcircuitsAboutTerminalChange(const std::string& _terminalEntityName);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Callbacks

protected:
	ot::ReturnMessage handleGetGraphicsItemMap(ot::JsonDocument& _requestDocument);

	virtual ot::ReturnMessage graphicsItemRequested(const ot::GraphicsItemDropEvent& _eventData) override;
	virtual ot::ReturnMessage graphicsItemClicked(const ot::GraphicsClickEvent& _eventData) override;
	virtual ot::ReturnMessage graphicsItemDoubleClicked(const ot::GraphicsDoubleClickEvent& _eventData) override;

	virtual ot::ReturnMessage graphicsConnectionRequested(const ot::GraphicsConnectionDropEvent& _eventData) override;

	virtual ot::ReturnMessage graphicsChangeEvent(const ot::GraphicsChangeEvent& _changeEvent) override;

	// ###########################################################################################################################################################################################################################################################################################################################

	// Private: Helper

private:
	struct ConnectionEndpoint {
		ot::UID uid = ot::invalidUID;
		std::string connectable;
		ot::Point2DD pos;
	};

	//! @brief Returns the endpoint of a connection that is not attached to the specified circuit connector.
	//! @param _cfg Connection configuration to inspect.
	//! @param _connectorID UID of the circuit connector to skip.
	//! @return The opposite connection endpoint.
	ConnectionEndpoint getOtherConnectionEndpoint(const ot::GraphicsConnectionCfg& _cfg, ot::UID _connectorID) const;

	//! @brief Handles the connection of one block to another block.
	//! @param _scene The graphics scene in which the connection is being made.
	//! @param _originBlock The block from which the connection originates.
	//! @param _destinationBlock The block to which the connection is made.
	//! @param _eventData The event data associated with the connection drop event.
	//! @return True if the connection was handled successfully, false otherwise.
	bool createBlockToBlockConnection(EntityGraphicsScene* _scene, ot::EntityBlock* _originBlock, ot::EntityBlock* _destinationBlock, const ot::GraphicsConnectionDropEvent& _eventData);

	//! @brief Handles the connection of a block to another connection.
	//! @param _scene The graphics scene in which the connection is being made.
	//! @param _originBlock The block from which the connection originates.
	//! @param _destinationConnection The connection to which the block is being connected.
	//! @param _eventData The event data associated with the connection drop event.
	//! @param _connectionReversed If true, the origin of the event data is considered the destination and vice versa.
	//! @return True if the connection was handled successfully, false otherwise.
	bool createBlockToConnectionConnection(EntityGraphicsScene* _scene, ot::EntityBlock* _originBlock, ot::EntityBlockConnection* _destinationConnection, const ot::GraphicsConnectionDropEvent& _eventData, bool _connectionReversed);

	//! @brief Handles the change of a block.
	//! @param _changedBlock The block that changed.
	//! @param _changeEvent The event data associated with the changed event.
	//! @param _propertiesChanged Set to true if any block properties were modified.
	//! @return True if the block change was handled successfully, false otherwise.
	bool updateBlock(const ot::GraphicsItemCfg* _changedBlock, const ot::GraphicsChangeEvent& _changeEvent, bool& _propertiesChanged);

	//! @brief Handles the change of a connection.
	//! @param _changedConnection The connection that changed.
	//! param _changeEvent The event data associated with the changed event.
	//! @return True if the connection change was handled successfully, false otherwise.
	bool updateConnection(const ot::GraphicsConnectionCfg& _changedConnection, const ot::GraphicsChangeEvent& _changeEvent);

	//! @brief Creates a new block entity based on the provided parameters.
	//! @param _newModelStateInfo Information about the new model state.
	//! @param _itemName The name of the item.
	//! @param _scenePos The position in the scene where the block should be created.
	//! @param _editor The graphics scene editor.
	//! @return A unique pointer to the created block entity.
	std::unique_ptr<ot::EntityBlock> createBlockEntity(EntityGraphicsScene* _editor, const ot::Point2DD& _scenePos, const std::string& _itemName,  ot::NewModelStateInfo& _newModelStateInfo);

	//! @brief Creates a new connection entity based on the provided parameters.
	//! @param _newModelStateInfo Information about the new model state.
	//! @param _requestedConnection The connection that is requested.
	//! @param _originBlock The block from which the connection originates.
	//! @param _connectionNaming The naming convention for the requested connection.
	//! @return void 
	std::unique_ptr<ot::EntityBlockConnection> createConnection(EntityGraphicsScene* scene, ot::EntityBlock* _originBlock, const ot::GraphicsConnectionCfg& _requestedConnection, ot::EntityName::NamingBehavior& _namingBehavior, bool _explicitNaming, ot::NewModelStateInfo& _newModelStateInfo);

	//! @brief Modifies the connection information for a given entity.
	//! @param _connectionID Connection ID of the connection to be modified.
	//! @param _connectedBlockEntity A pointer to the block entity that is connected to the entity
	//! @return void
	void modifyConnection(const ot::UID& _connectionID, EntityBase* _connectedBlockEntity);

	//! @brief Handles the snapping of connections in the graphics scene.
	//! @param _scene The graphics scene where the snapping event occurred.
	//! @param _snapEvent The snap event containing details about the snapping action.
	//! @return True if the snapping was handled successfully, false otherwise.
	bool snapConnection(EntityGraphicsScene* _scene, const ot::GraphicsChangeEvent::SnapInfo& _snapInfo, ot::GraphicsConnectionCfg& _connectionCfg , std::set<ot::EntityBlockConnection*>& _processedConnections);

	ot::GraphicsItemMap& getOrCreateGraphicsItemMap(ot::UID _sceneID);

	void notifyBlocksAboutConnectionChange(const std::list<EntityBase*>& _entities);

	ot::ActionHandler m_actionHandler;

	//! @brief Maps scenes to the corresponding item map.
	std::map<ot::UID, ot::GraphicsItemMap> m_sceneMap;

	//! @brief Circuit connector UIDs scheduled to be checked for merging after the current operation completes.
	std::set<ot::UID> m_pendingMergeConnectorIDs;

	//! @brief Re-entrancy guard preventing nested connector merges during entity deletion.
	bool m_isMergingConnectors = false;

	const std::string m_connectionsFolder = "Connections";

};