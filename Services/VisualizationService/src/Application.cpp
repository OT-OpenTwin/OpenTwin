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
#include "DataSourceManager.h"

// Open twin header
#include "OTCommunication/Msg.h"
#include "OTCommunication/ActionTypes.h"		// action member and types definition
#include "OTServiceFoundation/UiComponent.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/TemplateDefaultManager.h"

// Application specific includes
#include "VtkDriverFactory.h"
#include "VtkDriver.h"

#include <thread>

#include <map>
#include <memory>
#include <stdexcept>

// The name of this service
#define MY_SERVICE_NAME OT_INFO_SERVICE_TYPE_VisualizationService

// The type of this service
#define MY_SERVICE_TYPE OT_INFO_SERVICE_TYPE_VisualizationService

Application::Application()
	: ot::ApplicationBase(MY_SERVICE_NAME, MY_SERVICE_TYPE, new UiNotifier(), new ModelNotifier())
{

}

Application::~Application()
{

}

// ##################################################################################################################################

// Required functions

void Application::uiConnected(ot::components::UiComponent * _ui)
{
	//enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, true);
	//_ui->registerForModelEvents();
	//_ui->addMenuPage("Post Processing");

	//_ui->addMenuGroup("Post Processing", "Visualization");

	//ot::flags<ot::ui::lockType> modelWrite;
	//modelWrite.set(ot::ui::lockType::tlModelWrite);

	//_ui->addMenuButton("Post Processing", "Visualization", "Add 2D Plot", "Add 2D Plot", modelWrite, "Add 2D Plot", "Default");
	
	//enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, false);
}

// ##################################################################################################################################

void Application::propertyChanged(ot::JsonDocument& _doc)
{
	std::list<ot::UID> entityIDs = ot::json::getUInt64List(_doc, OT_ACTION_PARAM_MODEL_EntityIDList);
	std::list<ot::UID> entityVersions = ot::json::getUInt64List(_doc, OT_ACTION_PARAM_MODEL_EntityVersionList);
	bool itemsVisible = ot::json::getBool(_doc, OT_ACTION_PARAM_MODEL_ItemsVisible);

	updateEntities(entityIDs, entityVersions, itemsVisible);

	ot::ModelServiceAPI::modelChangeOperationCompleted("visualization item created / updated");
}

void Application::notifyPlotLoading(const std::list<ot::UID>& entityIDs, bool loading)
{
	if (entityIDs.empty() || !getUiComponent()) return;

	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_SetPlotLoading, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_MODEL_EntityIDList, ot::JsonArray(entityIDs, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Active, loading, doc.GetAllocator());
	std::string response;
	getUiComponent()->sendMessage(true, doc, response);
}

void Application::updateEntities(std::list<ot::UID> &entityIDs, std::list<ot::UID> &entityVersions, bool itemsVisible)
{
	if (entityIDs.size() != entityVersions.size())
	{
		if (itemsVisible) notifyPlotLoading(entityIDs, false);
		OT_LOG_E("Mismatched visualization entity IDs and versions.");
		return;
	}
	if (itemsVisible) notifyPlotLoading(entityIDs, true);

	std::list<std::pair<unsigned long long, unsigned long long>> entitiesToUpdate;

	while (!entityIDs.empty())
	{
		ot::UID entityID      = entityIDs.front();
		ot::UID entityVersion = entityVersions.front();

		entityIDs.pop_front();
		entityVersions.pop_front();

		entitiesToUpdate.push_back(std::pair<ot::UID, ot::UID>(entityID, entityVersion));
	}

	try
	{
		DataBase::instance().prefetchDocumentsFromStorage(entitiesToUpdate);
	}
	catch (...)
	{
		// Fall back to loading each entity independently.
		OT_LOG_W("Unable to prefetch visualization entities.");
	}

	for (const auto& entity : entitiesToUpdate)
	{
		std::string error;
		try
		{
			updateSingleEntity(entity.first, entity.second, itemsVisible);
			// Successful plots finish in the viewer when their scene node is ready.
			continue;
		}
		catch (const std::exception& e)
		{
			error = e.what();
		}
		catch (...)
		{
			error = "Unknown error";
		}

		if (itemsVisible) notifyPlotLoading({ entity.first }, false);
		const std::string message = "Unable to update plot " + std::to_string(entity.first) + ". " + error;
		OT_LOG_E(message);
		if (getUiComponent()) getUiComponent()->displayMessage("ERROR: " + message);
	}
}

