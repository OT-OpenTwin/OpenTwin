// @otlicense
// File: SimulationStrategy.cpp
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

// Open Twin Header
#include "OTCore/Logging/Logger.h"

// Service Header
#include "SimulationStrategy.h"
#include "Application.h"

// std Header
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <vector>

namespace {
	std::string trimWhitespace(const std::string& _value)
	{
		const size_t first = _value.find_first_not_of(" \t\r\n");
		if (first == std::string::npos)
		{
			return "";
		}
		const size_t last = _value.find_last_not_of(" \t\r\n");
		return _value.substr(first, last - first + 1);
	}

	std::string getTrimmedStringProperty(EntityBase* _entity, const std::string& _name)
	{
		if (!_entity) return "";
		auto* prop = dynamic_cast<EntityPropertiesString*>(_entity->getProperties().getProperty(_name));
		return prop ? trimWhitespace(prop->getValue()) : "";
	}

	bool getBoolProperty(EntityBase* _entity, const std::string& _name, bool _defaultValue = false)
	{
		if (!_entity) return _defaultValue;
		auto* prop = dynamic_cast<EntityPropertiesBoolean*>(_entity->getProperties().getProperty(_name));
		return prop ? prop->getValue() : _defaultValue;
	}

	std::string formatDoubleClassic(double _value)
	{
		std::ostringstream oss;
		oss.imbue(std::locale::classic());
		oss << _value;
		return oss.str();
	}
}

std::string DCSimulationStrategy::getVoltageSourceNetlistType(VoltageSource* _voltageSource) const
{
	_voltageSource->setType("DC");
	return "DC " + _voltageSource->getValue();
}

std::string DCSimulationStrategy::generateSimulationLine(EntityBase* _solverEntity, const ElementNamingRegistry& _elementNamingRegistry) const
{
	EntityPropertiesBase* elementsProperty = _solverEntity->getProperties().getProperty("Element");
	if(!elementsProperty)
	{
		OT_LOG_E("Failed to retrieve the 'Elements' property from the solver entity.");
		return "failed";
	}

	auto* elementListProperty = dynamic_cast<EntityPropertiesEntityList*>(elementsProperty);
	if(!elementListProperty)
	{
		OT_LOG_E("Failed to retrieve the 'Elements' property from the solver entity.");
		return "failed";
	}

	std::string element = Application::instance()->extractStringAfterDelimiter(elementListProperty->getValueName(), '/', 2);
	if (element == "failed") {
		OT_LOG_E("No Element for DC Simulation found or selected!");
		return "failed";
	}

	std::string netlistName = _elementNamingRegistry.getNetlistName(element);
	EntityPropertiesBase* fromProperty = _solverEntity->getProperties().getProperty("From");
	EntityPropertiesBase* toProperty = _solverEntity->getProperties().getProperty("To");
	EntityPropertiesBase* stepProperty = _solverEntity->getProperties().getProperty("Step");
	if(fromProperty == nullptr || toProperty == nullptr || stepProperty == nullptr) 
	{
		OT_LOG_E("Failed to retrieve one or more properties from the solver entity.");
		return "failed";
	}

	auto* from = dynamic_cast<EntityPropertiesString*>(fromProperty);
	auto* to = dynamic_cast<EntityPropertiesString*>(toProperty);
	auto* step = dynamic_cast<EntityPropertiesString*>(stepProperty);
	if(!from || !to || !step) 
	{
		OT_LOG_E("One or more properties are not of type EntityPropertiesString.");
		return "failed";
	}


	return ".dc " + netlistName + " " + from->getValue() + " " + to->getValue() + " " + step->getValue();
}

std::string ACSimulationStrategy::getVoltageSourceNetlistType(VoltageSource* _voltageSource) const
{
	_voltageSource->setType("AC");
	return "DC 0 AC " + _voltageSource->getAmplitude();
}

