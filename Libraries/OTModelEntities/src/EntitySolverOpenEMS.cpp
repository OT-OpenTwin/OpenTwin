// @otlicense
// File: EntitySolverOpenEMS.cpp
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


#include "OTModelEntities/EntitySolverOpenEMS.h"

#include <limits>
#include <bsoncxx/builder/basic/array.hpp>

namespace
{
	const std::list<std::string> boundaryValues{ "PEC", "PMC", "MUR", "PML" };

	void createTimeStepMethod(EntityProperties& properties)
	{
		std::list<std::string> methods{ "Rennings", "CFL" };
		EntityPropertiesSelection::createProperty("Simulation", "Time step method", methods, "Rennings", "OpenEMSSolver", properties)
			->setToolTip("Method used to calculate the FDTD time step before applying the time step factor.");
	}

	void createTimeStepFactor(EntityProperties& properties)
	{
		auto factor = EntityPropertiesDouble::createProperty("Simulation", "Time step factor", 1.0, std::numeric_limits<double>::min(), 1.0, "OpenEMSSolver", properties);
		factor->setToolTip("Scale the automatically calculated FDTD time step (0 < factor <= 1). Smaller values require more steps for the same simulation time.");
	}

	void createPmlLayers(EntityProperties& properties)
	{
		auto layers = EntityPropertiesInteger::createProperty("Boundaries", "PML layers", 8, "OpenEMSSolver", properties);
		layers->setMin(1);
		layers->setToolTip("Number of absorbing grid cells on each PML boundary. Boundaries with microstrip ports use at least 12 layers.");
	}
}

static EntityFactoryRegistrar<EntitySolverOpenEMS> registrar("EntitySolverOpenEMS");

EntitySolverOpenEMS::EntitySolverOpenEMS(ot::UID ID, EntityBase* parent, EntityObserver* obs, ModelState* ms) : EntitySolver(ID, parent, obs, ms)
{
}

EntitySolverOpenEMS::~EntitySolverOpenEMS()
{
}

void EntitySolverOpenEMS::createProperties(std::string& _meshFolderName, ot::UID& _meshFolderID, std::string& _meshName, ot::UID& _meshID)
{
	getProperties().createProperty(new EntityPropertiesEntityList("Mesh", _meshFolderName, _meshFolderID, _meshName, _meshID), "General");


	// Excitation types lists
	std::list<std::string> excitationTypes{ "Gaussian", "Band Limited", "Automatic" };
	
	EntityPropertiesSelection::createProperty("Excitation", "Type", excitationTypes, "Automatic", "OpenEMSSolver", getProperties());
	EntityPropertiesDouble::createProperty("Excitation", "Fmin", 0, "OpenEMSSolver", getProperties())->setToolTip("Minimum excitation frequency");
	EntityPropertiesDouble::createProperty("Excitation", "Fmax", 0, "OpenEMSSolver", getProperties())->setToolTip("Maximum excitation frequency");
	EntityPropertiesInteger::createProperty("Excitation", "Fsamples", 201, "OpenEMSSolver", getProperties())->setToolTip("Number of frequency samples");
	EntityPropertiesString::createProperty("Excitation", "Ports", "", "OpenEMSSolver", getProperties())->setToolTip("List of excitation ports.\n"
																													"Use comma (,) to separate multiple excitations.\n"
																													"Use plus (+) to specify simulatenously excited ports.\n"
																													"Excitation amplitude can be specied in brackets () after the port number.\n"
																													"Default excitation amplitude is 1.0\n"
																													"Example: 1, 1+2(0.5)");

	EntityPropertiesInteger::createProperty("Simulation", "Max. timesteps", 1000000, "OpenEMSSolver", getProperties())->setToolTip("Maximum number of time steps");
	createTimeStepMethod(getProperties());
	createTimeStepFactor(getProperties());
	EntityPropertiesDouble::createProperty("Simulation", "Energy stop level", 1e-5, "OpenEMSSolver", getProperties());
	EntityPropertiesInteger::createProperty("Simulation", "Oversampling", 4, "OpenEMSSolver", getProperties())->setToolTip("Oversampling factor for time-domain field dumps. Higher values produce more time frames and larger output files without changing the FDTD time step."); ;

	EntityPropertiesSelection::createProperty("Boundaries", "Xmin", boundaryValues, "PEC", "OpenEMSSolver", getProperties());
	EntityPropertiesSelection::createProperty("Boundaries", "Xmax", boundaryValues, "PEC", "OpenEMSSolver", getProperties());
	EntityPropertiesSelection::createProperty("Boundaries", "Ymin", boundaryValues, "PEC", "OpenEMSSolver", getProperties());
	EntityPropertiesSelection::createProperty("Boundaries", "Ymax", boundaryValues, "PEC", "OpenEMSSolver", getProperties());
	EntityPropertiesSelection::createProperty("Boundaries", "Zmin", boundaryValues, "PEC", "OpenEMSSolver", getProperties());
	EntityPropertiesSelection::createProperty("Boundaries", "Zmax", boundaryValues, "PEC", "OpenEMSSolver", getProperties());

	createPmlLayers(getProperties());

	EntityPropertiesBoolean::createProperty("Specials", "Debug", false, "OpenEMSSolver", getProperties());

	// Configure the visibility
	updateFromProperties();

	getProperties().forceResetUpdateForAllProperties();
}

