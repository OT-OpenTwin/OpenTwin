// @otlicense
// File: EntityDatasetImporterCSV.cpp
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

#include "OTModelEntities/EntityDatasetImporterCSV.h"
#include "OTCore/FolderNames.h"
#include "OTCommunication/ActionTypes.h"
#include "OTModelEntities/Properties/PropertyHelper.h"
static EntityFactoryRegistrar<EntityDatasetImporterCSV> registrar(EntityDatasetImporterCSV::className());

std::map<std::string, EntityDatasetImporterCSV::MetadataSelectionFormat> EntityDatasetImporterCSV::m_metadataIdentificationsByName =
{
	{"None",EntityDatasetImporterCSV::MetadataSelectionFormat::None},
	{"Same name as table",EntityDatasetImporterCSV::MetadataSelectionFormat::SameName},
};

std::map<std::string, EntityDatasetImporterCSV::CSVSelectionFormat> EntityDatasetImporterCSV::m_consideredCSVByName =
{
	{"All",EntityDatasetImporterCSV::CSVSelectionFormat::All},
	{"Regex",EntityDatasetImporterCSV::CSVSelectionFormat::Regex}
};

std::map<std::string, EntityDatasetImporterCSV::NamingFormat> EntityDatasetImporterCSV::m_namingFormatByName =
{
	{"Table name", EntityDatasetImporterCSV::NamingFormat::TableName},
	{"Custom", EntityDatasetImporterCSV::NamingFormat::Custom}
};

EntityDatasetImporterCSV::EntityDatasetImporterCSV(ot::UID _ID, EntityBase* _parent, EntityObserver* _obs, ModelState* _ms)
	: EntityBase(_ID,_parent,_obs,_ms)
{
	ot::EntityTreeItem treeItem = getTreeItem();
	treeItem.setVisibleIcon("Default/BatchProcessing");
	treeItem.setHiddenIcon("Default/BatchProcessing");
	this->setDefaultTreeItem(treeItem);
}

