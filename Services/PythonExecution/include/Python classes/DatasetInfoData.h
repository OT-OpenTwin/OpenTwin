// @otlicense
// File: DatasetInfoData.h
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
#include <string>
#include <list>
#include <map>

struct DatasetInfoData 
{
	std::string m_seriesName;
	std::string m_quantityName;
	std::string m_quantityUnit;
	std::list<std::string> m_dependingParameter;
	std::map<std::string, std::string> m_dependingParameterUnits;
	std::string m_importedQuantityName;
	std::map<std::string, std::string> m_importedParameterNamesByLabel;
};
