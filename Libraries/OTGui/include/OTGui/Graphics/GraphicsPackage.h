// @otlicense
// File: GraphicsPackage.h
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
#include "OTCore/Serializable.h"
#include "OTGui/OTGuiAPIExport.h"
#include "OTGui/Graphics/GraphicsConnectionCfg.h"
#include "OTGui/Graphics/GraphicsPickerCollectionCfg.h"

// std header
#include <list>

namespace ot {

	class GraphicsItemCfg;
	
	//! @brief Package that will be used to fill the graphics picker
	//! The name of the editor must be unique. If an editor with the given name already exists, the creation will fail.
	//! Note that the request to the UI must be send manually by providing this object (serialized) as the package
	class OT_GUI_API_EXPORT GraphicsPickerCollectionPackage : public ot::Serializable {
		OT_DECL_NOCOPY(GraphicsPickerCollectionPackage)
		OT_DECL_DEFMOVE(GraphicsPickerCollectionPackage)
	public:
		GraphicsPickerCollectionPackage() = default;
		virtual ~GraphicsPickerCollectionPackage() = default;

		//! @brief Add the object contents to the provided JSON object
		//! @param _document The JSON document (used to get the allocator)
		//! @param _object The JSON object to add the contents to
		virtual void addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const override;

		//! @brief Will set the object contents from the provided JSON object
		//! @param _object The JSON object containing the information
		//! @throw Will throw an exception if the provided object is not valid (members missing or invalid types)
		virtual void setFromJsonObject(const ConstJsonObject& _object) override;

		void setPickerKey(const std::string& _key) { m_pickerKey = _key; };
		const std::string& getPickerKey() const { return m_pickerKey; };

		void addCollection(const GraphicsPickerCollectionCfg& _collection) { m_collections.push_back(_collection); };
		void addCollection(GraphicsPickerCollectionCfg&& _collection) { m_collections.push_back(std::move(_collection)); };
		const std::list<GraphicsPickerCollectionCfg>& getCollections() const { return m_collections; };

	private:
		std::string m_pickerKey;
		std::list<GraphicsPickerCollectionCfg> m_collections;
	};

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	//! @brief Package that will be used to create a new graphics editor
	//! The name of the editor must be unique. If an editor with the given name already exists, the creation will fail.
	//! Note that the request to the UI must be send manually by providing this object (serialized) as the package
	class OT_GUI_API_EXPORT GraphicsNewEditorPackage : public ot::GraphicsPickerCollectionPackage {
		OT_DECL_NOCOPY(GraphicsNewEditorPackage)
		OT_DECL_DEFMOVE(GraphicsNewEditorPackage)
	public:
		//! @brief Constructor
		//! @param _editorName The unique name for the editor.
		GraphicsNewEditorPackage(const std::string& _editorName = std::string(), const std::string& _editorTitle = std::string());
		virtual ~GraphicsNewEditorPackage() = default;

		//! @brief Add the object contents to the provided JSON object
		//! @param _document The JSON document (used to get the allocator)
		//! @param _object The JSON object to add the contents to
		virtual void addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const override;

		//! @brief Will set the object contents from the provided JSON object
		//! @param _object The JSON object containing the information
		//! @throw Will throw an exception if the provided object is not valid (members missing or invalid types)
		virtual void setFromJsonObject(const ConstJsonObject& _object) override;

		const std::string& getName() const { return m_name; };
		const std::string& getTitle() const { return m_title; };

	private:
		std::string m_name;
		std::string m_title;
	};

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	//! @brief Package that will be used to add graphics items and connections to an existing scene.
	//! Note that the request to the UI must be send manually by providing this object (serialized) as the package
	class OT_GUI_API_EXPORT GraphicsScenePackage : public ot::Serializable {
		OT_DECL_NOCOPY(GraphicsScenePackage)
		OT_DECL_NOMOVE(GraphicsScenePackage)
	public:
		GraphicsScenePackage(const std::string& _editorName = std::string());
		virtual ~GraphicsScenePackage();

		//! @brief Add the object contents to the provided JSON object
		//! @param _document The JSON document (used to get the allocator)
		//! @param _object The JSON object to add the contents to
		virtual void addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const override;

		//! @brief Will set the object contents from the provided JSON object
		//! @param _object The JSON object containing the information
		//! @throw Will throw an exception if the provided object is not valid (members missing or invalid types)
		virtual void setFromJsonObject(const ConstJsonObject& _object) override;
		
		//! @brief Add item.
		//! The package takes ownership of the item.
		//! @param _item Item to add.
		void addItem(GraphicsItemCfg* _item) { m_items.push_back(_item); };
		const std::list<GraphicsItemCfg*>& getItems() const { return m_items; };

		//! @brief Add connection by endpoint UIDs and connectable names.
		//! @param _fromUid Origin item UID.
		//! @param _fromConnectable Origin connectable name.
		//! @param _toUid Destination item UID.
		//! @param _toConnectable Destination connectable name.
		void addConnection(const ot::UID& _fromUid, const std::string& _fromConnectable, const ot::UID& _toUid, const std::string& _toConnectable);

		//! @brief Add connection configuration.
		//! @param _info Connection configuration to add.
		void addConnection(const GraphicsConnectionCfg& _info) { m_connections.push_back(_info); };

		//! @brief Add connection configuration.
		//! @param _info Connection configuration to move into the package.
		void addConnection(GraphicsConnectionCfg&& _info) { m_connections.push_back(std::move(_info)); };

		//! @brief Returns the connections contained in this package.
		const std::list<GraphicsConnectionCfg>& getConnections() const { return m_connections; };

		void setName(const std::string& _name) { m_name = _name; };
		const std::string& getName() const { return m_name; };

		void setPickerKey(const std::string& _key) { m_pickerKey = _key; };
		const std::string& getPickerKey() const { return m_pickerKey; };

	private:
		void memFree();

		std::string m_pickerKey;
		std::string m_name;
		std::list<ot::GraphicsItemCfg*> m_items;
		std::list<GraphicsConnectionCfg> m_connections;
	};

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	// ###########################################################################################################################################################################################################################################################################################################################

	class OT_GUI_API_EXPORT GraphicsConnectionPackage : public ot::Serializable {
		OT_DECL_NOCOPY(GraphicsConnectionPackage)
		OT_DECL_DEFMOVE(GraphicsConnectionPackage)
	public:
		GraphicsConnectionPackage(const std::string& _editorName = std::string());
		virtual ~GraphicsConnectionPackage() = default;

		//! @brief Add the object contents to the provided JSON object
		//! @param _document The JSON document (used to get the allocator)
		//! @param _object The JSON object to add the contents to
		virtual void addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const override;

		//! @brief Will set the object contents from the provided JSON object
		//! @param _object The JSON object containing the information
		//! @throw Will throw an exception if the provided object is not valid (members missing or invalid types)
		virtual void setFromJsonObject(const ConstJsonObject& _object) override;

		void setName(const std::string& _name) { m_name = _name; };
		const std::string& getName() const { return m_name; };

		void addConnection(const ot::UID& _fromUid, const std::string& _fromConnectable, const ot::UID& _toUid, const std::string& _toConnectable);
		void addConnection(const GraphicsConnectionCfg& _info) { m_connections.push_back(_info); };
		const std::list<GraphicsConnectionCfg>& getConnections() const { return m_connections; };

		void setPickerKey(const std::string& _key) { m_pickerKey = _key; };
		const std::string& getPickerKey() const { return m_pickerKey; };

	private:
		std::string m_name;
		std::string m_pickerKey;
		std::list<GraphicsConnectionCfg> m_connections;
	};

}