void EntityDatasetImporterCSV::addVisualizationNodes(void)
{
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_OBJ_AddSceneNode, doc.GetAllocator()), doc.GetAllocator());

	doc.AddMember(OT_ACTION_PARAM_TreeItem, ot::JsonObject(this->getTreeItem(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_VisualizationTypes, ot::JsonObject(this->getVisualizationTypes(), doc.GetAllocator()), doc.GetAllocator());

	getObserver()->sendMessageToViewer(doc);
}

bool EntityDatasetImporterCSV::updateFromProperties(void)
{
	auto considerCSVProperty = PropertyHelper::getSelectionProperty(this, "CSV file selection");
	auto namingFormat = PropertyHelper::getSelectionProperty(this, "Naming format");

	bool updateGrid = false;
	if (considerCSVProperty->needsUpdate())
	{
		const std::string format = considerCSVProperty->getValue();
		auto consideredCSVByName = m_consideredCSVByName.find(format);
		assert(consideredCSVByName != m_consideredCSVByName.end());
		if (consideredCSVByName->second == CSVSelectionFormat::Regex)
		{
			PropertyHelper::getStringProperty(this, "CSV regex pattern")->setVisible(true);
		}
		else
		{
			PropertyHelper::getStringProperty(this, "CSV regex pattern")->setVisible(false);
		}
		updateGrid = true;
	}

	if (namingFormat->needsUpdate())
	{
		const std::string format = namingFormat->getValue();
		auto namingFormatByName = m_namingFormatByName.find(format);
		if (namingFormatByName->second == NamingFormat::Custom)
		{
			PropertyHelper::getStringProperty(this, "Name base")->setVisible(true);
		}
		else
		{
			PropertyHelper::getStringProperty(this, "Name base")->setVisible(false);
		}
		updateGrid = true;
	}
	return updateGrid;
}
EntityDatasetImporterCSV::CSVSelectionFormat EntityDatasetImporterCSV::getCSVSelectionFormat()
{
	const std::string selectedFormat = getCSVSelectionFormatString();
	auto csvSelectionFormat = m_consideredCSVByName.find(selectedFormat);
	assert(csvSelectionFormat != m_consideredCSVByName.end());

	return csvSelectionFormat->second;
}

std::string EntityDatasetImporterCSV::getCSVSelectionFormatString()
{
	const std::string selectedFormat = PropertyHelper::getSelectionPropertyValue(this, "CSV file selection", "Settings");
	return selectedFormat;
}

std::string EntityDatasetImporterCSV::getCSVSelectionRegex()
{
	const std::string csvRegex = PropertyHelper::getStringPropertyValue(this, "CSV regex pattern", "Settings");
	return csvRegex;
}

EntityDatasetImporterCSV::MetadataSelectionFormat EntityDatasetImporterCSV::getMetadataSelectionFormat()
{
	const std::string selectedFormat = getMetadataSelectionFormatString();
	auto metadataSelectionFormat = m_metadataIdentificationsByName.find(selectedFormat);
	assert(metadataSelectionFormat != m_metadataIdentificationsByName.end());

	return metadataSelectionFormat->second;
}

std::string EntityDatasetImporterCSV::getMetadataSelectionFormatString()
{
	const std::string selectedFormat = PropertyHelper::getSelectionPropertyValue(this, "Metadata selection", "Settings");
	return selectedFormat;
}

EntityDatasetImporterCSV::NamingFormat EntityDatasetImporterCSV::getNamingFormat()
{
	std::string selectedFormat = getNamingFormatString();
	auto namingFormat =	m_namingFormatByName.find(selectedFormat);
	assert(namingFormat != m_namingFormatByName.end()); 
	return namingFormat->second;
}

std::string EntityDatasetImporterCSV::getNamingFormatString()
{
	const std::string selectedFormat = PropertyHelper::getSelectionPropertyValue(this, "Naming format", "Settings");
	return selectedFormat;
}

std::string EntityDatasetImporterCSV::getNamingBase()
{
	const std::string namingBase = PropertyHelper::getStringPropertyValue(this, "Name base", "Settings");
	return namingBase;
}

bool EntityDatasetImporterCSV::interruptAtWarnings()
{
	bool interruptAtWarnings =	PropertyHelper::getBoolPropertyValue(this, "Interrupt at warnings", "Settings");
	return interruptAtWarnings;
}

std::string EntityDatasetImporterCSV::getSelectedSeriesClassification()
{
	const std::string selectedSeriesClassification = PropertyHelper::getEntityListPropertyValueName(this, "Classification schema", "Settings");
	return selectedSeriesClassification;
}

void EntityDatasetImporterCSV::fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg)
{
	_menuCfg.addButton("Run", "Run", "ContextMenu/Run.png", ot::MenuButtonCfg::ButtonAction::TriggerButton)->setTriggerButton("Import Parameterized Data/Data Import/Execute CSV Refinement Engine");
	_menuCfg.addSeparator();
	EntityBase::fillContextMenu(_requestData, _menuCfg);
}

void EntityDatasetImporterCSV::createProperties(const std::string& _rmdClassificationFolderName, ot::UID _rmdClassificationFolderUID)
{

	EntityPropertiesEntityList::createProperty("Settings", "Classification schema",_rmdClassificationFolderName, _rmdClassificationFolderUID, "", ot::invalidUID, "default", getProperties());

	std::list<std::string> allCSVConsiderations;
	for (auto& entry : m_consideredCSVByName)
	{
		allCSVConsiderations.push_back(entry.first);
	}
	EntityPropertiesSelection::createProperty("Settings", "CSV file selection", allCSVConsiderations, "All", "default", getProperties());
	EntityPropertiesString* csvRegex = EntityPropertiesString::createProperty("Settings", "CSV regex pattern", "", "default", getProperties());
	csvRegex->setVisible(false);

	std::list<std::string> allMetadataIdentifications;
	for (auto& entry : m_metadataIdentificationsByName)
	{
		allMetadataIdentifications.push_back(entry.first);
	}
	EntityPropertiesSelection::createProperty("Settings", "Metadata selection", allMetadataIdentifications, allMetadataIdentifications.front(), "default", getProperties());
	
	std::list<std::string> allNamingFormats;
	for (auto& entry : m_namingFormatByName)
	{
		allNamingFormats.push_back(entry.first);

	}
	EntityPropertiesSelection::createProperty("Settings", "Naming format", allNamingFormats, allNamingFormats.back(), "default", getProperties());
	EntityPropertiesString* namingBase = EntityPropertiesString::createProperty("Settings", "Name base", "", "default", getProperties());
	namingBase->setVisible(false);

	EntityPropertiesBoolean::createProperty("Settings", "Interrupt at warnings", true, "default", getProperties());
}
