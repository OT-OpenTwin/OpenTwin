// @otlicense
// File: PortModeCalculation.cpp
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

#include "Application.h"
#include "FDTDSolver.h"
#include "PortModeFields.h"

#include "OTCADEntities/EntityGeneralWaveguidePort.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityMeshCartesian.h"
#include "OTModelEntities/EntityResultVtkComplex.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/Properties/PlaneProperties.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/UiComponent.h"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <thread>

std::string GeneralPort::fieldPath(const std::string& parent, const std::string& port, size_t mode,
	bool electric, double frequency, const std::string& unit)
{
	std::ostringstream path;
	path << parent << "/Port " << port << "/Mode " << mode << (electric ? "/E-Field (" : "/H-Field (")
		<< std::setprecision(12) << frequency << " " << unit << ")";
	return path.str();
}

std::vector<PortModeSolver::Mode> GeneralPort::solveModes(EntityBase& port, const CartesianFIT2D& fit, double frequencyHz)
{
	auto number = dynamic_cast<EntityPropertiesInteger*>(port.getProperties().getProperty("Number of modes"));
	const long count = number ? number->getValue() : 1;
	if (count < 1) throw std::runtime_error("Port " + port.getNameOnly() + ": number of modes must be positive.");
	if (fit.gradient().rows() < static_cast<size_t>(count))
		throw std::runtime_error("Port " + port.getNameOnly() + ": not enough active edges. Check the direction, mesh resolution and number of modes.");
	return PortModeSolver::solve(fit, frequencyHz, count);
}

std::vector<GeneralPort::ResultField> GeneralPort::resultFields(const std::string& parent, const std::string& port,
	double frequency, const std::string& unit, const Section& section, const CartesianFIT2D& fit,
	const std::vector<PortModeSolver::Mode>& modes)
{
	std::vector<ResultField> fields;
	fields.reserve(2 * modes.size());
	for (size_t i = 0; i < modes.size(); ++i)
	{
		for (bool electric : { true, false })
		{
			fields.push_back({ fieldPath(parent, port, i + 1, electric, frequency, unit), electric,
				makeField(section, fit, modes[i], electric) });
		}
	}
	return fields;
}

void GeneralPort::configureView(EntityVisVtkVectorVolumeComplex& view, const Section& section, bool electric)
{
	view.setResultType(EntityResultBase::CARTESIAN_CELL);
	view.setTreeItemEditable(true);
	view.setInitiallyHidden(true);
	view.registerCallbacks(ot::EntityCallbackBase::Callback::Properties | ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify, OT_INFO_SERVICE_TYPE_VisualizationService);
	view.createProperties();
	PropertiesVisCartesianVector vis;
	PlaneProperties plane;
	auto select = [&](const std::string& key, const std::string& value) {
		auto p = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(key));
		if (!p) throw std::runtime_error("Missing visualization property " + key);
		p->setValue(value);
		return p;
	};
	auto* type = select(vis.GetNameVisType(), vis.GetValueArrows2D());
	type->resetOptions(std::vector<std::string>{ vis.GetValueArrows2D(), vis.GetValueContour2D() });
	// Keep the complex vector defaults (phase projected at 0 degrees) so arrows retain their signs.
	const int axis = section.plane.normal;
	select(plane.GetPropertyNameNormal(), std::string(1, "XYZ"[axis]))->setReadOnly(true);
	const std::string center[] = { plane.GetPropertyNameCenterX(), plane.GetPropertyNameCenterY(), plane.GetPropertyNameCenterZ() };
	auto position = dynamic_cast<EntityPropertiesDouble*>(view.getProperties().getProperty(center[axis]));
	if (!position) throw std::runtime_error("Missing port plane position");
	position->setValue(section.mask.getPlanePosition());
	position->setReadOnly(true);
	view.updatePropertyVisibilities();
	view.getProperties().forceResetUpdateForAllProperties();
	view.setUnit(electric ? "V/m" : "A/m");
}

namespace
{
	std::unique_ptr<EntityBase> load(const std::string& path)
	{
		ot::EntityInformation info;
		if (!ot::ModelServiceAPI::getEntityInformation(path, info))
			throw std::runtime_error("Missing entity " + path);
		std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
		if (!entity) throw std::runtime_error("Cannot load " + path);
		return entity;
	}

	// Register both fields of all modes together, without changing existing FDTD results.
	struct Results
	{
		std::list<ot::UID> topology, versions, data, dataVersions, parents;
		std::list<bool> visible;

		void addData(EntityBase& entity, ot::UID parent)
		{
			data.push_back(entity.getEntityID());
			dataVersions.push_back(entity.getEntityStorageVersion());
			parents.push_back(parent);
		}

		void publish(const std::string& comment)
		{
			if (!topology.empty())
				ot::ModelServiceAPI::addEntitiesToModel(topology, versions, visible, data, dataVersions, parents, comment);
		}

