// @otlicense
// File: SyncServiceStartInfo.cpp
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

// OpenTwin header
#include "OTCommunication/ActionTypes.h"
#include "OTCommunication/Data/SyncServiceStartInfo.h"

void ot::SyncServiceStartInfo::addToJsonObject(JsonValue& _jsonObject, JsonAllocator& _allocator) const
{
	_jsonObject.AddMember(OT_ACTION_PARAM_Config, JsonObject(m_seviceInfo, _allocator), _allocator);
}

void ot::SyncServiceStartInfo::setFromJsonObject(const ConstJsonObject & _jsonObject)
{
	m_seviceInfo.setFromJsonObject(json::getObject(_jsonObject, OT_ACTION_PARAM_Config));
}

bool ot::SyncServiceStartInfo::isValid() const
{
	return !m_seviceInfo.getServiceName().empty()
		&& !m_seviceInfo.getServiceType().empty()
		&& !m_seviceInfo.getServiceURL().empty()
		&& m_seviceInfo.getServiceID() != ot::invalidServiceID;
}
