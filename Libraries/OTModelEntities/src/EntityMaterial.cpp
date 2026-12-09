// @otlicense
// File: EntityMaterial.cpp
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

// Entity.cpp : Defines the Entity class which is exported for the DLL application.
//

#include "OTModelEntities/EntityMaterial.h"

#include "OTCommunication/ActionTypes.h"

#include <bsoncxx/builder/basic/array.hpp>

static EntityFactoryRegistrar<EntityMaterial> registrar(EntityMaterial::className());

EntityMaterial::EntityMaterial(ot::UID ID, EntityBase *parent, EntityObserver *obs, ModelState *ms) :
	EntityBase(ID, parent, obs, ms)
{
	ot::EntityTreeItem treeItem = getTreeItem();
	treeItem.setVisibleIcon("Default/MaterialVisible");
	treeItem.setHiddenIcon("Default/MaterialHidden");
	this->setDefaultTreeItem(treeItem);
}

EntityMaterial::~EntityMaterial()
{
}

bool EntityMaterial::getEntityBox(double &xmin, double &xmax, double &ymin, double &ymax, double &zmin, double &zmax)
{
	return false;
}

void EntityMaterial::storeToDataBase(void)
{
	EntityBase::storeToDataBase();
}

void EntityMaterial::addStorageData(bsoncxx::builder::basic::document &storage)
{
	// We store the parent class information first 
	EntityBase::addStorageData(storage);

	// Now we store the particular information about the current object
}


void EntityMaterial::readSpecificDataFromDataBase(const bsoncxx::document::view &doc_view, std::map<ot::UID, EntityBase *> &entityMap)
{
	// We read the parent class information first 
	EntityBase::readSpecificDataFromDataBase(doc_view, entityMap);

	auto& properties = getProperties();
	auto* legacyDensity = properties.getProperty("Mass density", "Electromagnetic");
	if (properties.getProperty("Mass density", "Structural") == nullptr)
	{
		if (legacyDensity != nullptr)
		{
			properties.createProperty(legacyDensity->createCopy(), "Structural");
		}
		else
		{
			createMassDensityProperty();
		}
	}
	if (legacyDensity != nullptr)
	{
		properties.deleteProperty("Mass density", "Electromagnetic");
	}

	if (getProperties().getProperty("Thermal Conductivity", "Thermal") == nullptr)
	{
		createThermalConductivityProperty();
	}

	properties.forceResetUpdateForAllProperties();
	resetModified();
}

void EntityMaterial::addVisualizationNodes(void)
{
	addVisualizationItem(getInitiallyHidden());

	EntityBase::addVisualizationNodes();
}

void EntityMaterial::addVisualizationItem(bool isHidden)
{
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_AddContainerNode, doc.GetAllocator()), doc.GetAllocator());

	doc.AddMember(OT_ACTION_PARAM_TreeItem, ot::JsonObject(this->getTreeItem(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_VisualizationTypes, ot::JsonObject(this->getVisualizationTypes(), doc.GetAllocator()), doc.GetAllocator());

	getObserver()->sendMessageToViewer(doc);
}

void EntityMaterial::removeChild(EntityBase *child)
{
	EntityBase::removeChild(child);
}

void EntityMaterial::createProperties(void)
{
	// General properties
	std::list<std::string> matTypes = { "Volumetric", "PEC" };
	EntityPropertiesSelection::createProperty("General", "Material type", matTypes, "Volumetric", "Material Types", getProperties());
	EntityPropertiesDouble::createProperty("General", "Mesh priority", 0.0, "Material Types", getProperties());

	// Electromagnetic properties
	EntityPropertiesDouble::createProperty("Electromagnetic", "Permittivity (relative)", 1.0, "Material Types", getProperties());
	EntityPropertiesDouble::createProperty("Electromagnetic", "Permeability (relative)", 1.0, "Material Types", getProperties());
	EntityPropertiesDouble::createProperty("Electromagnetic", "Conductivity", 0.0, "Material Types", getProperties());
	createMassDensityProperty();
	createThermalConductivityProperty();

	getProperties().forceResetUpdateForAllProperties();
}

void EntityMaterial::createMassDensityProperty(void)
{
	auto* density = EntityPropertiesDouble::createProperty("Structural", "Mass density", 0.0, "Material Types", getProperties());
	density->setMin(0.0);
	density->setSuffix("kg/m^3");

	const auto* materialType = dynamic_cast<const EntityPropertiesSelection*>(getProperties().getProperty("Material type"));
	density->setVisible(materialType == nullptr || materialType->getValue() != "PEC");
}

void EntityMaterial::createThermalConductivityProperty()
{
	auto* conductivity = EntityPropertiesDouble::createProperty("Thermal", "Thermal Conductivity", 0.0, "Material Types", getProperties());
	conductivity->setMin(0.0);
	conductivity->setSuffix("W/(m K)");
}

double EntityMaterial::getMassDensity(void) const
{
	const auto* density = dynamic_cast<const EntityPropertiesDouble*>(getProperties().getProperty("Mass density", "Structural"));
	return density != nullptr ? density->getValue() : 0.0;
}

bool EntityMaterial::updateFromProperties(void)
{
	// Now we need to update the entity after a property change
	assert(getProperties().anyPropertyNeedsUpdate());

	// Since there is a change now, we need to set the modified flag
	setModified();

	bool updatePropertiesGrid = false;

	EntityPropertiesSelection *materialType = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Material type"));
	EntityPropertiesDouble *meshPriority = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Mesh priority"));
	EntityPropertiesDouble *permittivity = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Permittivity (relative)"));
	EntityPropertiesDouble *permeability = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Permeability (relative)"));
	EntityPropertiesDouble *conductivity = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Conductivity"));
	EntityPropertiesDouble *density = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Mass density", "Structural"));

	if (materialType != nullptr)
	{
		if (materialType->needsUpdate())
		{
			// The material type has changed
			if (materialType->getValue() == "Volumetric")
			{
				if (meshPriority != nullptr)
				{
					meshPriority->setValue(0.0);
					updatePropertiesGrid = true;
				}

				if (permittivity != nullptr) permittivity->setVisible(true);
				if (permeability != nullptr) permeability->setVisible(true);
				if (conductivity != nullptr) conductivity->setVisible(true);
				if (density != nullptr) density->setVisible(true);
			}
			else if(materialType->getValue() == "PEC")
			{
				if (meshPriority != nullptr)
				{
					meshPriority->setValue(100.0);
					updatePropertiesGrid = true;
				}

				if (permittivity != nullptr) permittivity->setVisible(false);
				if (permeability != nullptr) permeability->setVisible(false);
				if (conductivity != nullptr) conductivity->setVisible(false);
				if (density != nullptr) density->setVisible(false);
			}
			else
			{
				assert(0); // Unknown material type
			}
		}
	}

	getProperties().forceResetUpdateForAllProperties();

	return updatePropertiesGrid; // Notify, whether property grid update is necessary
}
