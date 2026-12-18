// @otlicense
// File: TransactionType.h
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
#include <cassert>
#include "OTServiceFoundation/FoundationAPIExport.h"

namespace ot
{
	enum class OT_SERVICEFOUNDATION_API_EXPORT TransactionType
	{
		Import,
		Execute_Event,
		Archive_Data,
		Execute_Engine,
		Refinement,
		UNKNOWN
	};

	namespace Transaction
	{
		static int toInt(TransactionType _transactionType)
		{
			if (_transactionType == TransactionType::UNKNOWN)
			{
				return 0;
			}
			else if (_transactionType == TransactionType::Import)
			{
				return 1;
			}
			else if (_transactionType == TransactionType::Execute_Event)
			{
				return 2;
			}
			else if (_transactionType == TransactionType::Archive_Data)
			{
				return 3;
			}
			else if (_transactionType == TransactionType::Execute_Engine)
			{
				return 4;
			}
			else if (_transactionType == TransactionType::Refinement)
			{
				return 5;
			}
			else
			{
				assert(0); // Missing implementation !
				return -1;
			}
		}
		static TransactionType fromInt(int _transactionType)
		{
			if (_transactionType == 0)
			{
				return TransactionType::UNKNOWN;
			}
			else if (_transactionType == 1)
			{
				return TransactionType::Import;
			}
			else if (_transactionType == 2)
			{
				return TransactionType::Execute_Event;
			}
			else if (_transactionType == 3)
			{
				return TransactionType::Archive_Data;
			}
			else if (_transactionType == 4)
			{
				return TransactionType::Execute_Engine;
			}
			else if (_transactionType == 5)
			{
				return TransactionType::Refinement;
			}
			else
			{
				assert(false); // Missing implementation
				return TransactionType::UNKNOWN;
			}
		}

	}
}
