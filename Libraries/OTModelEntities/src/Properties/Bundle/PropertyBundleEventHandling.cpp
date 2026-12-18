// @otlicense
// File: PropertyBundleEventHandling.cpp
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

#include "OTModelEntities/Properties/Bundle/PropertyBundleEventHandling.h"
#include "OTModelEntities/Properties/EntityProperties.h"
#include "OTCore/FolderNames.h"
#include "OTModelEntities/Properties/PropertyHelper.h"

void PropertyBundleEventHandling::setProperties(EntityBase* _thisObject)
{
	assert(m_manifestFolderID != ot::invalidUID && m_scriptFolderID != ot::invalidUID);

	EntityPropertiesExtendedEntityList* prop = EntityPropertiesExtendedEntityList::createProperty(m_group, m_propertyEnvironment, ot::FolderNames::PythonManifestFolder, m_manifestFolderID, "", -1, "default", _thisObject->getProperties());
	prop->addPrefixOption("< Load from Library >", ot::PropertyBase::ValueHandlingType::Action);

	prop = EntityPropertiesExtendedEntityList::createProperty(m_group, m_propertyScript, ot::FolderNames::PythonScriptFolder, m_scriptFolderID, "", -1, "default", _thisObject->getProperties());
	prop->addPrefixOption("< Load from Library >", ot::PropertyBase::ValueHandlingType::Action);
}

bool PropertyBundleEventHandling::updatePropertyVisibility(EntityBase* _thisObject)
{
	return false;
}

std::pair<ot::UID, std::string> PropertyBundleEventHandling::getSelectedScript(EntityBase* _thisObject)
{
	auto propBase = _thisObject->getProperties().getProperty(m_propertyScript);
	EntityPropertiesExtendedEntityList* scriptSelection = dynamic_cast<EntityPropertiesExtendedEntityList*>(propBase);
	assert(scriptSelection != nullptr);
	

	ot::UID selectedID = scriptSelection->getValueID();
	std::string selectedName = scriptSelection->getValueName();
	return { selectedID,selectedName };
}

std::pair<ot::UID, std::string> PropertyBundleEventHandling::getSelectedManifest(EntityBase* _thisObject)
{
	auto propBase = _thisObject->getProperties().getProperty(m_propertyEnvironment);
	EntityPropertiesExtendedEntityList* selectedManifest = dynamic_cast<EntityPropertiesExtendedEntityList*>(propBase);
	assert(selectedManifest != nullptr);

	ot::UID selectedManifestID = selectedManifest->getValueID();
	std::string selectedManifestName = selectedManifest->getValueName();
	return { selectedManifestID,selectedManifestName };
}
