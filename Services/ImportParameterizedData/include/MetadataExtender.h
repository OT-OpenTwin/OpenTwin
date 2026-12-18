// @otlicense
// File: MetadataExtender.h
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
#include "OTModelEntities/EntityMetadataSeries.h"
#include "OTModelEntities/EntityFileText.h"
#include "OTModelEntities/EntityInformation.h"

class MetadataExtender
{
public:
	void extendWithJsonFile();

private:
	void loadRelevantSelectedEntities(std::list<ot::EntityInformation>& selectedFiles, std::list<ot::EntityInformation>& selectedSeries);
	std::list<std::unique_ptr<EntityMetadataSeries>> getSelectedSeriesMetadata(std::list<ot::EntityInformation>& _selectedSeries);
	std::list < std::unique_ptr <EntityFileText>> getSelectedJsonFiles(std::list<ot::EntityInformation>& _selectedFiles);
	void sanitiseKeys(const ot::JsonValue& _src, ot::JsonValue& _dest, ot::JsonAllocator& _alloc);
};