std::pair<ot::UID, ot::UID> Application::createDataItems(EntityVis2D3D *visEntity, std::string &colorRampData)
{
	// Update the visualization -> Create a new visualization data object
	std::unique_ptr<VtkDriver> vtkDriver(VtkDriverFactory::createDriver(visEntity));
	if (vtkDriver == nullptr)
	{
		throw std::runtime_error("Unable to create VTK driver");
	}

	vtkDriver->setApplication(this);
	vtkDriver->setProperties(visEntity);

	// Load the data item
	DataSourceManagerItem *dataItem = DataSourceManager::getDataItem(visEntity->getSourceID(), visEntity->getSourceVersion(), visEntity->getMeshID(), visEntity->getMeshVersion(), this->getModelComponent(), visEntity);
	if (dataItem == nullptr)
	{
		throw std::runtime_error("Unable to load plot data source");
	}

	// Now build the osg node and convert it to a string
	std::string nodeString = vtkDriver->buildSceneNode(dataItem, colorRampData);

	if (nodeString.empty()) throw std::runtime_error("Empty visualization data");

	// Now we store the data in binary data items
	return storeBinaryData(nodeString.c_str(), nodeString.size()+1);
}

void Application::updateSingleEntity(ot::UID entityID, ot::UID entityVersion, bool itemsVisible)
{
	std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(entityID, entityVersion));
	EntityVis2D3D *visEntity = dynamic_cast<EntityVis2D3D*>(entity.get());
	if (visEntity == nullptr)
	{
		throw std::runtime_error("Invalid visualization entity");
	}

	// Read all data from the entity
	std::pair<ot::UID, ot::UID> binaryDataItems;
	std::string colorRampData;

	if (itemsVisible)
	{
		binaryDataItems = createDataItems(visEntity, colorRampData);
	}

	// Send the information about the new visualization data to the model. The model then updates the EntityVis2D item and sends the update message to the viewer.
	sendNewVisualizationDataToModeler(visEntity, binaryDataItems.first, binaryDataItems.second, colorRampData);
}

std::pair<ot::UID, ot::UID> Application::storeBinaryData(const char *data, size_t dataLength)
{
	EntityBinaryData *dataItem = new EntityBinaryData(this->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

	dataItem->setData(data, dataLength);
	dataItem->storeToDataBase();

	return std::pair<ot::UID, ot::UID>(dataItem->getEntityID(), dataItem->getEntityStorageVersion());
}

void Application::sendNewVisualizationDataToModeler(EntityVis2D3D *visEntity, ot::UID binaryDataItemID, ot::UID binaryDataItemVersion, const std::string &colorRampData)
{
	ot::JsonDocument requestDoc;
	requestDoc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_MODEL_UpdateVisualizationEntity, requestDoc.GetAllocator()), requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_MODEL_EntityID, visEntity->getEntityID(), requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_MODEL_EntityVersion, visEntity->getEntityStorageVersion(), requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_MODEL_DataID, binaryDataItemID, requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_MODEL_DataVersion, binaryDataItemVersion, requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_MODEL_ColorRamp, ot::JsonString(colorRampData, requestDoc.GetAllocator()), requestDoc.GetAllocator());

	std::string tmp;
	if (!sendMessage(false, OT_INFO_SERVICE_TYPE_MODEL, requestDoc, tmp))
	{
		throw std::runtime_error("Unable to send visualization data to model");
	}
	OT_ACTION_IF_RESPONSE_ERROR(tmp)
	{
		throw std::runtime_error(tmp);
	}
}
