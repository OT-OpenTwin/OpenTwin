// @otlicense
// File: EntityVisVtkScalarVolume.h
// 
// License:
// Copyright 2026 by OpenTwin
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

#include "OTModelEntities/EntityVisUnstructuredScalarVolume.h"

class __declspec(dllexport) EntityVisVtkScalarVolume : public EntityVisUnstructuredScalarVolume
{
public:
	using EntityVisUnstructuredScalarVolume::EntityVisUnstructuredScalarVolume;

	std::string getClassName(void) const override { return "EntityVisVtkScalarVolume"; }
	void createProperties(void) override;

protected:
	void readSpecificDataFromDataBase(const bsoncxx::document::view& docView, std::map<ot::UID, EntityBase*>& entityMap) override;
};
