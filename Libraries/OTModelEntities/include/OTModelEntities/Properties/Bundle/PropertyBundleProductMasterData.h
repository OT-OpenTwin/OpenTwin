// @otlicense
// File: PropertyBundleProductMasterData.h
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
#include "OTModelEntities/Properties/Bundle/PropertyBundle.h"
#include "OTCore/ProductMasterData/ProductMasterDataConfiguration.h"

#include "OTModelEntities/ModelEntitiesAPI.h"

class OT_MODELENTITIES_API_EXPORT PropertyBundleProductMasterData : public PropertyBundle
{
public:	
	PropertyBundleProductMasterData() {};
	virtual ~PropertyBundleProductMasterData() {};

	bool isAlreadySet(EntityBase* _thisObject) const;
	void initialise(EntityBase* _thisObject, const ot::ProductMasterDataConfiguration& _config);
	void setConfiguration(EntityBase* _thisObject, const ot::ProductMasterDataConfiguration& _config);
	ot::ProductMasterDataConfiguration getSetProductMasterDataConfigurations(EntityBase* _thisObject);
	bool updatePropertyVisibility(EntityBase* _thisObject) override;

private:
	std::string m_groupName = "Product Master Data";
	std::string m_propertyNameZoneTag = "Zone Tag";
	
	void setProperties(EntityBase * _thisObject) override;
	std::string getZoneTagPropertyName(const ot::ZoneTag& _zoneTag) const;
};