void EntitySolverOpenEMS::readSpecificDataFromDataBase(const bsoncxx::document::view& docView, std::map<ot::UID, EntityBase*>& entityMap)
{
	EntitySolver::readSpecificDataFromDataBase(docView, entityMap);
	if (auto type = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Type")))
	{
		const auto options = type->getOptionStrings();
		for (const std::string option : { "Band Limited", "Automatic" })
		{
			if (std::find(options.begin(), options.end(), option) == options.end()) type->addOption(option);
		}
	}
	if (!getProperties().getProperty("Time step method")) createTimeStepMethod(getProperties());
	if (!getProperties().getProperty("Time step factor")) createTimeStepFactor(getProperties());
	if (!getProperties().getProperty("PML layers"))
	{
		createPmlLayers(getProperties());
		for (const auto name : { "Xmin", "Xmax", "Ymin", "Ymax", "Zmin", "Zmax" })
		{
			if (auto boundary = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty(name)))
			{
				const auto value = boundary->getValue();
				boundary->resetOptions(boundaryValues);
				boundary->setValue(value == "PML_8" ? "PML" : value);
			}
		}
	}
	getProperties().deleteProperty("Material Discretization", "General");
}

bool EntitySolverOpenEMS::updateFromProperties(void)
{
	bool updatePropertiesGrid = false;

	// Since there is a change now, we need to set the modified flag
	setModified();

	// Check and update the visibility
	
	/*EntityPropertiesSelection* problemType = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Problem type"));
	EntityPropertiesInteger* startFrequency = dynamic_cast<EntityPropertiesInteger*>(getProperties().getProperty("Start Frequency"));
	EntityPropertiesInteger* centerFrequency = dynamic_cast<EntityPropertiesInteger*>(getProperties().getProperty("Center Frequency"));
	EntityPropertiesInteger* endFrequency = dynamic_cast<EntityPropertiesInteger*>(getProperties().getProperty("End Frequency"));
	EntityPropertiesInteger* timestepSetting = dynamic_cast<EntityPropertiesInteger*>(getProperties().getProperty("Timesteps"));
	EntityPropertiesSelection* excitationType = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Ecitation type"));
	EntityPropertiesSelection* boundaryConditions = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Boundary Conditions"));*/
	
	getProperties().forceResetUpdateForAllProperties();

	return updatePropertiesGrid;
}

void EntitySolverOpenEMS::fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg)
{
	_menuCfg.addButton("Run", "Run", "ContextMenu/Run.png", ot::MenuButtonCfg::ButtonAction::TriggerButton)->setTriggerButton("OpenEMS/Solver/Run Solver");

	_menuCfg.addSeparator();

	EntitySolver::fillContextMenu(_requestData, _menuCfg);
}
