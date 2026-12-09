// @otlicense
// File: EntityVisVtkScalarVolume.cpp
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

#include "OTModelEntities/EntityVisVtkScalarVolume.h"
#include "OTModelEntities/DataBase.h"
#include "OTCommunication/ActionTypes.h"

static EntityFactoryRegistrar<EntityVisVtkScalarVolume> registrar("EntityVisVtkScalarVolume");

void EntityVisVtkScalarVolume::createProperties(void)
{
	setResultType(EntityResultBase::CARTESIAN_NODE);
	EntityVisUnstructuredScalarVolume::createProperties();
	registerCallbacks(Callback::Properties | Callback::Selection | Callback::DataNotify, OT_INFO_SERVICE_TYPE_VisualizationService);
}

void EntityVisVtkScalarVolume::readSpecificDataFromDataBase(const bsoncxx::document::view& docView, std::map<ot::UID, EntityBase*>& entityMap)
{
	EntityVisUnstructuredScalarVolume::readSpecificDataFromDataBase(docView, entityMap);
	setResultType(EntityResultBase::CARTESIAN_NODE);

	// Results saved before scalar visualization was added have no visualization properties.
	PropertiesVisUnstructuredScalar properties;
	if (getProperties().getProperty(properties.GetNameVisType()) == nullptr)
	{
		createProperties();
		resetModified();
	}
}