std::string ACSimulationStrategy::generateSimulationLine(EntityBase* _solverEntity, const ElementNamingRegistry& _elementNamingRegistry) const
{
	EntityPropertiesBase* variationProperty = _solverEntity->getProperties().getProperty("Variation");
	EntityPropertiesBase* npProperty = _solverEntity->getProperties().getProperty("Number of Points");
	EntityPropertiesBase* fStartProperty = _solverEntity->getProperties().getProperty("Starting Frequency");
	EntityPropertiesBase* fEndProperty = _solverEntity->getProperties().getProperty("Final Frequency");

	if(variationProperty == nullptr || npProperty == nullptr || fStartProperty == nullptr || fEndProperty == nullptr) {
		OT_LOG_E("Failed to retrieve one or more properties from the solver entity.");
		return "failed";
	}

	auto* variation = dynamic_cast<EntityPropertiesSelection*>(variationProperty);
	auto* np = dynamic_cast<EntityPropertiesString*>(npProperty);
	auto* fStart = dynamic_cast<EntityPropertiesString*>(fStartProperty);
	auto* fEnd = dynamic_cast<EntityPropertiesString*>(fEndProperty);

	if(!variation || !np || !fStart || !fEnd) {
		OT_LOG_E("One or more properties are not of the expected type.");
		return "failed";
	}

	return ".ac " + variation->getValue() + " " + np->getValue() + " " + fStart->getValue() + " " + fEnd->getValue();
}

std::string TRANSimulationStrategy::getVoltageSourceNetlistType(VoltageSource* _voltageSource) const
{
	_voltageSource->setType("TRAN");
	if (!_voltageSource->getFunction().empty())
	{
		return _voltageSource->getFunction();
	}
	else
	{
		return "DC " + _voltageSource->getValue();
	}
}

std::string TRANSimulationStrategy::generateSimulationLine(EntityBase* _solverEntity, const ElementNamingRegistry& _elementNamingRegistry) const
{
	EntityPropertiesBase* durationProperty = _solverEntity->getProperties().getProperty("Duration");
	EntityPropertiesBase* timeStepsProperty = _solverEntity->getProperties().getProperty("TimeSteps");

	if(durationProperty == nullptr || timeStepsProperty == nullptr) {
		OT_LOG_E("Failed to retrieve one or more properties from the solver entity.");
		return "failed";
	}

	auto* duration = dynamic_cast<EntityPropertiesString*>(durationProperty);
	auto* timeSteps = dynamic_cast<EntityPropertiesString*>(timeStepsProperty);

	if(!duration || !timeSteps) {
		OT_LOG_E("One or more properties are not of the expected type.");
		return "failed";
	}

	const std::string tstep = trimWhitespace(timeSteps->getValue());
	const std::string tstop = trimWhitespace(duration->getValue());
	if (tstep.empty() || tstop.empty()) {
		OT_LOG_E("Duration and TimeSteps must not be empty for transient simulation.");
		return "failed";
	}

	const std::string tstart = getTrimmedStringProperty(_solverEntity, "Start Time");
	const std::string tmax = getTrimmedStringProperty(_solverEntity, "Max Step Size");
	const bool uic = getBoolProperty(_solverEntity, "Use Initial Conditions", false);

	// SPICE syntax: .TRAN tstep tstop [tstart [tmax]] [uic]
	// If tmax is specified without tstart, tstart must be explicitly set to 0 because arguments are positional.
	std::string simLine = ".TRAN " + tstep + " " + tstop;
	if (!tmax.empty()) {
		simLine += " " + (tstart.empty() ? "0" : tstart) + " " + tmax;
	}
	else if (!tstart.empty()) {
		simLine += " " + tstart;
	}

	if (uic) {
		simLine += " uic";
	}

	return simLine;
}