		void store(Application& app, const GeneralPort::Section& section, const GeneralPort::ResultField& item)
		{
			const auto& [path, electric, field] = item;
			auto nextId = [&]() { return app.getModelComponent()->createEntityUID(); };
			EntityResultVtkComplex result(nextId(), nullptr, nullptr, nullptr);
			auto binary = [&](const std::string& xml) {
				auto blob = std::make_unique<EntityBinaryData>(nextId(), nullptr, nullptr, nullptr);
				// DataSourceVtkComplex passes these bytes to VTK as a C string.
				blob->setData(xml.c_str(), xml.size() + 1);
				blob->storeToDataBase();
				addData(*blob, result.getEntityID());
				return blob;
			};
			auto magnitude = binary(field.magnitude);
			auto phase = binary(field.phase);
			auto mag = magnitude.release();
			auto arg = phase.release();
			result.setComplexData(electric ? "E" : "H", EntityResultVtkComplex::VECTOR_COMPLEX_MAG_PHASE, mag, arg);
			result.setScaleFactor(1.);
			result.setNormalizationFactor(1.);
			result.storeToDataBase();

			EntityVisVtkVectorVolumeComplex view(nextId(), nullptr, nullptr, nullptr);
			view.setName(path);
			GeneralPort::configureView(view, section, electric);
			view.setSource(result.getEntityID(), result.getEntityStorageVersion());
			view.storeToDataBase();
			addData(result, view.getEntityID());
			topology.push_back(view.getEntityID());
			versions.push_back(view.getEntityStorageVersion());
			visible.push_back(false);
		}
	};
}

void FDTDSolver::storePortModeResults()
{
	Results results;
	for (const auto& [number, fields] : portModeFields)
	{
		for (const auto& field : fields)
			results.store(*application, portSections.at(number), field);
	}
	results.publish("Store port modes");
	portModeFields.clear();
}

void Application::handleCalculatePortModes()
{
	const auto solvers = getSelectedOpenEMSSolvers();
	if (solvers.size() != 1)
	{
		getUiComponent()->displayWarningPrompt("Select one OpenEMS solver or an item in its tree.");
		return;
	}
	std::thread(&Application::calculatePortModes, this, solvers.front()).detach();
}

void Application::calculatePortModes(std::string solverName)
{
	auto ui = getUiComponent();
	const ot::LockTypes lock(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);
	ui->lockUI(lock);
	try
	{
		auto solver = load(solverName);
		std::list<ot::EntityInformation> ports;
		ot::ModelServiceAPI::getEntityChildInformation(solverName + "/Ports", ports, false);
		ports.remove_if([](const ot::EntityInformation& info) {
			return info.getEntityType() != EntityGeneralWaveguidePort::className();
		});
		if (ports.empty()) throw std::runtime_error("No modal ports defined for " + solverName + ".");
		auto unitEntity = load("Units");
		auto units = dynamic_cast<EntityUnits*>(unitEntity.get());
		if (!units) throw std::runtime_error("Unable to load project units.");

		auto meshName = dynamic_cast<EntityPropertiesEntityList*>(solver->getProperties().getProperty("Mesh"));
		if (!meshName || meshName->getValueName().empty()) throw std::runtime_error("Assign a Cartesian mesh to the solver.");
		std::list<ot::EntityInformation> meshes;
		ot::ModelServiceAPI::getEntityChildInformation("Meshes", meshes, false);
		std::unique_ptr<EntityMeshCartesian> mesh(updateAndLoadMeshEntity(meshName->getValueName(), meshes));
		if (!mesh) throw std::runtime_error("Failed to load the port mesh.");
		ui->setProgressInformation("Calculating port modes", false);
		const std::string parent = solverName + "/Results/Port Modes";
		ot::ModelServiceAPI::deleteEntityFromModel(parent, false);

		Results results;
		size_t completed = 0;
		for (const auto& info : ports)
		{
			std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
			auto port = dynamic_cast<EntityGeneralWaveguidePort*>(entity.get());
			if (!port) throw std::runtime_error("Cannot load " + info.getEntityName());
			const std::string name = port->getNameOnly();
			const double f = GeneralPort::modeFrequency(*port, *solver);
			std::ostringstream label;
			label << "\nPort " << name << " (" << std::setprecision(12) << f << " " << units->getFrequencyUnit() << ")";
			ui->displayMessage(label.str() + "\n");

			const auto section = FDTDSolver::extractPortSection(*solver, *mesh, *port, false);
			const auto fit = GeneralPort::makeFit(section, units->getScaleToSIDimension());
			const auto modes = GeneralPort::solveModes(*port, fit, f * units->getScaleToSIFrequency());
			for (const auto& field : GeneralPort::resultFields(parent, name, f, units->getFrequencyUnit(), section, fit, modes))
				results.store(*this, section, field);
			std::ostringstream log;
			log << (section.plane.positive ? "+" : "-") << "XYZ"[section.plane.normal]
				<< " at " << section.mask.getPlanePosition() << "\n";
			for (size_t i = 0; i < modes.size(); ++i)
			{
				const auto& mode = modes[i];
				log << "Mode " << i + 1 << (mode.betaSquared > 0. ? " (1 W)" : " (evanescent, 1 var)")
					<< "  beta = " << std::setprecision(9) << mode.beta << " 1/m, residual = " << mode.residual;
				if (mode.lineImpedance) log << ", Zpi = " << *mode.lineImpedance << " Ohm";
				log << "\n";
			}
			ui->displayMessage(log.str());
			ui->setProgress(static_cast<int>(100 * ++completed / ports.size()));
		}
		results.publish("Calculate port modes");
		ui->displayMessage("Results stored in " + parent + "\n");
	}
	catch (const std::exception& e) { ui->displayMessage(std::string("Port mode calculation failed: ") + e.what() + "\n"); }
	catch (const std::string& error) { ui->displayMessage("Port mode calculation failed: " + error + "\n"); }
	catch (...) { ui->displayMessage("Port mode calculation failed.\n"); }
	ui->closeProgressInformation();
	ui->unlockUI(lock);
}
