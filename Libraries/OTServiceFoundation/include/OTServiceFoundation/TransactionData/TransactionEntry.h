// @otlicense
// File: TransactionEntry.h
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
#include <bsoncxx/document/view_or_value.hpp>
#include <string>
#include "OTServiceFoundation/TransactionData/TransactionType.h"
#include "OTCore/CoreTypes.h"
#include "OTCore/Serializable.h"

namespace ot
{
	class OT_SERVICEFOUNDATION_API_EXPORT TransactionEntry : ot::Serializable
	{
	public:
		TransactionEntry(const std::string& _userName, TransactionType _transactionType, const std::string& _transactionSettings, const std::list<ot::EntityIdentifier>& _from, const std::list<ot::EntityIdentifier>& _to)
			:m_userName(_userName), m_transactionType(_transactionType), m_transactionSettings(_transactionSettings), m_from(_from), m_to(_to)
		{
		}
		TransactionEntry() = default;

		// Inherited via Serializable
		void addToJsonObject(JsonValue& _jsonObject, JsonAllocator& _allocator) const override;
		void setFromJsonObject(const ConstJsonObject& _jsonObject) override;

		const std::string& getUserName() { return m_userName;}
		TransactionType getTransactionType() { return m_transactionType; }
		const std::string& getTransactionSettings() { return m_transactionSettings; }
		const std::list<ot::EntityIdentifier>& getEntityIdentifierFrom() const { return m_from; }
		const std::list<ot::EntityIdentifier>& getEntityIdentifierTo() const { return m_to; }

	private:
		std::string m_userName;
		TransactionType m_transactionType = TransactionType::UNKNOWN;
		std::string m_transactionSettings;
		std::list<ot::EntityIdentifier> m_from;
		std::list<ot::EntityIdentifier> m_to;

	};
};