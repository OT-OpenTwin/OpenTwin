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

#include "OTCADEntities/EntityWaveguidePort.h"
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

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <thread>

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
	select(vis.GetNameVisType(), vis.GetValueContour2D());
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

		void store(Application& app, const std::string& path, const GeneralPort::Section& section,
			const GeneralPort::FieldData& field, bool electric)
		{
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
			view.setName(path + (electric ? "/E-Field" : "/H-Field"));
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

void Application::handleCalculatePortModes()
{
	std::list<ot::EntityInformation> selection;
	ot::ModelServiceAPI::getSelectedEntityInformation(selection);
	const auto solvers = getSelectedOpenEMSSolvers();
	if (selection.size() != 1 || solvers.size() != 1 || selection.front().getEntityType() != EntityGeneralWaveguidePort::className())
	{
		getUiComponent()->displayWarningPrompt("Select one general waveguide port in the OpenEMS solver tree.");
		return;
	}
	std::thread(&Application::calculatePortModes, this, selection.front(), solvers.front()).detach();
}

void Application::calculatePortModes(ot::EntityInformation selected, std::string solverName)
{
	auto ui = getUiComponent();
	const ot::LockTypes lock(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);
	ui->lockUI(lock);
	try
	{
		auto solver = load(solverName);
		auto entity = load(selected.getEntityName());
		auto port = dynamic_cast<EntityGeneralWaveguidePort*>(entity.get());
		auto unitEntity = load("Units");
		auto units = dynamic_cast<EntityUnits*>(unitEntity.get());
		if (!port || !units) throw std::runtime_error("Unable to load port or project units.");
		auto& props = port->getProperties();
		auto number = dynamic_cast<EntityPropertiesInteger*>(props.getProperty("Number of modes"));
		auto frequency = dynamic_cast<EntityPropertiesDouble*>(props.getProperty("Mode frequency"));
		const long count = number ? number->getValue() : 1;
		double f = frequency ? frequency->getValue() : 0.;
		if (f == 0.)
		{
			auto minF = dynamic_cast<EntityPropertiesDouble*>(solver->getProperties().getProperty("Fmin"));
			auto maxF = dynamic_cast<EntityPropertiesDouble*>(solver->getProperties().getProperty("Fmax"));
			if (minF && maxF) f = 0.5 * (minF->getValue() + maxF->getValue());
		}
		if (!(f > 0.) || !std::isfinite(f)) throw std::runtime_error("Set a positive mode frequency or solver frequency range.");
		if (count < 1) throw std::runtime_error("Number of modes must be positive.");

		auto meshName = dynamic_cast<EntityPropertiesEntityList*>(solver->getProperties().getProperty("Mesh"));
		if (!meshName || meshName->getValueName().empty()) throw std::runtime_error("Assign a Cartesian mesh to the solver.");
		std::list<ot::EntityInformation> meshes;
		ot::ModelServiceAPI::getEntityChildInformation("Meshes", meshes, false);
		std::unique_ptr<EntityMeshCartesian> mesh(updateAndLoadMeshEntity(meshName->getValueName(), meshes));
		if (!mesh) throw std::runtime_error("Failed to load the port mesh.");
		ui->setProgressInformation("Calculating port modes", true);
		const auto section = FDTDSolver::extractPortSection(*solver, *mesh, *port);
		const auto fit = GeneralPort::makeFit(section, units->getScaleToSIDimension());
		if (fit.gradient().rows() < static_cast<size_t>(count))
			throw std::runtime_error("Not enough active port edges. Check the direction, mesh resolution and number of modes.");
		const auto modes = PortModeSolver::solve(fit, f * units->getScaleToSIFrequency(), count);
		const std::string parent = solverName + "/Results/Port Modes";
		std::ostringstream label;
		label << "Port " << port->getNameOnly() << " (" << std::setprecision(12) << f << " " << units->getFrequencyUnit() << ")";
		const std::string base = parent + "/" + label.str();
		std::string folder = base;
		const auto existing = ot::ModelServiceAPI::getListOfFolderItems(parent);
		for (int run = 2; std::find(existing.begin(), existing.end(), folder) != existing.end(); ++run)
			folder = base + " (" + std::to_string(run) + ")";

		Results results;
		std::ostringstream log;
		log << "\n" << label.str() << "  " << (section.plane.positive ? "+" : "-") << "XYZ"[section.plane.normal]
			<< " at " << section.mask.getPlanePosition() << "\n";
		for (size_t i = 0; i < modes.size(); ++i)
		{
			const auto& mode = modes[i];
			const std::string path = folder + "/Mode " + std::to_string(i + 1);
			for (bool electric : { true, false })
				results.store(*this, path, section, GeneralPort::makeField(section, fit, mode, electric), electric);
			log << "Mode " << i + 1 << (mode.betaSquared > 0. ? " (1 W)" : " (evanescent, 1 var)")
				<< "  beta = " << std::setprecision(9) << mode.beta << " 1/m, residual = " << mode.residual << "\n";
		}
		ot::ModelServiceAPI::addEntitiesToModel(results.topology, results.versions, results.visible,
			results.data, results.dataVersions, results.parents, "Calculate port modes");
		ui->displayMessage(log.str() + "Results stored in " + folder + "\n");
	}
	catch (const std::exception& e) { ui->displayMessage(std::string("Port mode calculation failed: ") + e.what() + "\n"); }
	catch (const std::string& error) { ui->displayMessage("Port mode calculation failed: " + error + "\n"); }
	catch (...) { ui->displayMessage("Port mode calculation failed.\n"); }
	ui->closeProgressInformation();
	ui->unlockUI(lock);
}
