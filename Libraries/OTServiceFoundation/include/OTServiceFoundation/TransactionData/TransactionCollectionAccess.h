// @otlicense
// File: TransactionCollectionAccess.h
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
#include "OTDataStorage/DataLakeAPI.h"
#include "OTServiceFoundation/TransactionData/TransactionType.h"
#include "OTCore/UIDNamePair.h"
#include "OTServiceFoundation/FoundationAPIExport.h"
#include "OTServiceFoundation/TransactionData/TransactionEntry.h"
namespace ot
{
	class OT_SERVICEFOUNDATION_API_EXPORT TransactionCollectionAccess
	{
	public:
		enum class EdgeDirection
		{
			TowardsStartVertex,
			FromStartVertex,
			BothDirections
		};

		TransactionCollectionAccess(const std::string& _collectionName);
		void log(TransactionEntry& _transactionEntry);
		std::list<ot::TransactionEntry> searchEntry(TransactionType _transactionType, ot::EntityIdentifier _startVertex, EdgeDirection _edgeDirection = EdgeDirection::BothDirections);

	private:
		DataStorageAPI::DataLakeAPI m_dataLakeAPI;

		bsoncxx::document::value toBSON(ot::TransactionEntry _transactionEntry);
	};
}