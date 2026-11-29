// @otlicense
// File: EntitySolverCircuitSimulator.cpp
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

#include "OTModelEntities/EntitySolverCircuitSimulator.h"
#include "OTModelEntities/Properties/PropertyHelper.h"

#include <bsoncxx/builder/basic/array.hpp>

static EntityFactoryRegistrar<EntitySolverCircuitSimulator> registrar("EntitySolverCircuitSimulator");

EntitySolverCircuitSimulator::EntitySolverCircuitSimulator(ot::UID ID, EntityBase* parent, EntityObserver* obs, ModelState* ms) :
	EntitySolver(ID, parent, obs, ms)
{
}

EntitySolverCircuitSimulator::~EntitySolverCircuitSimulator()
{
}

void EntitySolverCircuitSimulator::createProperties(const std::string circuitFolderName, ot::UID circuitFolderID, const std::string circuitName)
{
	EntityPropertiesSelection::createProperty("Settings","Simulation Type", {".dc",".TRAN",".ac"}, ".dc", "default", getProperties());
	EntityPropertiesEntityList::createProperty("Settings", "Circuit", circuitFolderName, circuitFolderID, "", -1, "default", getProperties());
	

	createDCProperties();
	createTranProperties();
	createACProperties();
	

	SetVisibleDCSimulationParameters(true);
	SetVisibleTRANSimulationParameters(false);
	SetVisibleACSimulationParameters(false);
}


bool EntitySolverCircuitSimulator::setPropertyVisible(const std::string& _propertyName, bool _visible)
{
	EntityPropertiesBase* prop = getProperties().getProperty(_propertyName);
	if (prop == nullptr)
	{
		return false;
	}

	if (prop->getVisible() != _visible)
	{
		prop->setVisible(_visible);
		this->setModified();
		return true;
	}

	return false;
}

bool EntitySolverCircuitSimulator::SetVisibleDCSimulationParameters(bool visible)
{
	bool refresh = false;
	refresh |= setPropertyVisible("Element", visible);
	refresh |= setPropertyVisible("From", visible);
	refresh |= setPropertyVisible("To", visible);
	refresh |= setPropertyVisible("Step", visible);
	return refresh;
}

