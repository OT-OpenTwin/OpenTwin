// @otlicense
// File: EntitySolverPalace.h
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
#pragma warning(disable : 4251)

#include "OTModelEntities/EntitySolver.h"

#include <string>

//! @brief Solver entity for AWS Palace (Eigenmode, Driven, Electrostatics via WSL2).
class __declspec(dllexport) EntitySolverPalace : public EntitySolver
{
public:
	EntitySolverPalace() : EntitySolverPalace(0, nullptr, nullptr, nullptr) {}
	EntitySolverPalace(ot::UID _ID, EntityBase* _parent, EntityObserver* _obs, ModelState* _ms);
	virtual ~EntitySolverPalace() = default;

	static std::string className() { return "EntitySolverPalace"; }
	virtual std::string getClassName(void) const override { return EntitySolverPalace::className(); }

	void createProperties(std::string& _meshFolderName, ot::UID& _meshFolderID, std::string& _meshName, ot::UID& _meshID);

	virtual bool updateFromProperties(void) override;

	virtual void fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg) override;

protected:
	virtual int getSchemaVersion(void) override { return 1; }
	virtual void readSpecificDataFromDataBase(const bsoncxx::document::view& _doc_view, std::map<ot::UID, EntityBase*>& _entityMap) override;

private:
	//! Updates problem-type-specific property visibility without altering the modified state.
	bool synchronizeVisibility(void);
};
