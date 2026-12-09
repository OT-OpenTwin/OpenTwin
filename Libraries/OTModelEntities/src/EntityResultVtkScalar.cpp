// @otlicense
// File: EntityResultVtkScalar.cpp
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

#include "OTModelEntities/EntityResultVtkScalar.h"
#include "OTModelEntities/DataBase.h"

static EntityFactoryRegistrar<EntityResultVtkScalar> registrar("EntityResultVtkScalar");

void EntityResultVtkScalar::setScalarInfo(const std::string& quantityName, double frequency, double scaleFactor)
{
	m_quantityName = quantityName;
	m_frequency = frequency;
	m_scaleFactor = scaleFactor;
	setModified();
}

void EntityResultVtkScalar::addStorageData(bsoncxx::builder::basic::document& storage)
{
	EntityBinaryData::addStorageData(storage);

	using bsoncxx::builder::basic::kvp;
	storage.append(
		kvp("quantityName", m_quantityName),
		kvp("frequency", m_frequency),
		kvp("scaleFactor", m_scaleFactor)
	);
}

void EntityResultVtkScalar::readSpecificDataFromDataBase(const bsoncxx::document::view& docView, std::map<ot::UID, EntityBase*>& entityMap)
{
	EntityBinaryData::readSpecificDataFromDataBase(docView, entityMap);

	m_quantityName = docView["quantityName"].get_string();
	m_frequency = docView["frequency"].get_double();
	m_scaleFactor = docView["scaleFactor"].get_double();
}
