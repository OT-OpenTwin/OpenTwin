// @otlicense
// File: TransactionEntryBuilder.h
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

#include "OTServiceFoundation/TransactionData/TransactionCollectionAccess.h"
#include "OTServiceFoundation/FoundationAPIExport.h"
namespace ot
{
	class OT_SERVICEFOUNDATION_API_EXPORT TransactionEntryBuilder
	{
	public:
		static TransactionEntryBuilder& INSTANCE();
		void initiate(const std::string& _collectionName, const std::string& _userName);

		void addFromEntity(ot::EntityIdentifier _entityID);
		void addToEntity(ot::EntityIdentifier _entityID);
		void setTransactionType(ot::TransactionType _type) { m_type = _type; }
		void setTransactionDescription(const std::string& _description) { m_description = _description; }

		void log();

	private:
		TransactionEntryBuilder() = default;

		std::list<ot::EntityIdentifier> m_from;
		std::list<ot::EntityIdentifier> m_to;
		ot::TransactionType m_type = ot::TransactionType::UNKNOWN;
		std::string m_collectionName;
		std::string m_userName;
		std::string m_description;
	};
};
