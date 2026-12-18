// @otlicense
// File: MetadataHandler.h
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
#include "OTResultDataAccess/ResultCollection/ProjectToCollectionConverter.h"
#include "OTCore/MetadataHandle/MetadataCampaign.h"
#include "OTCore/QueryDescription/DataLakeAccessCfg.h"
#include "OTCore/QueryDescription/DataLakeQueryCfg.h"
#include <memory>

class MetadataHandler
{
public:
	
	MetadataCampaign getMetadataCampaign(const std::string& _projectName, std::string& _collectionName);
	ot::DataLakeAccessCfg createConfig(const MetadataCampaign& _campaign, const std::string& _collectionName, const DataLakeQueryCfg& _queryCfg);
private: 
	std::unique_ptr<ProjectToCollectionConverter> m_projectToCollectionConverter;
};
