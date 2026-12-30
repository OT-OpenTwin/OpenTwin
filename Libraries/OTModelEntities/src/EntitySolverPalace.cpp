// @otlicense
// File: EntitySolverPalace.cpp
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

#include "OTModelEntities/EntitySolverPalace.h"

#include <array>
#include <utility>

static EntityFactoryRegistrar<EntitySolverPalace> registrar("EntitySolverPalace");

namespace {

constexpr const char* kCategory = "PalaceSolver";

void updatePropertyVisibility(EntityProperties& _properties, const char* _group, const char* _name, bool _visible, bool& _changed)
{
	EntityPropertiesBase* prop = _properties.getProperty(_name, _group);
	if (prop == nullptr)
	{
		return;
	}
	if (prop->getVisible() != _visible)
	{
		_changed = true;
	}
	prop->setVisible(_visible);
}

} // namespace

EntitySolverPalace::EntitySolverPalace(ot::UID _ID, EntityBase* _parent, EntityObserver* _obs, ModelState* _ms)
	: EntitySolver(_ID, _parent, _obs, _ms)
{
}

void EntitySolverPalace::createProperties(std::string& _meshFolderName, ot::UID& _meshFolderID, std::string& _meshName, ot::UID& _meshID)
{
	getProperties().createProperty(new EntityPropertiesEntityList("Mesh", _meshFolderName, _meshFolderID, _meshName, _meshID), "General");

	EntityPropertiesSelection::createProperty("General", "Problem type", { "Eigenmode", "Driven", "Electrostatics" }, "Eigenmode", kCategory, getProperties());
	EntityPropertiesInteger::createProperty("General", "Order", 2, 1, 4, kCategory, getProperties())
		->setToolTip("Finite element basis order p (1..4).");

	// WSL2 & parallel execution configuration
	EntityPropertiesString::createProperty("WSL & Execution", "WSL Distribution", "Auto", kCategory, getProperties())
		->setToolTip("WSL2 distribution name (e.g. Ubuntu, FedoraLinux-44). Leave as 'Auto' to detect via OT_PALACE_WSL_DISTRO or the first WSL2 distribution with AWS Palace installed.");
	EntityPropertiesString::createProperty("WSL & Execution", "Palace Binary Path", "auto", kCategory, getProperties())
		->setToolTip("Path to the AWS Palace executable inside WSL2 (supports ~ / $HOME). Leave as 'auto' to resolve via OT_PALACE_BIN / PALACE_BIN, PATH ('palace'), $HOME/palace_install/bin/palace, or /opt/palace/bin/palace.");
	EntityPropertiesInteger::createProperty("WSL & Execution", "MPI Processes", 2, 1, 128, kCategory, getProperties())
		->setToolTip("Number of OpenMPI ranks (-np).");
	EntityPropertiesSelection::createProperty("WSL & Execution", "Device", { "CPU", "GPU" }, "CPU", kCategory, getProperties());
	EntityPropertiesSelection::createProperty("WSL & Execution", "I/O Staging Mode", { "Native VHDX (/var/tmp)", "Shared Host (/mnt/c)" }, "Native VHDX (/var/tmp)", kCategory, getProperties())
		->setToolTip("Use persistent Linux /var/tmp inside VHDX to avoid Plan9 overhead and systemd /tmp tmpfs overlays.");

	// Eigenmode properties
	EntityPropertiesInteger::createProperty("Eigenmode", "Number of modes", 5, 1, 1000, kCategory, getProperties());
	EntityPropertiesDouble::createProperty("Eigenmode", "Target frequency (GHz)", 0.1, kCategory, getProperties())
		->setToolTip("Shift-and-invert target frequency in GHz.");
	EntityPropertiesInteger::createProperty("Eigenmode", "Save modes", 5, 0, 1000, kCategory, getProperties())
		->setToolTip("Number of mode fields written for ParaView / 3D VTU visualization.");

	// Driven properties
	EntityPropertiesDouble::createProperty("Driven", "Min frequency (GHz)", 1.0, kCategory, getProperties());
	EntityPropertiesDouble::createProperty("Driven", "Max frequency (GHz)", 10.0, kCategory, getProperties());
	EntityPropertiesDouble::createProperty("Driven", "Frequency step (GHz)", 1.0, kCategory, getProperties());
	EntityPropertiesInteger::createProperty("Driven", "Save step", 1, 0, 10000, kCategory, getProperties());

	// Electrostatics properties
	EntityPropertiesInteger::createProperty("Electrostatics", "Save fields", 1, 0, 1000, kCategory, getProperties());

	// Linear solver properties
	EntityPropertiesSelection::createProperty("Linear Solver", "Preconditioner", { "Default", "BoomerAMG", "SuperLU", "MUMPS" }, "Default", kCategory, getProperties());
	EntityPropertiesSelection::createProperty("Linear Solver", "Krylov Solver", { "GMRES", "CG", "FGMRES" }, "GMRES", kCategory, getProperties());
	EntityPropertiesDouble::createProperty("Linear Solver", "Tolerance", 1e-9, kCategory, getProperties());
	EntityPropertiesInteger::createProperty("Linear Solver", "Max iterations", 200, 1, 100000, kCategory, getProperties());

	// Specials
	EntityPropertiesBoolean::createProperty("Specials", "Debug", false, kCategory, getProperties())
		->setToolTip("Keep temporary WSL2 working directory and generated config.json after simulation.");

	synchronizeVisibility();
	getProperties().forceResetUpdateForAllProperties();
}