std::string TRANSimulationStrategy::generateOptionsLine(EntityBase* _solverEntity) const
{
	if (!_solverEntity) {
		return "";
	}

	// Only emit custom .options when Advanced Options are enabled (keeps hidden options from taking effect silently)
	if (auto* advProp = dynamic_cast<EntityPropertiesBoolean*>(_solverEntity->getProperties().getProperty("Advanced Options"))) {
		if (!advProp->getValue()) {
			return "";
		}
	}

	std::vector<std::string> opts;

	// Integration method: trap (default) or gear
	std::string method = "trap";
	if (auto* methodProp = dynamic_cast<EntityPropertiesSelection*>(_solverEntity->getProperties().getProperty("Integration Method"))) {
		method = trimWhitespace(methodProp->getValue());
		if (method == "gear") {
			opts.push_back("method=gear");
		}
		else {
			method = "trap";
		}
	}

	// Maximum integration order: 1-2 for trap, 1-6 for gear (ngspice default: 2)
	if (auto* maxOrdProp = dynamic_cast<EntityPropertiesInteger*>(_solverEntity->getProperties().getProperty("Max Integration Order"))) {
		const long maxAllowed = (method == "gear") ? 6L : 2L;
		const long maxOrd = std::clamp(maxOrdProp->getValue(), 1L, maxAllowed);
		if (maxOrd != 2L) {
			opts.push_back("maxord=" + std::to_string(maxOrd));
		}
	}

	// Trapezoidal damping coefficient xmu (ngspice default: 0.5, applies to trap only)
	if (method == "trap") {
		if (auto* xmuProp = dynamic_cast<EntityPropertiesDouble*>(_solverEntity->getProperties().getProperty("Trap Damping (xmu)"))) {
			const double xmu = std::clamp(xmuProp->getValue(), 0.0, 0.5);
			if (std::abs(xmu - 0.5) > 1e-9) {
				opts.push_back("xmu=" + formatDoubleClassic(xmu));
			}
		}
	}

	// Direct linear solver: Sparse 1.3 (default) or KLU
	if (auto* solverProp = dynamic_cast<EntityPropertiesSelection*>(_solverEntity->getProperties().getProperty("Matrix Solver"))) {
		if (trimWhitespace(solverProp->getValue()) == "KLU") {
			opts.push_back("klu");
		}
	}

	// Truncation error timestep control: standard charge-based (trtol) vs ngspice-46/47 voltage-based (newtrunc)
	const bool useNewTrunc = getBoolProperty(_solverEntity, "Voltage-Based LTE (newtrunc)", false);
	if (useNewTrunc) {
		opts.push_back("newtrunc");

		const std::string lteReltol = getTrimmedStringProperty(_solverEntity, "LTE Rel. Tolerance (ltereltol)");
		if (!lteReltol.empty()) {
			opts.push_back("ltereltol=" + lteReltol);
		}

		const std::string lteAbstol = getTrimmedStringProperty(_solverEntity, "LTE Abs. Tolerance (lteabstol)");
		if (!lteAbstol.empty()) {
			opts.push_back("lteabstol=" + lteAbstol);
		}

		const std::string lteTrtol = getTrimmedStringProperty(_solverEntity, "LTE Factor (ltetrtol)");
		if (!lteTrtol.empty()) {
			opts.push_back("ltetrtol=" + lteTrtol);
		}
	}
	else {
		const std::string trtol = getTrimmedStringProperty(_solverEntity, "Truncation Tolerance (trtol)");
		if (!trtol.empty() && trtol != "7" && trtol != "7.0") {
			opts.push_back("trtol=" + trtol);
		}
	}

	// Convergence & error tolerances
	const std::string reltol = getTrimmedStringProperty(_solverEntity, "Relative Tolerance (reltol)");
	if (!reltol.empty() && reltol != "1e-3") {
		opts.push_back("reltol=" + reltol);
	}

	const std::string vntol = getTrimmedStringProperty(_solverEntity, "Voltage Tolerance (vntol)");
	if (!vntol.empty() && vntol != "1e-6") {
		opts.push_back("vntol=" + vntol);
	}

	const std::string abstol = getTrimmedStringProperty(_solverEntity, "Current Tolerance (abstol)");
	if (!abstol.empty() && abstol != "1e-12") {
		opts.push_back("abstol=" + abstol);
	}

	// Transient Newton-Raphson iteration limit (ngspice default: 10)
	if (auto* itl4Prop = dynamic_cast<EntityPropertiesInteger*>(_solverEntity->getProperties().getProperty("Max Iterations (itl4)"))) {
		const long itl4 = itl4Prop->getValue();
		if (itl4 > 0L && itl4 != 10L) {
			opts.push_back("itl4=" + std::to_string(itl4));
		}
	}

	// Minimum spacing between breakpoints (optional)
	const std::string minbreak = getTrimmedStringProperty(_solverEntity, "Min Breakpoint Spacing (minbreak)");
	if (!minbreak.empty()) {
		opts.push_back("minbreak=" + minbreak);
	}

	// Interpolate transient output onto uniform tstep grid
	if (getBoolProperty(_solverEntity, "Interpolate Output (interp)", false)) {
		opts.push_back("interp");
	}

	if (opts.empty()) {
		return "";
	}

	std::string optionsLine = ".options";
	for (const std::string& token : opts) {
		optionsLine += " " + token;
	}
	return optionsLine;
}

std::unique_ptr<SimulationStrategy> createSimulationStrategy(const std::string& _simulationType)
{
	if(_simulationType == ".dc") 
	{
		return std::make_unique<DCSimulationStrategy>();
	} 
	else if(_simulationType == ".TRAN") 
	{
		return std::make_unique<TRANSimulationStrategy>();
	} 
	else 
	{
		return std::make_unique<ACSimulationStrategy>();
	}
}
