// @otlicense
// File: SyncServiceStartInfo.h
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
#include "OTCore/ServiceBase.h"
#include "OTCommunication/CommunicationAPIExport.h"

namespace ot
{

	class OT_COMMUNICATION_API_EXPORT SyncServiceStartInfo : public Serializable
	{
		OT_DECL_DEFCOPY(SyncServiceStartInfo)
		OT_DECL_DEFMOVE(SyncServiceStartInfo)
	public:
		SyncServiceStartInfo() = default;
		virtual ~SyncServiceStartInfo() = default;

		virtual void addToJsonObject(JsonValue& _jsonObject, JsonAllocator& _allocator) const override;
		virtual void setFromJsonObject(const ConstJsonObject& _jsonObject) override;

		bool isValid() const;

		void setServiceInfo(const ServiceBase& _serviceInfo) { m_seviceInfo = _serviceInfo; };
		void setServiceInfo(ServiceBase&& _serviceInfo) { m_seviceInfo = std::move(_serviceInfo); };
		ServiceBase& getServiceInfo() { return m_seviceInfo; };
		const ServiceBase& getServiceInfo() const { return m_seviceInfo; };

	private:
		ServiceBase m_seviceInfo;

	};

}