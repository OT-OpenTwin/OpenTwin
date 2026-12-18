// @otlicense
// File: TransactionEntryBuilder.cpp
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

#include "OTServiceFoundation/TransactionData/TransactionEntryBuilder.h"

#include "OTServiceFoundation/TransactionData/TransactionEntry.h"

ot::TransactionEntryBuilder& ot::TransactionEntryBuilder::INSTANCE()
{
	thread_local TransactionEntryBuilder builder;
	return builder;
}

void ot::TransactionEntryBuilder::initiate(const std::string& _collectionName, const std::string& _userName)
{
	m_collectionName = _collectionName;
	m_userName = _userName;
	m_type = ot::TransactionType::UNKNOWN;
	m_description.clear();
	m_from.clear();
	m_to.clear();
}

void ot::TransactionEntryBuilder::addFromEntity(ot::EntityIdentifier _entityID)
{
	m_from.push_back(_entityID);
}

void ot::TransactionEntryBuilder::addToEntity(ot::EntityIdentifier _entityID)
{
	m_to.push_back(_entityID);
}

void ot::TransactionEntryBuilder::log()
{
	if (!m_from.empty() && !m_to.empty())
	{
		ot::TransactionEntry entry(m_userName, m_type, m_description, m_from, m_to);
		// MongoDB collection handles belong to the client of the calling thread.
		ot::TransactionCollectionAccess logger(m_collectionName);
		logger.log(entry);
	}
}
