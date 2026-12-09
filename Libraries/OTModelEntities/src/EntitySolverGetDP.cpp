// @otlicense
// File: EntitySolverGetDP.cpp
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


#include "OTModelEntities/EntitySolverGetDP.h"

#include <bsoncxx/builder/basic/array.hpp>
#include <algorithm>

static EntityFactoryRegistrar<EntitySolverGetDP> registrar("EntitySolverGetDP");

EntitySolverGetDP::EntitySolverGetDP(ot::UID ID, EntityBase *parent, EntityObserver *obs, ModelState *ms) : EntitySolver(ID, parent, obs, ms)
{
}

EntitySolverGetDP::~EntitySolverGetDP()
{
}

void EntitySolverGetDP::createProperties(std::string& _meshFolderName, ot::UID& _meshFolderID, std::string& _meshName, ot::UID& _meshID)
{
	getProperties().createProperty(new EntityPropertiesEntityList("Mesh", _meshFolderName, _meshFolderID, _meshName, _meshID), "General");
	EntityPropertiesSelection::createProperty("General", "Problem type", { "Electrostatics", ThermalStationary }, "Electrostatics", "GetDPSolver", getProperties());

	// Create the electrostatics properties
	EntityPropertiesDouble::createProperty("Electrostatics", "Boundary potential", 0, "GetDPSolver", getProperties());
	createThermalProperties();

	// Add a debug switch
	EntityPropertiesBoolean::createProperty("Specials", "Debug", false, "GetDPSolver", getProperties());

	setModified();
	getProperties().forceResetUpdateForAllProperties();
}

bool EntitySolverGetDP::updateFromProperties(void)
{
	bool updatePropertiesGrid = false;

	// Now we need to update the entity after a property change
	assert(getProperties().anyPropertyNeedsUpdate());

	// Since there is a change now, we need to set the modified flag
	setModified();

	// Check and update the visibility
	EntityPropertiesSelection* problemType = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Problem type"));

	bool boundaryPotentialVisible = problemType->getValue() == "Electrostatics";

	EntityPropertiesDouble* boundaryPotential = dynamic_cast<EntityPropertiesDouble*>(getProperties().getProperty("Boundary potential"));

	if (boundaryPotentialVisible != boundaryPotential->getVisible()) updatePropertiesGrid = true;

	boundaryPotential->setVisible(boundaryPotentialVisible);

	EntityPropertiesBase* boundaryTemperature = getProperties().getProperty("Boundary Temperature", ThermalStationary);
	const bool thermalVisible = problemType->getValue() == ThermalStationary;
	if (thermalVisible != boundaryTemperature->getVisible()) updatePropertiesGrid = true;
	boundaryTemperature->setVisible(thermalVisible);

	getProperties().forceResetUpdateForAllProperties();

	return updatePropertiesGrid;
}

void EntitySolverGetDP::readSpecificDataFromDataBase(const bsoncxx::document::view& docView, std::map<ot::UID, EntityBase*>& entityMap)
{
	EntitySolver::readSpecificDataFromDataBase(docView, entityMap);

	auto* problemType = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Problem type", "General"));
	if (problemType != nullptr)
	{
		const auto options = problemType->getOptionStrings();
		if (std::find(options.begin(), options.end(), ThermalStationary) == options.end())
		{
			problemType->addOption(ThermalStationary);
		}
	}
	getProperties().deleteProperty("Meters per mesh unit", ThermalStationary);
	if (getProperties().getProperty("Boundary Temperature", ThermalStationary) == nullptr)
	{
		createThermalProperties();
	}
	getProperties().forceResetUpdateForAllProperties();
}

void EntitySolverGetDP::createThermalProperties()
{
	auto* boundaryTemperature = EntityPropertiesDouble::createProperty(ThermalStationary, "Boundary Temperature", 0.0, "GetDPSolver", getProperties());
	const auto* problemType = dynamic_cast<const EntityPropertiesSelection*>(getProperties().getProperty("Problem type", "General"));
	boundaryTemperature->setToolTip("Fixed temperature at the outer mesh boundary, in the project temperature unit.");
	boundaryTemperature->setVisible(problemType != nullptr && problemType->getValue() == ThermalStationary);
}

void EntitySolverGetDP::fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg)
{
	_menuCfg.addButton("Run", "Run", "ContextMenu/Run.png", ot::MenuButtonCfg::ButtonAction::TriggerButton)->setTriggerButton("GetDP/Solver/Run Solver");

	_menuCfg.addSeparator();

	EntitySolver::fillContextMenu(_requestData, _menuCfg);
}