bool EntitySolverCircuitSimulator::SetVisibleTRANSimulationParameters(bool visible)
{
	bool showAdvanced = false;
	if (auto* advProp = dynamic_cast<EntityPropertiesBoolean*>(getProperties().getProperty("Advanced Options")))
	{
		showAdvanced = visible && advProp->getValue();
	}

	bool useTrapDamping = false;
	if (auto* methodProp = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Integration Method")))
	{
		useTrapDamping = (methodProp->getValue() == "trap");
	}

	bool useNewTrunc = false;
	if (auto* newTruncProp = dynamic_cast<EntityPropertiesBoolean*>(getProperties().getProperty("Voltage-Based LTE (newtrunc)")))
	{
		useNewTrunc = newTruncProp->getValue();
	}

	bool refresh = false;
	refresh |= setPropertyVisible("Duration", visible);
	refresh |= setPropertyVisible("TimeSteps", visible);
	refresh |= setPropertyVisible("Start Time", visible);
	refresh |= setPropertyVisible("Max Step Size", visible);
	refresh |= setPropertyVisible("Use Initial Conditions", visible);
	refresh |= setPropertyVisible("Output Timesteps", visible);
	refresh |= setPropertyVisible("Advanced Options", visible);

	refresh |= setPropertyVisible("Integration Method", showAdvanced);
	refresh |= setPropertyVisible("Max Integration Order", showAdvanced);
	refresh |= setPropertyVisible("Trap Damping (xmu)", showAdvanced && useTrapDamping);
	refresh |= setPropertyVisible("Matrix Solver", showAdvanced);
	refresh |= setPropertyVisible("Voltage-Based LTE (newtrunc)", showAdvanced);
	refresh |= setPropertyVisible("Truncation Tolerance (trtol)", showAdvanced && !useNewTrunc);
	refresh |= setPropertyVisible("LTE Rel. Tolerance (ltereltol)", showAdvanced && useNewTrunc);
	refresh |= setPropertyVisible("LTE Abs. Tolerance (lteabstol)", showAdvanced && useNewTrunc);
	refresh |= setPropertyVisible("LTE Factor (ltetrtol)", showAdvanced && useNewTrunc);
	refresh |= setPropertyVisible("Relative Tolerance (reltol)", showAdvanced);
	refresh |= setPropertyVisible("Voltage Tolerance (vntol)", showAdvanced);
	refresh |= setPropertyVisible("Current Tolerance (abstol)", showAdvanced);
	refresh |= setPropertyVisible("Max Iterations (itl4)", showAdvanced);
	refresh |= setPropertyVisible("Min Breakpoint Spacing (minbreak)", showAdvanced);
	refresh |= setPropertyVisible("Interpolate Output (interp)", showAdvanced);
	return refresh;
}

bool EntitySolverCircuitSimulator::SetVisibleACSimulationParameters(bool visible)
{
	bool refresh = false;
	refresh |= setPropertyVisible("Variation", visible);
	refresh |= setPropertyVisible("Number of Points", visible);
	refresh |= setPropertyVisible("Starting Frequency", visible);
	refresh |= setPropertyVisible("Final Frequency", visible);
	return refresh;
}



void EntitySolverCircuitSimulator::createDCProperties()
{
	EntityPropertiesEntityList* circuit = dynamic_cast<EntityPropertiesEntityList*>(getProperties().getProperty("Circuit"));
	std::string elementFolder = circuit->getValueName();
	ot::UID elementFolderID = circuit->getValueID();

	EntityPropertiesEntityList::createProperty("DC-Settings", "Element", elementFolder, elementFolderID, "", -1, "default", getProperties());

	
	//EntityPropertiesString::createProperty("DC-Settings", "Element","v1", "default", getProperties());
	EntityPropertiesString::createProperty("DC-Settings", "From", "0", "default", getProperties());
	EntityPropertiesString::createProperty("DC-Settings", "To", "100", "default", getProperties());
	EntityPropertiesString::createProperty("DC-Settings", "Step", "10", "default", getProperties());
}

void EntitySolverCircuitSimulator::createTranProperties()
{
	// Core .TRAN command parameters: .TRAN tstep tstop [tstart [tmax]] [uic]
	EntityPropertiesString::createProperty("TRAN-Settings", "Duration", "10ms", "default", getProperties())
		->setToolTip("Total transient simulation stop time (tstop), e.g. 10ms, 100us.");
	EntityPropertiesString::createProperty("TRAN-Settings", "TimeSteps", "1ms", "default", getProperties())
		->setToolTip("Suggested output/computing time step increment (tstep), e.g. 1ms, 1us.");
	EntityPropertiesString::createProperty("TRAN-Settings", "Start Time", "", "default", getProperties())
		->setToolTip("Optional start time (tstart) to begin recording output data. Leave empty for 0.");
	EntityPropertiesString::createProperty("TRAN-Settings", "Max Step Size", "", "default", getProperties())
		->setToolTip("Optional maximum internal time step (tmax), e.g. 10us. Leave empty for ngspice automatic default.");
	EntityPropertiesBoolean::createProperty("TRAN-Settings", "Use Initial Conditions", false, "default", getProperties())
		->setToolTip("Skip initial DC operating point calculation and use initial conditions (uic).");
	EntityPropertiesBoolean::createProperty("TRAN-Settings", "Output Timesteps", false, "default", getProperties())
		->setToolTip("Output the transient timestep size (dt) as an additional 1D result plot (TRAN-Timestep).");
	EntityPropertiesBoolean::createProperty("TRAN-Settings", "Advanced Options", false, "default", getProperties())
		->setToolTip("Enable and show advanced transient timestep and integration options (.options). When disabled, ngspice default solver options are used.");

	// Transient timestep & integration control (.options)
	EntityPropertiesSelection::createProperty("TRAN-Timestep Control", "Integration Method", { "trap", "gear" }, "trap", "default", getProperties())
		->setToolTip("Numerical integration method: trapezoidal (trap) or Gear/BDF (gear).");
	EntityPropertiesInteger::createProperty("TRAN-Timestep Control", "Max Integration Order", 2, 1, 6, "default", getProperties())
		->setToolTip("Maximum integration order (maxord): 1-2 for trap, 1-6 for gear.");

	EntityPropertiesDouble* xmuProp = EntityPropertiesDouble::createProperty("TRAN-Timestep Control", "Trap Damping (xmu)", 0.5, 0.0, 0.5, "default", getProperties());
	xmuProp->setDecimalPlaces(3);
	xmuProp->setToolTip("Trapezoidal damping coefficient (xmu): 0.5 = standard trapezoidal, 0.49 = damped against ringing, 0.0 = Backward Euler.");

	EntityPropertiesSelection::createProperty("TRAN-Timestep Control", "Matrix Solver", { "Sparse", "KLU" }, "Sparse", "default", getProperties())
		->setToolTip("Direct linear matrix solver: Sparse 1.3 (default) or KLU (faster for large circuits).");

	EntityPropertiesBoolean::createProperty("TRAN-Timestep Control", "Voltage-Based LTE (newtrunc)", false, "default", getProperties())
		->setToolTip("Enable ngspice-46/47 voltage-based local truncation error timestep control (.options newtrunc).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "Truncation Tolerance (trtol)", "7", "default", getProperties())
		->setToolTip("Standard charge-based truncation error factor (trtol, default 7). Smaller values tighten timestep control.");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "LTE Rel. Tolerance (ltereltol)", "1e-3", "default", getProperties())
		->setToolTip("Relative voltage truncation error tolerance for newtrunc (ltereltol, default 1e-3).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "LTE Abs. Tolerance (lteabstol)", "1e-6", "default", getProperties())
		->setToolTip("Absolute voltage truncation error tolerance for newtrunc (lteabstol, default 1e-6).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "LTE Factor (ltetrtol)", "500", "default", getProperties())
		->setToolTip("Truncation error scaling factor for newtrunc (ltetrtol, ngspice default 500).");

	EntityPropertiesString::createProperty("TRAN-Timestep Control", "Relative Tolerance (reltol)", "1e-3", "default", getProperties())
		->setToolTip("Relative error tolerance for voltages and currents (reltol, default 1e-3).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "Voltage Tolerance (vntol)", "1e-6", "default", getProperties())
		->setToolTip("Absolute node voltage error tolerance (vntol, default 1e-6).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "Current Tolerance (abstol)", "1e-12", "default", getProperties())
		->setToolTip("Absolute branch current error tolerance (abstol, default 1e-12).");
	EntityPropertiesInteger::createProperty("TRAN-Timestep Control", "Max Iterations (itl4)", 10, 1, 10000, "default", getProperties())
		->setToolTip("Upper Newton-Raphson iteration limit per transient timepoint (itl4, default 10).");
	EntityPropertiesString::createProperty("TRAN-Timestep Control", "Min Breakpoint Spacing (minbreak)", "", "default", getProperties())
		->setToolTip("Optional minimum time spacing between breakpoints (minbreak). Leave empty for ngspice automatic default.");
	EntityPropertiesBoolean::createProperty("TRAN-Timestep Control", "Interpolate Output (interp)", false, "default", getProperties())
		->setToolTip("Interpolate transient output onto the uniform TimeSteps (tstep) grid (.options interp).");
}

void EntitySolverCircuitSimulator::createACProperties()
{
	EntityPropertiesSelection::createProperty("AC-Properties", "Variation", { "dec","oct","lin" }, "lin", "default", getProperties());
	EntityPropertiesString::createProperty("AC-Properties", "Number of Points", "100", "default", getProperties());
	EntityPropertiesString::createProperty("AC-Properties", "Starting Frequency", "1", "default", getProperties());
	EntityPropertiesString::createProperty("AC-Properties", "Final Frequency", "100HZ", "default", getProperties());
}

bool EntitySolverCircuitSimulator::updateFromProperties()
{

	bool refresh = false;
	
	// Now we need to update the entity after a property change
	assert(getProperties().anyPropertyNeedsUpdate());

	// Since there is a change now, we need to set the modified flag
	setModified();

	auto baseProperty = getProperties().getProperty("Simulation Type");
	auto selectionProperty = dynamic_cast<EntityPropertiesSelection*>(baseProperty);

	EntityPropertiesEntityList* circuit = dynamic_cast<EntityPropertiesEntityList*>(getProperties().getProperty("Circuit"));
	std::string elementFolder = circuit->getValueName();
	ot::UID elementFolderID = circuit->getValueID();
	
	EntityPropertiesEntityList* element = dynamic_cast<EntityPropertiesEntityList*>(getProperties().getProperty("Element"));
	if (element->getEntityContainerName() != elementFolder || element->getEntityContainerID() != elementFolderID)
	{
		element->setEntityContainerName(elementFolder);
		element->setEntityContainerID(elementFolderID);
		refresh = true;
	}
	

	if (selectionProperty->getValue() == ".dc")
	{
		refresh |= SetVisibleDCSimulationParameters(true);
		refresh |= SetVisibleTRANSimulationParameters(false);
		refresh |= SetVisibleACSimulationParameters(false);
	}
	else if(selectionProperty->getValue() == ".TRAN")
	{
		if (auto* methodProp = dynamic_cast<EntityPropertiesSelection*>(getProperties().getProperty("Integration Method")))
		{
			if (methodProp->getValue() == "trap")
			{
				if (auto* maxOrdProp = dynamic_cast<EntityPropertiesInteger*>(getProperties().getProperty("Max Integration Order")))
				{
					if (maxOrdProp->getValue() > 2)
					{
						maxOrdProp->setValue(2);
						refresh = true;
					}
				}
			}
		}

		refresh |= SetVisibleDCSimulationParameters(false);
		refresh |= SetVisibleTRANSimulationParameters(true);
		refresh |= SetVisibleACSimulationParameters(false);
	}
	else
	{
		refresh |= SetVisibleDCSimulationParameters(false);
		refresh |= SetVisibleTRANSimulationParameters(false);
		refresh |= SetVisibleACSimulationParameters(true);

	}

	getProperties().forceResetUpdateForAllProperties();

	
	return refresh;
}

void EntitySolverCircuitSimulator::setCircuitFolder(const std::string _circuitFolderName, ot::UID _circuitFolderID) {
	EntityPropertiesEntityList* circuit = PropertyHelper::getEntityListProperty(this, "Circuit");
	if (circuit == nullptr) {
		OT_LOG_E("Failed to get 'Circuit' property in EntitySolverCircuitSimulator");
		return;
	}
	circuit->setValueName(_circuitFolderName);
	circuit->setValueID(_circuitFolderID);

	EntityPropertiesEntityList* element = PropertyHelper::getEntityListProperty(this, "Element");
	if (element != nullptr) {
		element->setEntityContainerName(_circuitFolderName);
		element->setEntityContainerID(_circuitFolderID);
	}

	this->setModified();
}

void EntitySolverCircuitSimulator::fillContextMenu(const ot::MenuRequestData* _requestData, ot::MenuCfg& _menuCfg)
{
	_menuCfg.addButton("Run", "Run", "ContextMenu/Run.png", ot::MenuButtonCfg::ButtonAction::TriggerButton)->setTriggerButton("Circuit Simulator/Simulate/Run Simulation");

	_menuCfg.addSeparator();

	EntitySolver::fillContextMenu(_requestData, _menuCfg);
}
