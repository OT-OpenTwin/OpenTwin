// @otlicense
// File: StringConverter.h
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
#include "DataDocument.h"
#include "OTCore/DataStruct/GenericDataStruct.h"
#include "OTCore/DataStruct/GenericDataStructSingle.h"
#include "OTCore/DataStruct/GenericDataStructVector.h"
#include "OTCore/DataStruct/GenericDataStructMatrix.h"
#include "OTCore/Variable/VariableToStringConverter.h"

namespace ot
{
	std::string toString(const ot::GenericDataStruct* _dataStruct);


	std::string toString(const PipelineDataDocument& _document);
}
