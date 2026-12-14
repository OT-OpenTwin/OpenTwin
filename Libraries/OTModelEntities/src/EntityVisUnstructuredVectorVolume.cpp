// @otlicense
// File: EntityVisUnstructuredVectorVolume.cpp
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

#include "OTModelEntities/Database.h"
#include "OTModelEntities/EntityVisUnstructuredVectorVolume.h"

#include "OTCommunication/ActionTypes.h"

#include <bsoncxx/builder/basic/array.hpp>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>

static EntityFactoryRegistrar<EntityVisUnstructuredVectorVolume> registrar("EntityVisUnstructuredVectorVolume");

EntityVisUnstructuredVectorVolume::EntityVisUnstructuredVectorVolume(ot::UID ID, EntityBase* parent, EntityObserver* obs, ModelState* ms) :
	EntityVis2D3D(ID, parent, obs, ms)
{
}

EntityVisUnstructuredVectorVolume::~EntityVisUnstructuredVectorVolume()
{

}

void EntityVisUnstructuredVectorVolume::addStorageData(bsoncxx::builder::basic::document& storage)
{
	// We store the parent class information first 
	EntityVis2D3D::addStorageData(storage);

	if (!surfaceFields.empty())
	{
		using bsoncxx::builder::basic::kvp;
		bsoncxx::builder::basic::array fields;
		for (const auto& [body, field] : surfaceFields)
		{
			fields.append(bsoncxx::builder::basic::make_document(
				kvp("Body", static_cast<long long>(body)),
				kvp("Source", static_cast<long long>(field.sourceID)),
				kvp("SourceVersion", static_cast<long long>(field.sourceVersion)),
				kvp("Mesh", static_cast<long long>(field.meshID)),
				kvp("MeshVersion", static_cast<long long>(field.meshVersion))));
		}
		storage.append(kvp("SurfaceFields", fields));
	}

}

void EntityVisUnstructuredVectorVolume::readSpecificDataFromDataBase(const bsoncxx::document::view& doc_view, std::map<ot::UID, EntityBase*>& entityMap)
{
	// We read the parent class information first 
	EntityVis2D3D::readSpecificDataFromDataBase(doc_view, entityMap);

	surfaceFields.clear();
	const auto fields = doc_view.find("SurfaceFields");
	if (fields != doc_view.end())
	{
		for (const auto& item : doc_view["SurfaceFields"].get_array().value)
		{
			const auto entry = item.get_document().view();
			surfaceFields.emplace(static_cast<ot::UID>(entry["Body"].get_int64()), SurfaceField{
				static_cast<ot::UID>(entry["Source"].get_int64()),
				static_cast<ot::UID>(entry["SourceVersion"].get_int64()),
				static_cast<ot::UID>(entry["Mesh"].get_int64()),
				static_cast<ot::UID>(entry["MeshVersion"].get_int64())});
		}
	}

	if (getProperties().getProperty(PropertiesVisUnstructuredVector().GetNameVisType()) != nullptr)
	{
		updatePropertyVisibilities();
		getProperties().forceResetUpdateForAllProperties();
	}
	resetModified();
}

const EntityVisUnstructuredVectorVolume::SurfaceField* EntityVisUnstructuredVectorVolume::getSurfaceField(ot::UID bodyID) const
{
	const auto field = surfaceFields.find(bodyID);
	return field != surfaceFields.end() ? &field->second : nullptr;
}

void EntityVisUnstructuredVectorVolume::createProperties(void)
{
	assert(resultType != EntityResultBase::UNKNOWN);

	propertyBundleVisUnstructuredVector.setProperties(this);
	propertyBundlePlane.setProperties(this);
	propertyBundleScaling.setProperties(this);

	updatePropertyVisibilities();

	getProperties().forceResetUpdateForAllProperties();
}

bool EntityVisUnstructuredVectorVolume::updatePropertyVisibilities(void)
{
	bool updatePropertiesGrid = false;
	bool is2dType = false;

	updatePropertiesGrid |= propertyBundleVisUnstructuredVector.updatePropertyVisibility(this);

	if (propertyBundleVisUnstructuredVector.is2dType(this))
	{
		updatePropertiesGrid |= propertyBundlePlane.updatePropertyVisibility(this);
	}
	else
	{
		updatePropertiesGrid |= propertyBundlePlane.hidePlane(this);
	}

	updatePropertiesGrid |= propertyBundleScaling.updatePropertyVisibility(this);

	return updatePropertiesGrid;
}


bool EntityVisUnstructuredVectorVolume::updateFromProperties(void)
{
	// Now we need to update the entity after a property change
	assert(getProperties().anyPropertyNeedsUpdate());

	// Since there is a change now, we need to set the modified flag
	setModified();

	// Here we need to update the plot (send a message to the visualization service)
	getProperties().forceResetUpdateForAllProperties();

	return updatePropertyVisibilities(); // No property grid update necessary
}