bool EntitySolverPalace::updateFromProperties(void)
{
	setModified();

	const bool updatePropertiesGrid = synchronizeVisibility();
	getProperties().forceResetUpdateForAllProperties();

	return updatePropertiesGrid;
}

void EntitySolverPalace::readSpecificDataFromDataBase(const bsoncxx::document::view& _doc_view, std::map<ot::UID, EntityBase*>& _entityMap)
{
	EntitySolver::readSpecificDataFromDataBase(_doc_view, _entityMap);
	synchronizeVisibility();
	getProperties().forceResetUpdateForAllProperties();
}

bool EntitySolverPalace::synchronizeVisibility(void)
{
	auto* problemTypeProp = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Problem type", "General"));
	if (problemTypeProp == nullptr)
	{
		return false;
	}

	const std::string& mode = problemTypeProp->getValue();
	const bool isEigenmode = (mode == "Eigenmode");
	const bool isDriven = (mode == "Driven");
	const bool isElectrostatics = (mode == "Electrostatics");

	bool changed = false;
	const std::array<std::pair<const char*, const char*>, 3> eigenProps{{
		{"Eigenmode", "Number of modes"},
		{"Eigenmode", "Target frequency (GHz)"},
		{"Eigenmode", "Save modes"}
	}};
	for (const auto& [group, name] : eigenProps)
	{
		updatePropertyVisibility(getProperties(), group, name, isEigenmode, changed);
	}

	const std::array<std::pair<const char*, const char*>, 4> drivenProps{{
		{"Driven", "Min frequency (GHz)"},
		{"Driven", "Max frequency (GHz)"},
		{"Driven", "Frequency step (GHz)"},
		{"Driven", "Save step"}
	}};
	for (const auto& [group, name] : drivenProps)
	{
		updatePropertyVisibility(getProperties(), group, name, isDriven, changed);
	}

	updatePropertyVisibility(getProperties(), "Electrostatics", "Save fields", isElectrostatics, changed);

	return changed;
}

void EntitySolverPalace::fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg)
{
	_menuCfg.addButton("Run", "Run", "ContextMenu/Run.png", ot::MenuButtonCfg::ButtonAction::TriggerButton)->setTriggerButton("Palace/Solver/Run Solver");

	_menuCfg.addSeparator();

	EntitySolver::fillContextMenu(_requestData, _menuCfg);
}
