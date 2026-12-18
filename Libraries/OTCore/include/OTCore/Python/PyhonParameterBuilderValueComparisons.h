// @otlicense
// File: PyhonParameterBuilderValueComparisons.h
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

#include "OTCore/QueryDescription/ValueComparisonDescription.h"
#include "OTCore/Python/PythonParameter.h"
#include <string>
#include "OTCore/CoreAPIExport.h"
class OT_CORE_API_EXPORT PyhonParameterBuilderValueComparisons
{
public:
	static std::string getTypeName() { return "ValueComp"; }
	static PythonParameter create(const std::string& _entityName, const std::list<ot::ValueComparisonDescription>& _valueComp);
	static std::list<ot::ValueComparisonDescription> extract(const PythonParameter& _parameter);
};
