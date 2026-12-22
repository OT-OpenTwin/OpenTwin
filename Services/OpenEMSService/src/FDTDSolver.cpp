// @otlicense
// File: FDTDSolver.cpp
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

#include "FDTDSolver.h"
#include "BandLimitedExcitation.h"
#include "FieldDumpArguments.h"
#include "OpenEMSMeshFill.h"
#include "GeneralPort.h"
#include "PortModeFields.h"
#include "OTCartesianMesh/CartesianPortMask.h"
#include "OTCartesianMesh/CartesianMeshFill.h"

#include "Application.h"
#include "ResultManager.h"

#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/UiComponent.h"

#include "OTModelEntities/EntitySolver.h"
#include "OTModelEntities/EntitySolverOpenEMS.h"
#include "OTModelEntities/EntityMeshCartesianItem.h"
#include "OTModelEntities/EntityMeshCartesian.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTModelEntities/EntityMaterial.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityInformation.h"
#include "OTModelEntities/EntityResultVtkComplex.h"
#include "OTModelEntities/EntityResultVtkScalar.h"
#include "OTModelEntities/EntityResultVtkTime.h"
#include "OTModelEntities/EntityVisVtkScalarVolume.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeTime.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/Properties/PlaneProperties.h"

#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"

#include "OTCADEntities/EntityGeometry.h"
#include "OTCADEntities/EntityWaveguidePort.h"
#include "OTCADEntities/MicrostripRegion.h"
#include "OTCADEntities/EntityLumpedFDTDPort.h"
#include "OTCADEntities/EntityMicrostripPort.h"
#include "OTCADEntities/EntityFieldDump.h"
#include "OTCADEntities/EntityFarfieldDump.h"

#include <fstream>
#include <filesystem>
#include <algorithm>
#include <list>
#include <vector>
#include <charconv>
#include <regex>
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <cmath>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <sstream>
#include <iterator>
#include <set>

FDTDSolver::FDTDSolver(Application* _application, EntityBase* _solverEntity, EntityMeshCartesian* _meshEntity, const std::string& _openEMSPath, const std::string& _tempDirPath)
	: application(_application), solverEntity(_solverEntity), meshEntity(_meshEntity), openEMSPath(_openEMSPath), tempDirPath(_tempDirPath), entityUnits(nullptr), timeStepWidth(0.0)
{
	assert(application != nullptr);
	assert(solverEntity != nullptr);
	assert(meshEntity != nullptr);
	assert(!openEMSPath.empty());
	assert(!_tempDirPath.empty());
}

FDTDSolver::~FDTDSolver()
{
	for (auto port : waveguidePortList)
	{
		delete port;
	}

	for (auto port : lumpedPortList)
	{
		delete port;
	}	
	
	for (auto port : microstripPortList)
	{
		delete port;
	}

	for (auto fieldDump : fieldDumpList)
	{
		delete fieldDump;
	}
}

std::string FDTDSolver::generateRunCommand()
{
	std::stringstream runCommand;
	runCommand << std::defaultfloat << std::setprecision(12);

	readPorts();
	readExcitation();
	readFieldDumps();
	readFarfieldDumps();

	checkCartesianMesh(runCommand);

	addPreparationData(runCommand);
	addUnits(runCommand);
	addSolverSetup(runCommand);
	auto meshData = readMeshLineInformation();
	auto solver = dynamic_cast<EntitySolverOpenEMS*>(solverEntity);
	portSections.clear();
	portModeFields.clear();
	portExtension = {};
	for (auto port : waveguidePortList)
	{
		if (port->getClassName() != EntityGeneralWaveguidePort::className()) continue;
		auto section = extractPortSection(*solverEntity, *meshEntity, *port, true);
		if (section.excitationPosition)
			portExtension.request(section.plane.normal, section.plane.positive, GeneralPort::extensionCells);
		portSections.emplace(std::stoi(port->getNameOnly()), std::move(section));
	}
	addMesh(runCommand);
	if (solver && solver->useCartesianMeshFill())
	{
		addMeshFill(*meshData, runCommand);
	}
	else
	{
		addGeometry(runCommand);
	}
	addPorts(runCommand);
	addFieldDumps(runCommand);
	addFarfieldDumps(runCommand);
	addSolverRun(runCommand);
	addPostprocessing(runCommand);

	return runCommand.str();
}

void FDTDSolver::addFieldDumps(std::stringstream& runCommand)
{
	int count = 1;

	for (auto fieldDump : fieldDumpList)
	{
		int dumpType = 0, dumpMode = 0;
		if (!getFieldDumpTypeAndMode(fieldDump, dumpType, dumpMode))
		{
			throw std::string("Unknown field type for field dump: " + fieldDump->getName());
		}
		else
		{
			std::string frequencyString;
			
			if (isFrequencyDump(fieldDump))
			{
				frequencyString = getFrequencyString(fieldDump);
				if (frequencyString.empty())
				{
					throw std::string("Invalid frequencies list for field dump: " + fieldDump->getName());
				}
			}
			
			std::string subSamplingString = getSubsamplingString(fieldDump);
			std::string resulutionString = getResolutionString(fieldDump);
			std::string fieldDumpName = getFieldDumpName(fieldDump);
			std::string startStopString = getStartStopString(fieldDump, dumpMode);

			runCommand << "dump" << count << " = CSX.AddDump('" << fieldDumpName << "', dump_type=" << dumpType << ", dump_mode=" << dumpMode << ", file_type=0";

			runCommand << fieldDumpFrequencyArguments(frequencyString);

			if (!subSamplingString.empty())
			{
				runCommand << ", sub_sampling=[" << subSamplingString << "]";
			}

			if (!subSamplingString.empty())
			{
				runCommand << ", resolution=[" << resulutionString << "]";
			}

			runCommand << ")\n";

			runCommand << startStopString << "dump" << count << ".AddBox(start, stop)\n\n";

			count++;
		}
	}
}

bool FDTDSolver::getFieldDumpTypeAndMode(EntityFieldDump *fieldDump, int &dumpType, int &dumpMode)
{
	EntityPropertiesSelection* typeProperty = dynamic_cast<EntityPropertiesSelection*>(fieldDump->getProperties().getProperty("Type"));
	if (typeProperty == nullptr) return false;

	if (typeProperty->getValue() == "Electric Field (Frequency Domain)")
	{
		dumpType = 10;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Magnetic Field (Frequency Domain)")
	{
		dumpType = 11;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Electric Current Density (Frequency Domain)")
	{
		dumpType = 12;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Total Current Density (Frequency Domain)")
	{
		dumpType = 13;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Electric Field (Time Domain)")
	{
		dumpType = 0;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Magnetic Field (Time Domain)")
	{
		dumpType = 1;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Electric Current Density (Time Domain)")
	{
		dumpType = 2;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Total Current Density (Time Domain)")
	{
		dumpType = 3;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "Local SAR (Frequency Domain)")
	{
		dumpType = 20;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "1 g Averaged SAR (Frequency Domain)")
	{
		dumpType = 21;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "10 g Averaged SAR (Frequency Domain)")
	{
		dumpType = 22;
		dumpMode = 2;
	}
	else if (typeProperty->getValue() == "SAR Raw Data (Frequency Domain)")
	{
		dumpType = 29;
		dumpMode = 2;
	}
	else
	{
		assert(0); // Unknown field type
		return false;
	}

	return true;
}

bool FDTDSolver::getFieldTypeAndUnit(EntityFieldDump* fieldDump, std::string& fieldType, std::string& unit)
{
	EntityPropertiesSelection* typeProperty = dynamic_cast<EntityPropertiesSelection*>(fieldDump->getProperties().getProperty("Type"));
	if (typeProperty == nullptr) return false;

	if (typeProperty->getValue() == "Electric Field (Frequency Domain)")
	{
		fieldType = "E-Field";
		unit = "V/m";
	}
	else if (typeProperty->getValue() == "Magnetic Field (Frequency Domain)")
	{
		fieldType = "H-Field";
		unit = "A/m";
	}
	else if (typeProperty->getValue() == "Electric Current Density (Frequency Domain)")
	{
		fieldType = "J-Field";
		unit = "A/m^2";
	}
	else if (typeProperty->getValue() == "Total Current Density (Frequency Domain)")
	{
		fieldType = "RotH-Field";
		unit = "A/m^2";
	}
	else if (typeProperty->getValue() == "Electric Field (Time Domain)")
	{
		fieldType = "E-Field";
		unit = "V/m";
	}
	else if (typeProperty->getValue() == "Magnetic Field (Time Domain)")
	{
		fieldType = "H-Field";
		unit = "A/m";
	}
	else if (typeProperty->getValue() == "Electric Current Density (Time Domain)")
	{
		fieldType = "J-Field";
		unit = "A/m^2";
	}
	else if (typeProperty->getValue() == "Total Current Density (Time Domain)")
	{
		fieldType = "RotH-Field";
		unit = "A/m^2";
	}
	else if (typeProperty->getValue() == "Local SAR (Frequency Domain)")
	{
		fieldType = "SAR-local";
		unit = "W/kg";
	}
	else if (typeProperty->getValue() == "1 g Averaged SAR (Frequency Domain)")
	{
		fieldType = "SAR_1g";
		unit = "W/kg";
	}
	else if (typeProperty->getValue() == "10 g Averaged SAR (Frequency Domain)")
	{
		fieldType = "SAR_10g";
		unit = "W/kg";
	}
	else if (typeProperty->getValue() == "SAR Raw Data (Frequency Domain)")
	{
		fieldType = "SAR-Raw";
		unit = "";
	}
	else
	{
		assert(0); // Unknown field type
		return false;
	}

	return true;
}

void FDTDSolver::addFarfieldDumps(std::stringstream& runCommand)
{
	if (farfieldDumpList.empty()) return; // No farfield dumps defined

	// First determine a unique list of all farfield dump frequencies
	std::set<double> farfieldFrequencyList;

	for (auto farfieldDump : farfieldDumpList)
	{
		addFrequencies(farfieldDump, farfieldFrequencyList);
	}

	removeNearlyEqualFrequencies(farfieldFrequencyList);

	// Now define the necessary farfield dumps 

	runCommand << "nf2ff = FDTD.CreateNF2FFBox(name = 'nf2ff', frequency = np.array([";

	bool isFirst = true;
	for (double freq : farfieldFrequencyList)
	{
		if (!isFirst) runCommand << ", ";
		isFirst = false;

		runCommand << freq;
	}

	runCommand << "]))\n\n";
}

std::size_t FDTDSolver::removeNearlyEqualFrequencies(std::set<double>& frequencies, double relativeTolerance, double absoluteTolerance)
{
	if (frequencies.empty()) {
		return 0;
	}

	const std::size_t originalSize = frequencies.size();

	auto lastKept = frequencies.begin();
	auto it = std::next(lastKept);

	while (it != frequencies.end()) {
		const double a = *lastKept;
		const double b = *it;

		const double scale =
			(std::max)(std::abs(a), std::abs(b));

		const double tolerance =
			(std::max)(absoluteTolerance, relativeTolerance * scale);

		if (std::abs(b - a) <= tolerance) {
			it = frequencies.erase(it);
		}
		else {
			lastKept = it;
			++it;
		}
	}

	return originalSize - frequencies.size();
}

bool FDTDSolver::isFrequencyDump(EntityFieldDump* fieldDump)
{
	EntityPropertiesSelection* typeProperty = dynamic_cast<EntityPropertiesSelection*>(fieldDump->getProperties().getProperty("Type"));
	if (typeProperty == nullptr) return false;

	bool isFrequencyDomain = typeProperty->getValue().find("(Frequency Domain)") != std::string::npos;

	return isFrequencyDomain;
}

void FDTDSolver::addFrequencies(EntityFarfieldDump* fieldDump, std::set<double> &farfieldFrequencyList)
{
	EntityPropertiesString* frequencyProperty = dynamic_cast<EntityPropertiesString*>(fieldDump->getProperties().getProperty("Frequencies"));
	if (frequencyProperty == nullptr) return;

	std::istringstream stream(frequencyProperty->getValue());
	std::string item;

	while (std::getline(stream, item, ','))
	{
		if (item.empty()) return; // Empty value in frquency list

		std::size_t parsedCharacters = 0;
		const double value = std::stod(item, &parsedCharacters);

		// Allow whitespace after the number, but no other characters.
		if (item.find_first_not_of(" \t\r\n", parsedCharacters) != std::string::npos)
		{
			return; // Invalid double value
		}

		farfieldFrequencyList.emplace(value * entityUnits->getScaleToSIFrequency());
	}
}

std::string FDTDSolver::getFrequencyString(EntityBase* fieldDump)
{
	EntityPropertiesString* frequencyProperty = dynamic_cast<EntityPropertiesString*>(fieldDump->getProperties().getProperty("Frequencies"));
	if (frequencyProperty == nullptr) return "";

	std::list<double> values;
	std::istringstream stream(frequencyProperty->getValue());
	std::string item;

	while (std::getline(stream, item, ','))
	{
		if (item.empty()) return ""; // Empty value in frquency list

		std::size_t parsedCharacters = 0;
		const double value = std::stod(item, &parsedCharacters);

		// Allow whitespace after the number, but no other characters.
		if (item.find_first_not_of(" \t\r\n", parsedCharacters) != std::string::npos)
		{
			return ""; // Invalid double value
		}

		values.push_back(value);
	}

	std::stringstream result;
	result << std::defaultfloat << std::setprecision(6);

	bool isFirst = true;
	for (double value : values)
	{
		if (!isFirst) result << ", ";
		isFirst = false;

		result << value * entityUnits->getScaleToSIFrequency();
	}

	return result.str();
}

std::list<std::string> FDTDSolver::getFrequencyList(EntityBase* fieldDump)
{
	EntityPropertiesString* frequencyProperty = dynamic_cast<EntityPropertiesString*>(fieldDump->getProperties().getProperty("Frequencies"));
	if (frequencyProperty == nullptr) return {};

	std::list<std::string> values;
	std::istringstream stream(frequencyProperty->getValue());
	std::string item;

	while (std::getline(stream, item, ','))
	{
		if (item.empty()) return {}; // Empty value in frquency list

		std::size_t parsedCharacters = 0;
		const double value = std::stod(item, &parsedCharacters);

		// Allow whitespace after the number, but no other characters.
		if (item.find_first_not_of(" \t\r\n", parsedCharacters) != std::string::npos)
		{
			return {}; // Invalid double value
		}

		std::stringstream result;
		result << std::defaultfloat << std::setprecision(6) << value;

		values.push_back(result.str());
	}

	return values;
}

std::string FDTDSolver::getSubsamplingString(EntityFieldDump* fieldDump)
{
	EntityPropertiesSelection* subsamplingProperty = dynamic_cast<EntityPropertiesSelection*>(fieldDump->getProperties().getProperty("Mode"));
	if (subsamplingProperty == nullptr) return "";

	if (subsamplingProperty->getValue() != "Index based") return "";

	EntityPropertiesInteger* xProperty = dynamic_cast<EntityPropertiesInteger*>(fieldDump->getProperties().getProperty("Step x"));
	EntityPropertiesInteger* yProperty = dynamic_cast<EntityPropertiesInteger*>(fieldDump->getProperties().getProperty("Step y"));
	EntityPropertiesInteger* zProperty = dynamic_cast<EntityPropertiesInteger*>(fieldDump->getProperties().getProperty("Step z"));

	if (xProperty == nullptr || yProperty == nullptr || zProperty == nullptr)
	{
		assert(0);
		return "";
	}

	std::stringstream result;
	result << xProperty->getValue() << ", " << yProperty->getValue() << ", " << zProperty->getValue();

	return result.str();
}

std::string FDTDSolver::getResolutionString(EntityFieldDump* fieldDump)
{
	EntityPropertiesSelection* subsamplingProperty = dynamic_cast<EntityPropertiesSelection*>(fieldDump->getProperties().getProperty("Mode"));
	if (subsamplingProperty == nullptr) return "";

	if (subsamplingProperty->getValue() != "Resolution based") return "";

	EntityPropertiesDouble* xProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Resolution x"));
	EntityPropertiesDouble* yProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Resolution y"));
	EntityPropertiesDouble* zProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Resolution z"));

	if (xProperty == nullptr || yProperty == nullptr || zProperty == nullptr)
	{
		assert(0);
		return "";
	}

	std::stringstream result;
	result << std::defaultfloat << std::setprecision(6);
	result << xProperty->getValue() * entityUnits->getScaleToSIDimension() << ", " << yProperty->getValue() * entityUnits->getScaleToSIDimension() << ", " << zProperty->getValue() * entityUnits->getScaleToSIDimension();

	return result.str();
}

std::string FDTDSolver::getFieldDumpName(EntityFieldDump* fieldDump)
{
	std::string prefix = solverEntity->getName() + "/Field Dumps/";

	std::string name = fieldDump->getName();

	if (name.starts_with(prefix)) name.erase(0, prefix.size());

	return name;
}

std::string FDTDSolver::getStartStopString(EntityFieldDump* fieldDump, int dumpMode)
{
	double xMin = xLines.front(), xMax = xLines.back();
	double yMin = yLines.front(), yMax = yLines.back();
	double zMin = zLines.front(), zMax = zLines.back();

	EntityPropertiesBoolean* subrangeProperty = dynamic_cast<EntityPropertiesBoolean*>(fieldDump->getProperties().getProperty("Subrange"));
	
	if (subrangeProperty != nullptr)
	{
		if (subrangeProperty->getValue())
		{
			EntityPropertiesDouble* xminProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Xmin"));
			EntityPropertiesDouble* xmaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Xmax"));
			EntityPropertiesDouble* yminProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Ymin"));
			EntityPropertiesDouble* ymaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Ymax"));
			EntityPropertiesDouble* zminProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Zmin"));
			EntityPropertiesDouble* zmaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Zmax"));

			if (xminProperty != nullptr && xmaxProperty != nullptr && yminProperty != nullptr && ymaxProperty != nullptr && zminProperty != nullptr && zmaxProperty != nullptr)
			{
				xMin = std::max(xMin, xminProperty->getValue());
				xMax = std::min(xMax, xmaxProperty->getValue());
				yMin = std::max(yMin, yminProperty->getValue());
				yMax = std::min(yMax, ymaxProperty->getValue());
				zMin = std::max(zMin, zminProperty->getValue());
				zMax = std::min(zMax, zmaxProperty->getValue());
			}
			else
			{
				assert(0); // Property missing
			}
		}
	}

	if (dumpMode == 2)
	{
		limitFieldDumpToCellCentres(xLines, xMin, xMax);
		limitFieldDumpToCellCentres(yLines, yMin, yMax);
		limitFieldDumpToCellCentres(zLines, zMin, zMax);
	}

	std::stringstream result;
	result << std::defaultfloat << std::setprecision(12);
	result << "start = [" << xMin << ", " << yMin << ", " << zMin << "]\n";
	result << "stop  = [" << xMax << ", " << yMax << ", " << zMax << "]\n";

	return result.str();
}

void FDTDSolver::addPorts(std::stringstream& runCommand)
{
	runCommand << "ports = {}\n";
	GeneralPort::writePowerWaves(runCommand);

	addWaveguidePorts(runCommand);
	addLumpedPorts(runCommand);
	addMicrostripPorts(runCommand);
}

void FDTDSolver::addWaveguidePorts(std::stringstream& runCommand)
{
	if (waveguidePortList.empty()) return;

	// Here we create all ports first with excitation set on (this will be updated to the actual values in the solver run part).
	// This is necessary to create the excitation data structures.
	ot::UIDList facetIDList;
	for (auto port : waveguidePortList)
	{
		if (port->getClassName() != EntityGeneralWaveguidePort::className())
			facetIDList.push_back(port->getFacetsStorageID());
	}

	std::list<ot::EntityInformation> facetEntitiesInfo;
	if (!facetIDList.empty())
	{
		ot::ModelServiceAPI::getEntityInformation(facetIDList, facetEntitiesInfo);
		DataBase::instance().prefetchDocumentsFromStorage(facetEntitiesInfo);
	}

	for (auto port : waveguidePortList)
	{
		int portNumber = std::stoi(port->getNameOnly());

		if (port->getClassName() == EntityGeneralWaveguidePort::className())
		{
			const auto& section = portSections.at(portNumber);
			const auto fit = GeneralPort::makeFit(section, entityUnits->getScaleToSIDimension());
			const double f = GeneralPort::modeFrequency(*port, *solverEntity);
			const double frequencyHz = f * entityUnits->getScaleToSIFrequency();
			const auto modes = GeneralPort::solveModes(*port, fit, frequencyHz);
			// Only the fundamental mode participates in the FDTD port and S-parameters.
			auto frequencyLimit = [&](const char* key) {
				auto* property = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty(key));
				if (!property) throw std::runtime_error("Missing solver frequency range");
				return property->getValue() * entityUnits->getScaleToSIFrequency();
			};
			auto* selectedFrequency = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("Mode frequency"));
			GeneralPort::writePort(section, fit, modes.front(), frequencyHz, portNumber, tempDirPath, runCommand,
				frequencyLimit("Fmin"), frequencyLimit("Fmax"), !selectedFrequency || selectedFrequency->getValue() == 0.);
			portModeFields.emplace(portNumber, GeneralPort::resultFields(solverEntity->getName() + "/Results/Port Modes",
				port->getNameOnly(), f, entityUnits->getFrequencyUnit(), section, fit, modes));
			continue;
		}

		if (facetEntitiesInfo.empty()) throw std::runtime_error(port->getName() + ": missing port facets.");
		std::unique_ptr<EntityBase> facets(ot::EntityAPI::readEntityFromEntityIDandVersion(facetEntitiesInfo.front().getEntityID(), facetEntitiesInfo.front().getEntityVersion()));
		auto facetEntity = dynamic_cast<EntityFacetData*>(facets.get());
		facetEntitiesInfo.pop_front();
		if (!facetEntity || facetEntity->getNodeVector().empty())
			throw std::runtime_error(port->getName() + ": invalid port facets.");
		else
		{
			EntityPropertiesSelection* modeProperty = dynamic_cast<EntityPropertiesSelection*>(port->getProperties().getProperty("Mode"));
			if (modeProperty == nullptr)
			{
				throw std::string("Invalid mode setting for port: " + port->getName());
			}

			std::string mode = modeProperty->getValue();

			// Determine the exact port bounding box and the average port normal
			double nx = 0.0, ny = 0.0, nz = 0.0;
			BoundingBox box;

			for (auto& node : facetEntity->getNodeVector())
			{
				box.extend(node.getCoord(0), node.getCoord(1), node.getCoord(2));
				nx += node.getNormal(0);
				ny += node.getNormal(1);
				nz += node.getNormal(2);
			}

			nx /= -1.0 * facetEntity->getNodeVector().size();  // -, since the port face is pointing outward of the waveguide
			ny /= -1.0 * facetEntity->getNodeVector().size();
			nz /= -1.0 * facetEntity->getNodeVector().size();

			double tolerance = 1e-4;

			auto checkFace = [&](int axis, double low, double high, double normal, const std::vector<double>& lines,
				const std::string& lowerBoundary, const std::string& upperBoundary) {
				if (high - low > tolerance * minimumMeshStepWidth)
					throw std::runtime_error(port->getName() + ": the selected port face must be planar.");
				GeneralPort::validateBoundary(port->getName(), { axis, 0.5 * (low + high), normal > 0. }, lines,
					normal > 0. ? lowerBoundary : upperBoundary, minimumMeshStepWidth);
			};

			if (fabs(ny) < tolerance && fabs(nz) < tolerance && fabs(fabs(nx) - 1.0) < tolerance)
			{
				// Port normal +/- x direction (u = y, v = z)
				double from = 0.0, to = 0.0;
				checkFace(0, box.getXmin(), box.getXmax(), nx, xLines, xminBoundary, xmaxBoundary);
				findPortRange(0.5 * (box.getXmin() + box.getXmax()), xLines, xminBoundary, xmaxBoundary, nx, from, to);

				runCommand << "start=np.array([" << from << ", " << box.getYmin() << ", " << box.getZmin() << "], dtype=float)\n";
				runCommand << "stop =np.array([" << to << ", " << box.getYmax() << ", " << box.getZmax() << "], dtype=float)\n";
				runCommand << "ports[" << portNumber << "] = FDTD.AddRectWaveGuidePort( " << portNumber << ", start, stop, 'x', " << box.getYmax() - box.getYmin() << "*gunit, " << box.getZmax() - box.getZmin() << "*gunit, '" << mode << "', 1)\n";

			}
			else if (fabs(nx) < tolerance && fabs(nz) < tolerance && fabs(fabs(ny) - 1.0) < tolerance)
			{
				// Port normal +/- y direction (u = z, v = x)
				double from = 0.0, to = 0.0;
				checkFace(1, box.getYmin(), box.getYmax(), ny, yLines, yminBoundary, ymaxBoundary);
				findPortRange(0.5 * (box.getYmin() + box.getYmax()), yLines, yminBoundary, ymaxBoundary, ny, from, to);

				runCommand << "start=np.array([" << box.getXmin() << ", " << from << ", " << box.getZmin() << "], dtype=float)\n";
				runCommand << "stop =np.array([" << box.getXmax() << ", " << to << ", " << box.getZmax() << "], dtype=float)\n";
				runCommand << "ports[" << portNumber << "] = FDTD.AddRectWaveGuidePort( " << portNumber << ", start, stop, 'y', " << box.getZmax() - box.getZmin() << "*gunit, " << box.getXmax() - box.getXmin() << "*gunit, '" << mode << "', 1)\n";

			}
			else if (fabs(nx) < tolerance && fabs(ny) < tolerance && fabs(fabs(nz) - 1.0) < tolerance)
			{
				// Port normal +/- z direction (u = x, v = y)
				double from = 0.0, to = 0.0;
				checkFace(2, box.getZmin(), box.getZmax(), nz, zLines, zminBoundary, zmaxBoundary);
				findPortRange(0.5 * (box.getZmin() + box.getZmax()), zLines, zminBoundary, zmaxBoundary, nz, from, to);

				runCommand << "start=np.array([" << box.getXmin() << ", " << box.getYmin() << ", " << from << "], dtype=float)\n";
				runCommand << "stop =np.array([" << box.getXmax() << ", " << box.getYmax() << ", " << to << "], dtype=float)\n";
				runCommand << "ports[" << portNumber << "] = FDTD.AddRectWaveGuidePort( " << portNumber << ", start, stop, 'z', " << box.getXmax() - box.getXmin() << "*gunit, " << box.getYmax() - box.getYmin() << "*gunit, '" << mode << "', 1)\n";
			}
			else throw std::runtime_error(port->getName() + ": port must be perpendicular to a mesh axis.");
		}
	}
}

void FDTDSolver::addLumpedPorts(std::stringstream& runCommand)
{
	if (lumpedPortList.empty()) return;

	// Here we create all ports first with excitation set on (this will be updated to the actual values in the solver run part).
	// This is necessary to create the excitation data structures.

	for (auto port : lumpedPortList)
	{
		int portNumber = std::stoi(port->getNameOnly());

		EntityPropertiesDouble* impedanceProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Impedance"));
		EntityPropertiesSelection* directionProperty = dynamic_cast<EntityPropertiesSelection*>(port->getProperties().getProperty("Current direction"));

		EntityPropertiesDouble* xminProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Xmin"));
		EntityPropertiesDouble* xmaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Xmax"));
		EntityPropertiesDouble* yminProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Ymin"));
		EntityPropertiesDouble* ymaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Ymax"));
		EntityPropertiesDouble* zminProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Zmin"));
		EntityPropertiesDouble* zmaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Zmax"));

		assert(impedanceProperty && directionProperty && xminProperty && xmaxProperty && yminProperty && ymaxProperty && zminProperty && zmaxProperty);

		double impedance = impedanceProperty->getValue();
		std::string direction = directionProperty->getValue();
		double xmin = xminProperty->getValue();
		double xmax = xmaxProperty->getValue();
		double ymin = yminProperty->getValue();
		double ymax = ymaxProperty->getValue();
		double zmin = zminProperty->getValue();
		double zmax = zmaxProperty->getValue();

		double tolerance = 1e-3 * minimumMeshStepWidth;

		if (fabs(xmax - xmin) < tolerance) xmin = xmax = 0.5 * (xmin + xmax);
		if (fabs(ymax - ymin) < tolerance) ymin = ymax = 0.5 * (ymin + ymax);
		if (fabs(zmax - zmin) < tolerance) zmin = zmax = 0.5 * (zmin + zmax);

		xmin = snapToMeshLine(xmin, xLines);
		xmax = snapToMeshLine(xmax, xLines);
		ymin = snapToMeshLine(ymin, yLines);
		ymax = snapToMeshLine(ymax, yLines);
		zmin = snapToMeshLine(zmin, zLines);
		zmax = snapToMeshLine(zmax, zLines);

		std::transform(
			direction.begin(),
			direction.end(),
			direction.begin(),
			[](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});

		runCommand 
			<< "ports[" << portNumber << "] = FDTD.AddLumpedPort(\n"
			<< "    port_nr=" << portNumber << ",\n"
			<< "    R=" << impedance << ",\n"
			<< "    start=[" << xmin << ", " << ymin << ", " << zmin << "],\n"
			<< "    stop=[" << xmax << ", " << ymax << ", " << zmax << "],\n"
			<< "    p_dir='" << direction << "',\n"
			<< "    priority = " << maximumObjectPriority+1 << ",\n"
			<< "    excite=1\n)\n\n";
	}
}

void FDTDSolver::addMicrostripPorts(std::stringstream& runCommand)
{
	if (microstripPortList.empty()) return;

	// Here we create all ports first with excitation set on (this will be updated to the actual values in the solver run part).
	// This is necessary to create the excitation data structures.

	runCommand << "pec = CSX.AddMetal(\"PEC\")\n\n";
	
	for (auto port : microstripPortList)
	{
		int portNumber = std::stoi(port->getNameOnly());

		EntityPropertiesSelection* propagationDirProperty = dynamic_cast<EntityPropertiesSelection*>(port->getProperties().getProperty("Propagation direction"));
		EntityPropertiesSelection* upDirProperty = dynamic_cast<EntityPropertiesSelection*>(port->getProperties().getProperty("Up direction"));
		assert(propagationDirProperty && upDirProperty);

		EntityPropertiesDouble* xMinProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Xmin"));
		EntityPropertiesDouble* xMaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Xmax"));
		EntityPropertiesDouble* yMinProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Ymin"));
		EntityPropertiesDouble* yMaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Ymax"));
		EntityPropertiesDouble* zMinProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Zmin"));
		EntityPropertiesDouble* zMaxProperty = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("#Zmax"));
		assert(xMinProperty && xMaxProperty && yMinProperty && yMaxProperty && zMinProperty && zMaxProperty);

		std::string propagationDirection = propagationDirProperty->getValue();
		std::string upDirection = upDirProperty->getValue();

		double xmin = xMinProperty->getValue();
		double xmax = xMaxProperty->getValue();
		double ymin = yMinProperty->getValue();
		double ymax = yMaxProperty->getValue();
		double zmin = zMinProperty->getValue();
		double zmax = zMaxProperty->getValue();

		// Normalize the bounds
		if (xmin > xmax)
			std::swap(xmin, xmax);
		if (ymin > ymax)
			std::swap(ymin, ymax);
		if (zmin > zmax)
			std::swap(zmin, zmax);

		double tolerance = 1e-3 * minimumMeshStepWidth;

		xmin = snapToMeshLine(xmin, xLines);
		xmax = snapToMeshLine(xmax, xLines);
		ymin = snapToMeshLine(ymin, yLines);
		ymax = snapToMeshLine(ymax, yLines);
		zmin = snapToMeshLine(zmin, zLines);
		zmax = snapToMeshLine(zmax, zLines);

		// If the up direction points into the positive coordinate direction, the start is at the upper coordinate bound
		// (since the port must start at the conductor)
		if (upDirection == "+X")
		{
			std::swap(xmin, xmax);
		}
		else if (upDirection == "+Y")
		{
			std::swap(ymin, ymax);
		}
		else if (upDirection == "+Z")
		{
			std::swap(zmin, zmax);
		}

		double feedShift = 0.0;
		double measurementShift = 0.0;

		const std::string propagationAxis = directionToAxis(propagationDirection);
		const bool positiveDirection = propagationDirection.front() == '+';
		const auto setPortShifts = [&](const std::vector<double>& meshLines, double& lower, double& upper,
			const std::string& lowerBoundary, const std::string& upperBoundary)
		{
			constexpr size_t pmlCells = 8;
			constexpr double measurementRatio = 0.75;
			constexpr int measurementOffsetCells = 4;

			// Leave room for the PML, the feed and all three voltage probes.
			if (meshLines.size() < pmlCells + 5)
			{
				throw std::string("Insufficient length of microstrip port in propagation direction: " + port->getName());
			}

			const double direction = positiveDirection ? 1.0 : -1.0;
			const double start = positiveDirection ? lower : upper;
			const double stop = positiveDirection ? upper : lower;
			const double boundaryPosition = positiveDirection ? meshLines.front() : meshLines.back();
			const std::string& boundary = positiveDirection ? lowerBoundary : upperBoundary;

			if (boundary != "PML_8" || std::abs(start - boundaryPosition) > tolerance)
			{
				throw std::string("The port is not backed by a PML boundary condition: " + port->getName());
			}

			// Skip the PML interface as well as the lines inside the PML.
			const size_t feedIndex = positiveDirection ? pmlCells + 1 : meshLines.size() - pmlCells - 2;
			const double feedPosition = meshLines[feedIndex];
			const double baseMeasurementPosition = snapToMeshLine(start + measurementRatio * (stop - start), meshLines);
			const auto baseMeasurementIndex = std::lower_bound(meshLines.begin(), meshLines.end(), baseMeasurementPosition) - meshLines.begin();
			const auto stopIndex = std::lower_bound(meshLines.begin(), meshLines.end(), stop) - meshLines.begin();

			// openEMS places voltage probes one grid line on either side of the measurement plane.
			const auto measurementIndex = positiveDirection
				? std::min(baseMeasurementIndex + measurementOffsetCells, stopIndex - 1)
				: std::max(baseMeasurementIndex - measurementOffsetCells, stopIndex + 1);
			const auto signedFeedIndex = static_cast<std::vector<double>::difference_type>(feedIndex);
			const auto nextIndex = positiveDirection ? signedFeedIndex + 1 : signedFeedIndex - 1;
			if (positiveDirection ? measurementIndex <= nextIndex : measurementIndex >= nextIndex)
			{
				throw std::string("Insufficient length of microstrip port in propagation direction: " + port->getName());
			}

			feedShift = direction * (feedPosition - start);
			measurementShift = direction * (meshLines[measurementIndex] - start);

			if (!positiveDirection)
			{
				std::swap(lower, upper);
			}
		};

		if (propagationAxis == "x")
		{
			setPortShifts(xLines, xmin, xmax, xminBoundary, xmaxBoundary);
		}
		else if (propagationAxis == "y")
		{
			setPortShifts(yLines, ymin, ymax, yminBoundary, ymaxBoundary);
		}
		else if (propagationAxis == "z")
		{
			setPortShifts(zLines, zmin, zmax, zminBoundary, zmaxBoundary);
		}

		runCommand
			<< "ports[" << portNumber << "] = FDTD.AddMSLPort(\n"
			<< "    port_nr=" << portNumber << ",\n"
			<< "    metal_prop = pec,\n"
			<< "    start=[" << xmin << ", " << ymin << ", " << zmin << "],\n"
			<< "    stop=[" << xmax << ", " << ymax << ", " << zmax << "],\n"
			<< "    prop_dir='" << propagationAxis << "',\n"
			<< "    exc_dir='" << directionToAxis(upDirection) << "',\n"
			<< "    priority = " << maximumObjectPriority + 1 << ",\n"
			<< "    FeedShift = " << feedShift << ",\n"
			<< "    MeasPlaneShift = " << measurementShift << ",\n"
			<< "    Feed_R = np.inf,\n"
			<< "    excite=1\n)\n\n";
	}
}

std::string FDTDSolver::directionToAxis(const std::string& direction)
{
	if (direction.size() != 2 ||
		(direction[0] != '+' && direction[0] != '-'))
	{
		throw std::invalid_argument(
			"Invalid direction: " + direction);
	}

	const char axis = static_cast<char>(
		std::tolower(
			static_cast<unsigned char>(direction[1])));

	if (axis != 'x' && axis != 'y' && axis != 'z')
	{
		throw std::invalid_argument(
			"Invalid direction: " + direction);
	}

	return std::string(1, axis);
}

void FDTDSolver::readPorts()
{
	std::list<std::string> portEntityNames = ot::ModelServiceAPI::getListOfFolderItems(solverEntity->getName() + "/Ports", false);
	if (portEntityNames.empty()) throw(std::string("No ports defined"));

	std::list<ot::EntityInformation> portEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(portEntityNames, portEntitiesInfo);

	// Read all geometry entities
	DataBase::instance().prefetchDocumentsFromStorage(portEntitiesInfo);

	for (auto port : portEntitiesInfo)
	{
		EntityBase* portEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(port.getEntityID(), port.getEntityVersion());

		EntityWaveguidePort* waveguidePort = dynamic_cast<EntityWaveguidePort*>(portEntity);
		if (waveguidePort != nullptr)
		{
			waveguidePortList.push_back(waveguidePort);
			portEntity = nullptr;

			int portNumber = 0;

			if (parsePortNumber(waveguidePort->getName(), portNumber))
			{
				if (portList.count(portNumber) != 0)
				{
					throw std::string("Port number " + std::to_string(portNumber) + " has been multiply defined");
				}

				portList.emplace(portNumber);
			}
			else
			{
				throw std::string("Invalid port name " + waveguidePort->getName());
			}
		}

		EntityLumpedFDTDPort* lumpedPort = dynamic_cast<EntityLumpedFDTDPort*>(portEntity);
		if (lumpedPort != nullptr)
		{
			lumpedPortList.push_back(lumpedPort);
			portEntity = nullptr;

			int portNumber = 0;

			if (parsePortNumber(lumpedPort->getName(), portNumber))
			{
				if (portList.count(portNumber) != 0)
				{
					throw std::string("Port number " + std::to_string(portNumber) + " has been multiply defined");
				}

				portList.emplace(portNumber);
			}
			else
			{
				throw std::string("Invalid port name " + lumpedPort->getName());
			}
		}

		EntityMicrostripPort* microstripPort = dynamic_cast<EntityMicrostripPort*>(portEntity);
		if (microstripPort != nullptr)
		{
			microstripPortList.push_back(microstripPort);
			portEntity = nullptr;

			int portNumber = 0;

			if (parsePortNumber(microstripPort->getName(), portNumber))
			{
				if (portList.count(portNumber) != 0)
				{
					throw std::string("Port number " + std::to_string(portNumber) + " has been multiply defined");
				}

				portList.emplace(portNumber);
			}
			else
			{
				throw std::string("Invalid port name " + microstripPort->getName());
			}
		}

		if (portEntity != nullptr)
		{
			std::string error = "The port named " + portEntity->getName() + " is not a supported type";
			delete portEntity;

			throw error;
		}
	}
}

void FDTDSolver::readExcitation()
{
	// Parse the excitation string
	excitationList.clear();

	EntityPropertiesString* excitationTypeProperty = dynamic_cast<EntityPropertiesString*>(solverEntity->getProperties().getProperty("Ports"));
	if (excitationTypeProperty == nullptr)
	{
		throw std::string("No port excitation specified");
	}

	std::string excitationString = excitationTypeProperty->getValue();

	excitationList = FDTDSolver::parseExcitations(excitationString);

	// Check, whether all ports in the excitation string exist
	for (auto& excitation : excitationList)
	{
		for (auto& port : excitation)
		{
			if (portList.count(port.first) == 0)
			{
				throw std::string("The excitation port " + std::to_string(port.first) + " does not exist");
			}
		}
	}
}

void FDTDSolver::readFieldDumps()
{
	std::list<std::string> fieldDumpEntityNames = ot::ModelServiceAPI::getListOfFolderItems(solverEntity->getName() + "/Field Dumps", false);
	if (fieldDumpEntityNames.empty()) return;

	std::list<ot::EntityInformation> fieldDumpEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(fieldDumpEntityNames, fieldDumpEntitiesInfo);

	// Read all geometry entities
	DataBase::instance().prefetchDocumentsFromStorage(fieldDumpEntitiesInfo);

	for (auto dump : fieldDumpEntitiesInfo)
	{
		EntityBase* fieldDumpEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(dump.getEntityID(), dump.getEntityVersion());

		EntityFieldDump* fieldDump = dynamic_cast<EntityFieldDump*>(fieldDumpEntity);
		if (fieldDump != nullptr)
		{
			fieldDumpList.push_back(fieldDump);
		}
		else if (fieldDumpEntity != nullptr)
		{
			std::string error = "The field dump named " + fieldDumpEntity->getName() + " is not a supported type";
			delete fieldDumpEntity;

			throw error;
		}
	}
}

void FDTDSolver::readFarfieldDumps()
{
	std::list<std::string> farfieldDumpEntityNames = ot::ModelServiceAPI::getListOfFolderItems(solverEntity->getName() + "/Farfield Dumps", false);
	if (farfieldDumpEntityNames.empty()) return;

	std::list<ot::EntityInformation> farfieldDumpEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(farfieldDumpEntityNames, farfieldDumpEntitiesInfo);

	// Read all geometry entities
	DataBase::instance().prefetchDocumentsFromStorage(farfieldDumpEntitiesInfo);

	for (auto dump : farfieldDumpEntitiesInfo)
	{
		EntityBase* farfieldDumpEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(dump.getEntityID(), dump.getEntityVersion());

		EntityFarfieldDump* farfieldDump = dynamic_cast<EntityFarfieldDump*>(farfieldDumpEntity);
		if (farfieldDump != nullptr)
		{
			farfieldDumpList.push_back(farfieldDump);
		}
		else if (farfieldDumpEntity != nullptr)
		{
			std::string error = "The farfield dump named " + farfieldDumpEntity->getName() + " is not a supported type";
			delete farfieldDumpEntity;

			throw error;
		}
	}
}

void FDTDSolver::checkCartesianMesh(std::stringstream& runCommand)
{
	if (!meshEntity->getMeshValid())
	{
		// The mesh is invalid
		throw std::string("The specified cartesian mesh is invalid");
	}

	EntityPropertiesSelection* problemTypeProperty = dynamic_cast<EntityPropertiesSelection*>(meshEntity->getProperties().getProperty("Problem type"));
	if (problemTypeProperty == nullptr)
	{
		runCommand << "print(\"WARNING: The mesh problem type has not been set. The mesh should be of type Electromagnetics (HF).\\n\")\n";
	}
	else
	{
		if (problemTypeProperty->getValue() != "Electromagnetics (HF)")
		{
			runCommand << "print(\"WARNING: The mesh problem type should be set to Electromagnetics (HF) to ensure a proper discretization.\\n\")\n";
		}
		else
		{
			EntityPropertiesDouble* maximumFrequencyProperty = dynamic_cast<EntityPropertiesDouble*>(meshEntity->getProperties().getProperty("Maximum frequency"));
			if (maximumFrequencyProperty == nullptr)
			{
				runCommand << "print(\"WARNING: The maximum frequency has not been defined for the mesh.\\n\")\n";
			}
			else
			{
				EntityPropertiesDouble* fMaxProperty = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Fmax"));
				double fMax = (fMaxProperty != nullptr) ? fMaxProperty->getValue() : 0.0;

				double tolerance = 1e-5 * std::max(maximumFrequencyProperty->getValue(), fMax);
				if (tolerance == 0.0) tolerance = 1e-5;

				if (fMax - maximumFrequencyProperty->getValue() > tolerance)
				{
					runCommand << "print(\"WARNING: The maximum frequency for the mesh is lower than the maximum solver frequency. The mesh might be too coarse.\\n\")\n";
				}
			}
		}
	}

}

std::unique_ptr<EntityMeshCartesianData> FDTDSolver::readMeshLineInformation()
{
	// Here we load the mesh data object and get the mesh line distribution from there
	ot::EntityInformation meshDataInfo;
	ot::ModelServiceAPI::getEntityInformation(meshEntity->getMeshDataStorageId(), meshDataInfo);

	std::unique_ptr<EntityMeshCartesianData> meshDataEntity(dynamic_cast<EntityMeshCartesianData*>(
		ot::EntityAPI::readEntityFromEntityIDandVersion(meshDataInfo.getEntityID(), meshDataInfo.getEntityVersion())));
	if (meshDataEntity == nullptr)
	{
		throw(std::string("Unable to read mesh data"));
	}

	xLines = meshDataEntity->getMeshLinesX();
	yLines = meshDataEntity->getMeshLinesY();
	zLines = meshDataEntity->getMeshLinesZ();

	minimumMeshStepWidth = meshDataEntity->getSmallestStepWidth();

	return meshDataEntity;
}

void FDTDSolver::writeLinesArray(const std::string& direction, const std::vector<double>& linesArray, std::stringstream& runCommand)
{
	runCommand << "mesh.SetLines('" << direction << "', [";

	for (size_t index = 0; index < linesArray.size() - 1; index++)
	{
		runCommand << linesArray[index] << ", ";
	}

	runCommand << linesArray.back() << "])\n";
}

void FDTDSolver::addMesh(std::stringstream& runCommand)
{
	runCommand << "#=================================================================================\n";
	runCommand << "# Define mesh\n";
	runCommand << "#=================================================================================\n";

	runCommand << "mesh = CSX.GetGrid()\n";
	runCommand << "mesh.SetDeltaUnit(gunit)\n";
	const std::array<const std::vector<double>*, 3> original{ &xLines, &yLines, &zLines };
	std::string* boundaries[] = { &xminBoundary, &xmaxBoundary, &yminBoundary, &ymaxBoundary, &zminBoundary, &zmaxBoundary };
	for (const auto& [number, section] : portSections)
	{
		if (!section.microstrip) continue;
		auto* limit = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Fmax"));
		if (!limit) throw std::runtime_error("Missing solver frequency range.");
		const double scale = entityUnits->getScaleToSIDimension();
		const auto fit = GeneralPort::makeFit(section, scale);
		const auto modes = PortModeSolver::solve(fit, limit->getValue() * entityUnits->getScaleToSIFrequency(), 1);
		if (modes.empty() || !(modes.front().betaSquared > 0.))
			throw std::runtime_error("No propagating microstrip mode at Fmax for port " + std::to_string(number));
		const auto& feed = *section.microstrip;
		const auto& plane = section.plane;
		const auto face = 2 * plane.normal + (plane.positive ? 0 : 1);
		portExtension.requestMicrostrip(plane.normal, plane.positive, std::abs(feed.strip - feed.ground),
			modes.front().beta.real() * scale, GeneralPort::pmlLayers(*boundaries[face]));
	}
	for (int axis = 0; axis < 3; ++axis) portExtension.prepare(axis, *original[axis]);
	for (size_t face = 0; face < portExtension.grading.size(); ++face)
	{
		const auto pml = portExtension.grading[face].pml;
		if (pml) *boundaries[face] = "PML_" + std::to_string(pml);
	}
	runCommand << "FDTD.SetBoundaryCond(['" << xminBoundary << "', '"
		<< xmaxBoundary << "', '"
		<< yminBoundary << "', '"
		<< ymaxBoundary << "', '"
		<< zminBoundary << "', '"
		<< zmaxBoundary << "'])\n";

	portExtension.report(original, entityUnits->getDimensionUnit(), runCommand);
	runCommand << "reference_bounds = []\n";
	for (int axis = 0; axis < 3; ++axis)
	{
		const auto& lines = *original[axis];
		runCommand << "reference_bounds.append((" << lines.front() << ", " << lines.back() << "))\n";
		const auto extended = portExtension.lines(axis, lines);
		writeLinesArray(std::string(1, "xyz"[axis]), extended, runCommand);
		for (auto& [number, section] : portSections)
		{
			if (section.plane.normal != axis || !section.excitationPosition) continue;
			const auto face = 2 * axis + (section.plane.positive ? 0 : 1);
			const auto pml = portExtension.grading[face].pml;
			GeneralPort::positionPort(section, extended, portExtension.cells[face], pml ? pml + 2 : GeneralPort::excitationOffset);
		}
	}
}

void FDTDSolver::addPreparationData(std::stringstream &runCommand)
{
	runCommand << "#=================================================================================\n";
	runCommand << "# Import python packages and set path variable\n";
	runCommand << "#=================================================================================\n";

	runCommand << "import os, tempfile\n";
	runCommand << "import numpy as np\n";
	runCommand << "os.environ[\"OPENEMS_INSTALL_PATH\"] = \"" << escapeBackslashes(openEMSPath) << "\"\n";
	runCommand << "from CSXCAD  import ContinuousStructure\n";
	runCommand << "from openEMS import openEMS\n";
	runCommand << "from openEMS.physical_constants import *\n";
	runCommand << "from pathlib import Path\n";
	runCommand << "Sim_Path = str(Path(\"" << escapeBackslashes(tempDirPath) << "\").resolve())\n";

	runCommand << "\n# Define helper function for saving xy data in files\n";

	runCommand <<
		"def save_xy_data(x, y, filename) :\n"
		"		full_path = os.path.join(Sim_Path, filename)\n"
		"		with open(full_path, 'w', encoding = 'utf-8') as f :\n"
		"			for xi, yi in zip(x, y) :\n"
		"				if isinstance(yi, complex) :\n"
		"					f.write(f'{xi}\t{yi.real}\t{yi.imag}\\n')\n"
		"				else :\n"
		"					f.write(f'{xi}\t{yi}\\n')\n\n";

	runCommand << "\n# Define helper function writing normalization data for field dumps\n";

	runCommand <<
		"# Calculate complex normalization factors for one simulation run.\n"
		"def calculate_normalization_factors(\n"
		"    run_path,\n"
		"    ports,\n"
		"    excitation_settings,\n"
		"    frequencies,\n"
		"    peak_power_w=1.0,\n"
		"    reference_port=None\n"
		"):\n"
		"    \"\"\"Normalize total incident peak power and reference-port phase.\n"
		"\n"
		"    The incident powers already contain the excitation amplitude factors.\n"
		"    For the peak-power convention used here, 1 W peak means 0.5 W average.\n"
		"    The phase reference is the lowest-numbered active port unless specified.\n"
		"    CalcPort updates the port result arrays at the requested frequencies.\n"
		"    \"\"\"\n"
		"    frequencies = np.asarray(frequencies, dtype=float).reshape(-1)\n"
		"    if frequencies.size == 0:\n"
		"        return np.empty(0, dtype=np.complex128)\n"
		"\n"
		"    if np.any(~np.isfinite(frequencies)) or np.any(frequencies <= 0):\n"
		"        raise ValueError(\"Frequencies must be finite and positive\")\n"
		"\n"
		"    if not np.isfinite(peak_power_w) or peak_power_w <= 0:\n"
		"        raise ValueError(\"peak_power_w must be finite and positive\")\n"
		"\n"
		"    active_ports = sorted(\n"
		"        number\n"
		"        for number, amplitude in excitation_settings.items()\n"
		"        if amplitude != 0.0\n"
		"    )\n"
		"\n"
		"    if not active_ports:\n"
		"        raise ValueError(\"At least one port must be active\")\n"
		"\n"
		"    if reference_port is None:\n"
		"        reference_port = active_ports[0]\n"
		"\n"
		"    if reference_port not in active_ports:\n"
		"        raise ValueError(\"reference_port must be an active port\")\n"
		"\n"
		"    # Sum the incident powers of all active ports.\n"
		"    total_power = np.zeros_like(frequencies, dtype=float)\n"
		"    reference_voltage = None\n"
		"\n"
		"    for number in active_ports:\n"
		"        port = ports[number]\n"
		"        port.CalcPort(str(run_path), frequencies, signal_type=\"pulse\")\n"
		"        power = np.asarray(port.P_inc, dtype=float)\n"
		"\n"
		"        invalid = ~np.isfinite(power) | (power < 0)\n"
		"        if np.any(invalid):\n"
		"            raise ValueError(\n"
		"                f\"Invalid incident power at port {number}: \"\n"
		"                f\"{frequencies[invalid]} Hz\"\n"
		"            )\n"
		"\n"
		"        total_power += power\n"
		"\n"
		"        if number == reference_port:\n"
		"            reference_voltage = np.asarray(\n"
		"                port.uf_inc, dtype=complex\n"
		"            ).copy()\n"
		"\n"
		"    invalid = (\n"
		"        ~np.isfinite(total_power)\n"
		"        | (total_power <= 0)\n"
		"        | ~np.isfinite(reference_voltage)\n"
		"        | (np.abs(reference_voltage) == 0)\n"
		"    )\n"
		"\n"
		"    if np.any(invalid):\n"
		"        raise ValueError(\n"
		"            \"Invalid total power or phase reference at \"\n"
		"            f\"{frequencies[invalid]} Hz\"\n"
		"        )\n"
		"\n"
		"    # 1 W peak corresponds to 0.5 W time-averaged total input power.\n"
		"    magnitudes = np.sqrt(0.5 * peak_power_w) / np.sqrt(total_power)\n"
		"    phases = -np.angle(reference_voltage)\n"
		"\n"
		"    factors = magnitudes * np.exp(1j * phases)\n"
		"    if np.any(~np.isfinite(factors)):\n"
		"        raise ValueError(\"Normalization factors must be finite\")\n"
		"    return factors\n"
		"\n"
		"\n"
		"# Define helper function writing normalization data for field dumps\n"
		"def write_field_dump_norm_files(\n"
		"    run_path,\n"
		"    ports,\n"
		"    excitation_settings,\n"
		"    peak_power_w=1.0,\n"
		"    reference_port=None\n"
		"):\n"
		"    run_path = Path(run_path)\n"
		"    arg_files = sorted(run_path.glob(\"*_f=*_arg.vtr\"))\n"
		"\n"
		"    # No field dumps: nothing to normalize.\n"
		"    if not arg_files:\n"
		"        return []\n"
		"\n"
		"    # Preserve the frequency spelling of the VTR filenames.\n"
		"    targets = []\n"
		"    for arg_path in arg_files:\n"
		"        base_name = arg_path.name[:-len(\"_arg.vtr\")]\n"
		"        frequency = float(base_name.rsplit(\"_f=\", 1)[1])\n"
		"        norm_path = arg_path.with_name(base_name + \".norm\")\n"
		"        targets.append((frequency, norm_path))\n"
		"\n"
		"    frequencies = np.unique([\n"
		"        frequency for frequency, _ in targets\n"
		"    ])\n"
		"    norm_factors = calculate_normalization_factors(\n"
		"        run_path=run_path,\n"
		"        ports=ports,\n"
		"        excitation_settings=excitation_settings,\n"
		"        frequencies=frequencies,\n"
		"        peak_power_w=peak_power_w,\n"
		"        reference_port=reference_port\n"
		"    )\n"
		"    factors = dict(zip(frequencies, norm_factors))\n"
		"\n"
		"    # Write magnitude and phase (radians), one value per line.\n"
		"    for frequency, norm_path in targets:\n"
		"        factor = factors[frequency]\n"
		"        with norm_path.open(\"w\", encoding=\"ascii\", newline=\"\\n\") as stream:\n"
		"            stream.write(f\"{abs(factor):.17e}\\n{np.angle(factor):.17e}\\n\")\n"
		"\n"
		"    return [norm_path for _, norm_path in targets]\n"
		"\n"
		"\n";
}

void FDTDSolver::addUnits(std::stringstream& runCommand)
{
	ot::EntityInformation unitsInfo;
	ot::ModelServiceAPI::getEntityInformation("Units", unitsInfo);

	entityUnits = dynamic_cast<EntityUnits*>(ot::EntityAPI::readEntityFromEntityIDandVersion(unitsInfo.getEntityID(), unitsInfo.getEntityVersion()));
	if (entityUnits == nullptr)
	{
		throw(std::string("Unable to read units"));
	}
	
	runCommand << "#=================================================================================\n";
	runCommand << "# Set units\n";
	runCommand << "#=================================================================================\n";

	runCommand << "gunit = " << entityUnits->getScaleToSIDimension() << "\n";
	runCommand << "funit = " << entityUnits->getScaleToSIFrequency() << "\n";
	runCommand << "tunit = " << entityUnits->getScaleToSITime() << "\n";
}

static void readMeshMaterials(EntityMeshCartesian* meshEntity, EntityMeshCartesianData& meshData,
	std::vector<std::unique_ptr<EntityBase>>& entities, std::vector<EntityMeshCartesianItem*>& items,
	std::vector<OpenEMSMeshFill::Material>& materials)
{
	auto conformal = dynamic_cast<EntityPropertiesBoolean*>(meshEntity->getProperties().getProperty("Conformal meshing"));
	if (conformal && conformal->getValue())
	{
		throw std::runtime_error("Cartesian MeshFill requires a non-conformal mesh. Select Geometry (STL) for conformal meshes.");
	}

	const auto ids = ot::ModelServiceAPI::getIDsOfFolderItemsOfType(meshData.getName(), "EntityMeshCartesianItem", true);
	std::list<ot::EntityInformation> info;
	ot::ModelServiceAPI::getEntityInformation(ids, info);
	if (ids.empty() || ids.size() != info.size() || !meshData.getMeshFaces())
	{
		throw std::runtime_error("Incomplete Cartesian mesh data. Please regenerate the mesh.");
	}
	DataBase::instance().prefetchDocumentsFromStorage(info);
	std::set<std::string> names;
	for (const auto& entry : info)
	{
		entities.emplace_back(ot::EntityAPI::readEntityFromEntityIDandVersion(entry.getEntityID(), entry.getEntityVersion()));
		auto item = dynamic_cast<EntityMeshCartesianItem*>(entities.back().get());
		if (!item || item->getMaterial().empty()) throw std::runtime_error("Missing mesh material for " + entry.getEntityName());
		items.push_back(item);
		names.insert(item->getMaterial());
	}

	std::map<std::string, OpenEMSMeshFill::Material> byName;
	ot::ModelServiceAPI::getEntityInformation(std::list<std::string>(names.begin(), names.end()), info);
	DataBase::instance().prefetchDocumentsFromStorage(info);
	for (const auto& entry : info)
	{
		std::unique_ptr<EntityBase> entity(ot::EntityAPI::readEntityFromEntityIDandVersion(entry.getEntityID(), entry.getEntityVersion()));
		auto material = dynamic_cast<EntityMaterial*>(entity.get());
		if (!material) throw std::runtime_error("Unable to read material " + entry.getEntityName());
		auto& properties = material->getProperties();
		auto type = dynamic_cast<EntityPropertiesSelection*>(properties.getProperty("Material type"));
		if (!type || (type->getValue() != "PEC" && type->getValue() != "Volumetric"))
		{
			throw std::runtime_error("Unsupported MeshFill material: " + material->getName());
		}
		auto& values = byName[material->getName()];
		values.pec = type->getValue() == "PEC";
		if (!values.pec)
		{
			auto value = [&](const std::string& name, double fallback) {
				auto property = dynamic_cast<EntityPropertiesDouble*>(properties.getProperty(name));
				return property ? property->getValue() : fallback;
			};
			values.epsilon = value("Permittivity (relative)", 1.);
			values.mu = value("Permeability (relative)", 1.);
			values.conductivity = value("Conductivity", 0.);
			values.density = material->getMassDensity();
		}
	}

	// A material background is already a mesh item. Only unassigned cells are field free.
	materials.resize(1);
	materials.front().pec = true;
	for (auto item : items)
	{
		auto it = byName.find(item->getMaterial());
		if (it == byName.end()) throw std::runtime_error("Unknown mesh material: " + item->getMaterial());
		materials.push_back(it->second);
	}
}

void FDTDSolver::addMeshFill(EntityMeshCartesianData& meshData, std::stringstream& runCommand)
{
	std::vector<std::unique_ptr<EntityBase>> entities;
	std::vector<EntityMeshCartesianItem*> items;
	std::vector<OpenEMSMeshFill::Material> materials;
	readMeshMaterials(meshEntity, meshData, entities, items, materials);
	OpenEMSMeshFill::writeGeometry(meshData, items, materials, tempDirPath, runCommand, portExtension);
	maximumObjectPriority = 2;
}

GeneralPort::Section FDTDSolver::extractPortSection(EntityBase& solver, EntityMeshCartesian& mesh, EntityWaveguidePort& port, bool forFDTD)
{
	auto load = [](const auto& key) {
		ot::EntityInformation info;
		if (!ot::ModelServiceAPI::getEntityInformation(key, info))
			throw std::runtime_error("Missing mesh geometry. Regenerate the Cartesian mesh.");
		return std::unique_ptr<EntityBase>(ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
	};
	auto data = load(mesh.getMeshDataStorageId());
	auto grid = dynamic_cast<EntityMeshCartesianData*>(data.get());
	if (!grid) throw std::runtime_error("Unable to read Cartesian mesh data.");
	auto& props = port.getProperties();
	auto count = dynamic_cast<EntityPropertiesInteger*>(props.getProperty("Number of faces"));
	auto reverse = dynamic_cast<EntityPropertiesBoolean*>(props.getProperty("Invert direction"));
	if (!count || count->getValue() < 1 || !reverse) throw std::runtime_error("Incomplete modal port definition.");

	// Use the full bodies from the mesh snapshot. The port annotation alone has no side faces.
	std::map<std::string, std::unique_ptr<EntityBase>> facetData;
	CartesianPortMask::Selection selection;
	const bool microstrip = props.getProperty(MicrostripRegion::automatic) != nullptr;
	if (microstrip && count->getValue() != 2) throw std::runtime_error("Expected a signal end and a ground plane.");
	MicrostripRegion::Face signal, ground, region;
	for (int i = 1; i <= count->getValue(); ++i)
	{
		const auto suffix = " (" + std::to_string(i) + ")";
		auto reference = dynamic_cast<EntityPropertiesString*>(props.getProperty("Reference entity" + suffix));
		auto name = dynamic_cast<EntityPropertiesString*>(props.getProperty("Face name" + suffix));
		if (!reference || !name || name->getValue().empty()) throw std::runtime_error("Missing CAD face reference.");
		const auto path = mesh.getName() + "/" + reference->getValue();
		auto& stored = facetData[path];
		if (!stored)
		{
			auto body = load(path);
			auto geometry = dynamic_cast<EntityGeometry*>(body.get());
			if (!geometry) throw std::runtime_error("Missing mesh geometry for " + reference->getValue());
			stored = load(geometry->getFacetsStorageObjectID());
		}
		auto facets = dynamic_cast<EntityFacetData*>(stored.get());
		if (!facets) throw std::runtime_error("Missing facets for " + reference->getValue());
		if (microstrip)
		{
			(i == 1 ? signal : ground) = MicrostripRegion::readFace(*facets, name->getValue());
			continue;
		}
		bool found = false;
		for (const auto& face : facets->getFaceNameMap())
		{
			if (face.second != name->getValue()) continue;
			selection[facets].insert(face.first);
			found = true;
		}
		if (!found) throw std::runtime_error("Could not resolve CAD face " + name->getValue() + " in " + path);
	}

	const std::vector<double>* lines[] = { &grid->getMeshLinesX(), &grid->getMeshLinesY(), &grid->getMeshLinesZ() };
	if (microstrip)
	{
		region = MicrostripRegion::rectangle(signal, ground, props);
		bool clipped = false;
		for (int axis = 0; axis < 3; ++axis)
		{
			if (axis == signal.axis) continue;
			const auto& coords = *lines[axis];
			if (coords.size() < 2) throw std::runtime_error("Empty microstrip grid.");
			const double tolerance = 1.e-4 * grid->getSmallestStepWidth();
			if (region.low[axis] < coords.front() - tolerance || region.high[axis] > coords.back() + tolerance)
				clipped = true;
		}
		if (clipped) Application::instance()->getUiComponent()->displayMessage(port.getName() +
			": microstrip port is clipped to the mesh boundaries. Check the lateral and top clearances.\n");
	}
	const auto plane = microstrip ?
		GeneralPort::Plane{ signal.axis, signal.low[signal.axis], signal.positive == reverse->getValue() } :
		GeneralPort::determinePlane(selection, grid->getSmallestStepWidth(), reverse->getValue());
	const auto& w = *lines[plane.normal];
	auto boundary = [&](int axis, const std::string& end) {
		const auto key = std::string(1, "XYZ"[axis]) + end;
		auto property = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty(key));
		return property ? property->getValue() : std::string("PEC");
	};
	double from = 0., to = 0.;
	if (forFDTD) GeneralPort::validateBoundary(port.getName(), plane, w, boundary(plane.normal, plane.positive ? "min" : "max"), grid->getSmallestStepWidth());
	auto openEMS = dynamic_cast<EntitySolverOpenEMS*>(&solver);
	const double outer = plane.positive ? w.front() : w.back();
	const bool useBoundary = openEMS && openEMS->useCartesianMeshFill() &&
		std::abs(plane.position - outer) <= 1.e-4 * grid->getSmallestStepWidth();
	if (useBoundary) from = outer;
	else findPortRange(plane.position, w, boundary(plane.normal, "min"), boundary(plane.normal, "max"), plane.positive ? 1. : -1., from, to);
	const size_t line = std::lower_bound(w.begin(), w.end(), from) - w.begin();
	CartesianPortMask mask = microstrip ?
		CartesianPortMask(*grid, region.low, region.high, plane.normal, line, plane.positive) :
		CartesianPortMask(*grid, selection, plane.normal, line, plane.positive, reverse->getValue());
	std::vector<std::unique_ptr<EntityBase>> entities;
	std::vector<EntityMeshCartesianItem*> items;
	std::vector<OpenEMSMeshFill::Material> materials;
	readMeshMaterials(&mesh, *grid, entities, items, materials);
	CartesianMeshFill fill(*grid, items, plane.normal);
	std::vector<CartesianMeshFill::ItemIndex> cells;
	auto readLayer = [&](size_t index, GeneralPort::Cells& result) {
		fill.createPlaneFill(index, mask.getUBegin(), mask.getUEnd(), mask.getVBegin(), mask.getVEnd(), result);
	};
	readLayer(mask.getPlaneIndex(), cells);
	if (microstrip)
	{
		// Check the actual layer used by FIT. A substrate face alone does
		// not guarantee a conducting return path at the selected height.
		const int a = ground.axis, b = 3 - plane.normal - a;
		const bool up = ground.low[a] < signal.low[a];
		const auto& heights = *lines[a];
		const auto& widths = *lines[b];
		const size_t across = std::upper_bound(widths.begin(), widths.end(),
			0.5 * (signal.low[b] + signal.high[b])) - widths.begin();
		const size_t strip = std::upper_bound(heights.begin(), heights.end(),
			0.5 * (signal.low[a] + signal.high[a])) - heights.begin();
		if (!across || across >= widths.size() || !strip || strip >= heights.size())
			throw std::runtime_error(port.getName() + ": signal conductor is outside the port mesh.");
		auto isMetal = [&](size_t row) {
			GeneralPort::Cells sample;
			const bool verticalU = a == (plane.normal + 1) % 3;
			const size_t i = verticalU ? row : across - 1, j = verticalU ? across - 1 : row;
			fill.createPlaneFill(mask.getPlaneIndex(), i, i + 1, j, j + 1, sample);
			return materials.at(sample.at(0)).pec;
		};
		if (!isMetal(strip - 1))
			throw std::runtime_error(port.getName() + ": signal conductor is not PEC in the mesh.");
		const double edge = up ? heights.front() : heights.back();
		const double tolerance = 1.e-4 * grid->getSmallestStepWidth();
		bool grounded = false;
		if (std::abs(ground.low[a] - edge) <= tolerance)
		{
			const auto key = std::string(1, "XYZ"[a]) + (up ? "min" : "max");
			auto* wall = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty(key));
			grounded = wall && wall->getValue() == "PEC";
		}
		else
		{
			const auto position = ground.low[a] + (up ? -tolerance : tolerance);
			const auto it = std::upper_bound(heights.begin(), heights.end(), position);
			grounded = it != heights.begin() && it != heights.end() && isMetal(it - heights.begin() - 1);
		}
		if (!grounded) throw std::runtime_error(port.getName() + ": expected PEC under the strip at the ground plane.");
	}
	if (forFDTD && !useBoundary)
	{
		const size_t measurement = std::lower_bound(w.begin(), w.end(), to) - w.begin();
		GeneralPort::validateHomogeneity(port.getName(), plane, w, line, measurement, mask.getMask(), cells, materials, readLayer);
	}
	const auto& u = *lines[(plane.normal + 1) % 3];
	const auto& v = *lines[(plane.normal + 2) % 3];
	const auto pmc = GeneralPort::magneticWalls(mask, u.size() - 1, v.size() - 1, boundary);
	std::vector<double> localU(u.begin() + mask.getUBegin(), u.begin() + mask.getUEnd() + 1);
	std::vector<double> localV(v.begin() + mask.getVBegin(), v.begin() + mask.getVEnd() + 1);
	GeneralPort::Section section{ plane, std::move(mask), std::move(localU), std::move(localV), std::move(cells), std::move(materials), to,
		useBoundary ? std::optional<double>(outer) : std::nullopt, pmc };
	if (microstrip && forFDTD && useBoundary)
	{
		const int a = ground.axis, b = 3 - plane.normal - a;
		const double base = ground.low[a];
		section.microstrip = GeneralPort::Microstrip{ a, base, signal.low[a] > base ? signal.low[a] : signal.high[a],
			signal.low[b], signal.high[b] };
	}
	return section;
}

void FDTDSolver::addGeometry(std::stringstream& runCommand)
{
	// Loop through all entities below the mesh entities geometry folder. If this folder does not exist, raise an exception
	ot::UIDList geometryEntitiesID = ot::ModelServiceAPI::getIDsOfFolderItemsOfType(meshEntity->getName() + "/Geometry", "EntityGeometry", true);
	if (geometryEntitiesID.empty()) throw(std::string("Unable to read geometry from mesh"));

	std::list<ot::EntityInformation> geometryEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(geometryEntitiesID, geometryEntitiesInfo);

	// Read all geometry entities
	DataBase::instance().prefetchDocumentsFromStorage(geometryEntitiesInfo);

	std::list<EntityGeometry*> geometryEntities;
	for (auto geomEntity : geometryEntitiesInfo)
	{
		EntityGeometry *geometry = dynamic_cast<EntityGeometry*>(ot::EntityAPI::readEntityFromEntityIDandVersion(geomEntity.getEntityID(), geomEntity.getEntityVersion()));
		if (geometry == nullptr)
		{
			throw(std::string("Unable to read geometry from mesh"));
		}
		if (geometry->getName() != meshEntity->getName() + "/Geometry/Background")  // Ignore the background material, since this will be handled separately later
		{
			geometryEntities.push_back(geometry);
		}
	}

	// Sort the geometry entities by material
	ot::UIDList facetIdList;
	std::set<std::string> materialNamesSet;
	std::map<std::string, std::list<EntityGeometry*>> materialToGeometryMap;

	for (auto geom : geometryEntities)
	{
		facetIdList.push_back(geom->getFacetsPrefetchID());

		EntityPropertiesEntityList* material = dynamic_cast<EntityPropertiesEntityList*>(geom->getProperties().getProperty("Material"));
		if (material == nullptr)
		{
			throw(std::string("No material defined for shape: " + geom->getName()));
		}

		std::string materialName = material->getValueName();
		materialNamesSet.emplace(materialName);

		materialToGeometryMap[materialName].push_back(geom);
	}

	std::list<std::string> materialNames(materialNamesSet.begin(), materialNamesSet.end());

	std::list<ot::EntityInformation> facetEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(facetIdList, facetEntitiesInfo);

	// Build a map for the facet entities id -> version information
	std::map<ot::UID, ot::UID> facetIDtoVersionMap;
	for (auto facetInfo : facetEntitiesInfo)
	{
		facetIDtoVersionMap[facetInfo.getEntityID()] = facetInfo.getEntityVersion();
	}

	std::list<ot::EntityInformation> materialEntitiesInfo;
	ot::ModelServiceAPI::getEntityInformation(materialNames, materialEntitiesInfo);

	// Read all facet entities
	DataBase::instance().prefetchDocumentsFromStorage(facetEntitiesInfo);

	// Read all relevant material entities
	DataBase::instance().prefetchDocumentsFromStorage(materialEntitiesInfo);

	// Create the materials one-by-one and add the corresponding objects (write the stl files and add them to the solver script)
	std::list<EntityMaterial*> materialEntities;
	std::list<EntityFacetData*> facetEntities;
	int materialCount = 1;

	// Determine the shape priorities (we store them as doubles combined for material and shape priorities. OpenEMS needs them as an integer)
	std::map<std::string, double> shapeNameToPriorityMap;
	for (auto material : materialEntitiesInfo)
	{
		EntityMaterial* materialEntity = dynamic_cast<EntityMaterial*>(ot::EntityAPI::readEntityFromEntityIDandVersion(material.getEntityID(), material.getEntityVersion()));
		if (materialEntity == nullptr)
		{
			throw(std::string("Unable to load material: ") + material.getEntityName());
		}

		materialEntities.push_back(materialEntity);

		EntityPropertiesDouble* meshPriority = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Mesh priority"));
		double materialPriority = meshPriority != nullptr ? meshPriority->getValue() : 0.0;

		for (auto geomEntity : materialToGeometryMap[materialEntity->getName()])
		{
			EntityPropertiesDouble* shapePriorityProperty = dynamic_cast<EntityPropertiesDouble*>(geomEntity->getProperties().getProperty("Mesh priority"));
			double shapePriority = shapePriorityProperty != nullptr ? shapePriorityProperty->getValue() : 0.0;

			shapeNameToPriorityMap[geomEntity->getName()] = shapePriority + materialPriority;
		}
	}

	std::map<std::string, int> shapeNameToPriorityIntMap = createIntegerPriorities(shapeNameToPriorityMap);

	runCommand << "#=================================================================================\n";
	runCommand << "# Define material and shapes\n";
	runCommand << "#=================================================================================\n";

	// Loop for all materials and store all shapes belonging to this material
	for (auto materialEntity : materialEntities)
	{
		EntityPropertiesSelection* materialType = dynamic_cast<EntityPropertiesSelection*>(materialEntity->getProperties().getProperty("Material type"));

		std::string openEMSMaterialName = "material" + std::to_string(materialCount);

		double minPriority = DBL_MAX;

		if (materialType->getValue() == "PEC")
		{
			runCommand << openEMSMaterialName << " = CSX.AddMetal(\"" << openEMSMaterialName << "\")\n";
		}
		else if (materialType->getValue() == "Volumetric")
		{
			EntityPropertiesDouble* permittivity = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Permittivity (relative)"));
			EntityPropertiesDouble* permeability = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Permeability (relative)"));
			EntityPropertiesDouble* conductivity = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Conductivity"));

			double epsilon = permittivity != nullptr ? permittivity->getValue() : 1.0;
			double mue     = permeability != nullptr ? permeability->getValue() : 1.0;
			double kappa   = conductivity != nullptr ? conductivity->getValue() : 0.0;

			runCommand << openEMSMaterialName << " = CSX.AddMaterial(\"" << openEMSMaterialName << "\", epsilon=" << epsilon << ", mue=" << mue
			           << ", kappa=" << kappa << ", sigma=0.0, density=" << materialEntity->getMassDensity() << ")\n";
		}
		else
		{
			assert(0); // Unknown material type
		}

		// Now add all shapes for this material
		int shapeCount = 1;
		for (auto geomEntity : materialToGeometryMap[materialEntity->getName()])
		{
			std::string stlFileName = tempDirPath + "\\shape" + std::to_string(materialCount) + "_" + std::to_string(shapeCount) + ".stl";

			// Load the facets
			EntityFacetData* facetData = dynamic_cast<EntityFacetData*>(ot::EntityAPI::readEntityFromEntityIDandVersion(geomEntity->getFacetsStorageObjectID(), facetIDtoVersionMap[geomEntity->getFacetsStorageObjectID()]));
			if (facetData == nullptr)
			{
				throw(std::string("Unable to load facets for shape: ") + geomEntity->getName());
			}

			facetEntities.push_back(facetData);

			if (!storeSTLGeometry(facetData, stlFileName))
			{
				throw(std::string("Unable to write facets as STL file: ") + stlFileName);
			}

			runCommand << "stl" << materialCount << "_" << shapeCount << " = " << openEMSMaterialName << ".AddPolyhedronReader(\"" << escapeBackslashes(stlFileName) << "\", priority = " << shapeNameToPriorityIntMap[geomEntity->getName()] << ")\n";
			runCommand << "stl" << materialCount << "_" << shapeCount << ".ReadFile()\n";

			maximumObjectPriority = std::max(maximumObjectPriority, shapeNameToPriorityIntMap[geomEntity->getName()]);

			shapeCount++;
		}

		materialCount++;
	}

	// Clean up facet entities
	for (auto facets : facetEntities)
	{
		delete facets;
	}

	// Clean up material entities
	for (auto material : materialEntities)
	{
		delete material;
	}

	// Clean up geometry entities
	for (auto geom : geometryEntities)
	{
		delete geom;
	}

	// Handle the background material
	addBackgroundMaterial(runCommand);
}

void FDTDSolver::addBackgroundMaterial(std::stringstream& runCommand)
{
	EntityPropertiesSelection* backgroundMode = dynamic_cast<EntityPropertiesSelection*>(meshEntity->getProperties().getProperty("Background mode"));
	EntityPropertiesEntityList* backgroundMaterial = dynamic_cast<EntityPropertiesEntityList*>(meshEntity->getProperties().getProperty("Background material"));

	bool isPECBackground = false;
	double epsilon       = 1.0;
	double mue           = 1.0;
	double kappa         = 0.0;
	double density       = 0.0;

	if (backgroundMode != nullptr)
	{
		if (backgroundMode->getValue() == "Field free")
		{
			isPECBackground = true;
		}
		else
		{
			if (backgroundMaterial != nullptr)
			{
				ot::EntityInformation backgroundInfo;
				ot::ModelServiceAPI::getEntityInformation(backgroundMaterial->getValueName(), backgroundInfo);

				EntityMaterial* materialEntity = dynamic_cast<EntityMaterial*>(ot::EntityAPI::readEntityFromEntityIDandVersion(backgroundInfo.getEntityID(), backgroundInfo.getEntityVersion()));
				if (materialEntity == nullptr)
				{
					throw(std::string("Unable to load background material: ") + backgroundMaterial->getValueName());
				}

				EntityPropertiesSelection* materialType = dynamic_cast<EntityPropertiesSelection*>(materialEntity->getProperties().getProperty("Material type"));

				if (materialType->getValue() == "PEC")
				{
					isPECBackground = true;
				}
				else if (materialType->getValue() == "Volumetric")
				{
					isPECBackground = false;

					EntityPropertiesDouble* permittivity = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Permittivity (relative)"));
					EntityPropertiesDouble* permeability = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Permeability (relative)"));
					EntityPropertiesDouble* conductivity = dynamic_cast<EntityPropertiesDouble*>(materialEntity->getProperties().getProperty("Conductivity"));

					epsilon = permittivity != nullptr ? permittivity->getValue() : 1.0;
					mue     = permeability != nullptr ? permeability->getValue() : 1.0;
					kappa   = conductivity != nullptr ? conductivity->getValue() : 0.0;
					density = materialEntity->getMassDensity();
				}
			}
			else
			{
				isPECBackground = false;
			}
		}
	}

	if (isPECBackground)
	{
		runCommand << "background = CSX.AddMetal(\"background\")\n";
	}
	else
	{
		runCommand << "background = CSX.AddMaterial(\"background\", epsilon=" << epsilon << ", mue=" << mue
		           << ", kappa=" << kappa << ", sigma=0.0, density=" << density << ")\n";
	}

	runCommand << "background.AddBox(start = [" << xLines.front() << ", " << yLines.front() << ", " << zLines.front() << "], "
		                            "stop = [" << xLines.back() << ", " << yLines.back() << ", " << zLines.back() << "], priority = 0)\n";
}

std::map<std::string, int> FDTDSolver::createIntegerPriorities(const std::map<std::string, double>& shapeNameToPriorityMap, double tolerance)
{
	std::vector<std::pair<std::string, double>> sortedPriorities(
		shapeNameToPriorityMap.begin(),
		shapeNameToPriorityMap.end()
	);

	// Sort by double priority in ascending order
	std::sort(
		sortedPriorities.begin(),
		sortedPriorities.end(),
		[](const auto& a, const auto& b)
		{
			return a.second < b.second;
		}
	);

	std::map<std::string, int> result;

	if (sortedPriorities.empty()) {
		return result;
	}

	int integerPriority = 1;
	double groupPriority = sortedPriorities.front().second;

	for (const auto& [name, priority] : sortedPriorities) {
		// Start a new group if the priority differs by more than the tolerance
		if (std::abs(priority - groupPriority) > tolerance) {
			++integerPriority;
			groupPriority = priority;
		}

		result[name] = integerPriority;
	}

	return result;
}

bool FDTDSolver::storeSTLGeometry(EntityFacetData* facetData, const std::string &stlFileName)
{
	// We copy the node vector, since we want to make sure that all close points are snapped together
	auto nodes = facetData->getNodeVector();
	moveMergedNodesOutward(nodes, 1e-9, 1e-3 * minimumMeshStepWidth);

	auto& triangles = facetData->getTriangleList();

	std::ofstream file(stlFileName);
	if (!file) {
		return false;
	}

	file << std::scientific << std::setprecision(9);
	file << "solid shape\n";

	for (auto& triangle : triangles) {
		const std::size_t i0 =
			static_cast<std::size_t>(triangle.getNode(0));
		const std::size_t i1 =
			static_cast<std::size_t>(triangle.getNode(1));
		const std::size_t i2 =
			static_cast<std::size_t>(triangle.getNode(2));

		if (i0 >= nodes.size() ||
			i1 >= nodes.size() ||
			i2 >= nodes.size()) {
			return false;
		}

		auto& p0 = nodes[i0];
		auto& p1 = nodes[i1];
		auto& p2 = nodes[i2];

		const double ux = p1.getCoord(0) - p0.getCoord(0);
		const double uy = p1.getCoord(1) - p0.getCoord(1);
		const double uz = p1.getCoord(2) - p0.getCoord(2);

		const double vx = p2.getCoord(0) - p0.getCoord(0);
		const double vy = p2.getCoord(1) - p0.getCoord(1);
		const double vz = p2.getCoord(2) - p0.getCoord(2);

		double nx = uy * vz - uz * vy;
		double ny = uz * vx - ux * vz;
		double nz = ux * vy - uy * vx;

		const double length = std::sqrt(nx * nx + ny * ny + nz * nz);

		if (length > 0.0) {
			nx /= length;
			ny /= length;
			nz /= length;
		}

		file << "  facet normal " << nx << ' ' << ny << ' ' << nz << '\n';
		file << "    outer loop\n";

		file << "      vertex "
			<< p0.getCoord(0) << ' '
			<< p0.getCoord(1) << ' '
			<< p0.getCoord(2) << '\n';

		file << "      vertex "
			<< p1.getCoord(0) << ' '
			<< p1.getCoord(1) << ' '
			<< p1.getCoord(2) << '\n';

		file << "      vertex "
			<< p2.getCoord(0) << ' '
			<< p2.getCoord(1) << ' '
			<< p2.getCoord(2) << '\n';

		file << "    endloop\n";
		file << "  endfacet\n";
	}

	file << "endsolid mesh\n";

	return file.good();
}

void FDTDSolver::addSolverSetup(std::stringstream& runCommand)
{
	EntityPropertiesSelection* excitationTypeProperty  = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Type"));
	EntityPropertiesDouble*    fMinProperty            = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Fmin"));
	EntityPropertiesDouble*    fMaxProperty            = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Fmax"));
	EntityPropertiesInteger*   fStepsProperty          = dynamic_cast<EntityPropertiesInteger*>(solverEntity->getProperties().getProperty("Fsamples"));

	EntityPropertiesInteger*   maxTimestepsProperty    = dynamic_cast<EntityPropertiesInteger*>(solverEntity->getProperties().getProperty("Max. timesteps"));
	EntityPropertiesDouble*    energyStopLevelProperty = dynamic_cast<EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Energy stop level"));
	EntityPropertiesInteger*   oversamplingProperty    = dynamic_cast<EntityPropertiesInteger*>(solverEntity->getProperties().getProperty("Oversampling"));

	std::string excitationType = (excitationTypeProperty != nullptr) ? excitationTypeProperty->getValue() : "Gaussian";
	double fMin                = (fMinProperty != nullptr) ? fMinProperty->getValue() : 0.0;
	double fMax                = (fMaxProperty != nullptr) ? fMaxProperty->getValue() : 0.0;
	long long fSteps           = (fStepsProperty != nullptr) ? fStepsProperty->getValue() : 201;
	long long maxTimesteps     = (maxTimestepsProperty != nullptr) ? maxTimestepsProperty->getValue() : 1000000;
	energyStopLevel            = (energyStopLevelProperty != nullptr) ? energyStopLevelProperty->getValue() : 1e-5;
	int oversamplingFactor     = (oversamplingProperty != nullptr) ? oversamplingProperty->getValue() : 4;

	if (fMin < 0 || fMin >= fMax) throw(std::string("Invalid frequency range. Range must not be empty."));
	if (excitationType != "Gaussian" && excitationType != "Automatic" && excitationType != "Band Limited")
		throw(std::string("Unknown excitation type."));

	runCommand << "#=================================================================================\n";
	runCommand << "# Setup solver and define frequency ranges\n";
	runCommand << "#=================================================================================\n";

	runCommand << "CSX = ContinuousStructure()\n";
	runCommand << "FDTD = openEMS(NrTS=" << maxTimesteps << ", EndCriteria=" << energyStopLevel << ", OverSampling=" << oversamplingFactor << ")\n";
	runCommand << "FDTD.SetCSX(CSX)\n";

	runCommand << bandLimitedExcitation;
	runCommand << "excitation_type = '" << excitationType << "'\nmax_steps = " << maxTimesteps << "\n";

	EntityPropertiesSelection* xminBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Xmin"));
	EntityPropertiesSelection* xmaxBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Xmax"));
	EntityPropertiesSelection* yminBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Ymin"));
	EntityPropertiesSelection* ymaxBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Ymax"));
	EntityPropertiesSelection* zminBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Zmin"));
	EntityPropertiesSelection* zmaxBoundaryProperty = dynamic_cast<EntityPropertiesSelection*>(solverEntity->getProperties().getProperty("Zmax"));

	xminBoundary = (xminBoundaryProperty != nullptr) ? xminBoundaryProperty->getValue() : "PEC";
	xmaxBoundary = (xmaxBoundaryProperty != nullptr) ? xmaxBoundaryProperty->getValue() : "PEC";
	yminBoundary = (yminBoundaryProperty != nullptr) ? yminBoundaryProperty->getValue() : "PEC";
	ymaxBoundary = (ymaxBoundaryProperty != nullptr) ? ymaxBoundaryProperty->getValue() : "PEC";
	zminBoundary = (zminBoundaryProperty != nullptr) ? zminBoundaryProperty->getValue() : "PEC";
	zmaxBoundary = (zmaxBoundaryProperty != nullptr) ? zmaxBoundaryProperty->getValue() : "PEC";

	runCommand << "f_start = " << fMin * entityUnits->getScaleToSIFrequency() << "\n";
	runCommand << "f_stop  = " << fMax * entityUnits->getScaleToSIFrequency() << "\n";
	runCommand << "f_samples = " << fSteps << "\n";
}

void FDTDSolver::addSolverRun(std::stringstream& runCommand)
{
	EntityPropertiesBoolean* debug = dynamic_cast<EntityPropertiesBoolean*>(solverEntity->getProperties().getProperty("Debug"));
	assert(debug != nullptr);

	bool debugFlag = false;
	if (debug != nullptr) debugFlag = debug->getValue();

	runCommand << "#=================================================================================\n";
	runCommand << "# Run FDTD solver\n";
	runCommand << "#=================================================================================\n";

	runCommand <<
		"pulse_duration = configure_excitation(FDTD, ports, excitation_type, f_start, f_stop)\n"
		"# Store the excitation properties and their original vectors\n"
		"port_excitations = {}\n"
		"\n"
		"for port_number in ports:\n"
		"    properties = CSX.GetPropertiesByName(\n"
		"        f\"port_excite_{port_number}\"\n"
		"    )\n"
		"\n"
		"    if len(properties) != 1:\n"
		"        raise RuntimeError(\n"
		"            f\"Excitation property for port {port_number} not found\"\n"
		"        )\n"
		"\n"
		"    excitation_property = properties[0]\n"
		"\n"
		"    port_excitations[port_number] = {\n"
		"        \"property\": excitation_property,\n"
		"        \"base_vector\": np.array(\n"
		"            excitation_property.GetExcitation(),\n"
		"            dtype=float\n"
		"        )\n"
		"    }\n"
		"\n";

	runCommand << "excitation_list = [\n";

	for (const auto& excitation : excitationList)
	{
		runCommand << "    {";

		bool firstEntry = true;

		for (const auto& [portNumber, amplitude] : excitation)
		{
			if (!firstEntry)
				runCommand << ", ";

			runCommand << portNumber << ": " << amplitude;
			firstEntry = false;
		}

		runCommand << "},\n";
	}

	runCommand << 
		"]\n"
		"\n"
		"for run_index, excitation_settings in enumerate(\n"
		"    excitation_list,\n"
		"    start=1\n"
		"):\n"
		"    for port_number, data in port_excitations.items():\n"
		"        amplitude = excitation_settings.get(\n"
		"            port_number,\n"
		"            0.0\n"
		"        )\n"
		"\n"
		"        data[\"property\"].SetExcitation(\n"
		"            amplitude * data[\"base_vector\"]\n"
		"        )\n"
		"\n"
		"    run_path = os.path.join(\n"
		"        Sim_Path,\n"
		"        f\"run_{run_index}\"\n"
		"    )\n"
		"\n"
		"    os.makedirs(run_path, exist_ok=True)\n";

	if (debugFlag)
	{
		runCommand <<
			"    CSX.Write2XML(\n"
			"        os.path.join(run_path, \"input.xml\")\n"
			"    )\n"
			"\n";
	}

	runCommand <<
		"    excitation_text = \", \".join(\n"
		"        f\"port {port_number}\"\n"
		"        if np.isclose(amplitude, 1.0)\n"
		"        else f\"port {port_number}: {amplitude}\"\n"
		"        for port_number, amplitude in excitation_settings.items()\n"
		"    )\n"
		"\n"
		"    print('\\n' + '-' * 81)\n"
		"    print(f'Starting solver run {run_index} of {len(excitation_list)}: excitation {excitation_text}')\n"
		"    print('-' * 81, flush=True)\n"
		"\n";

	runCommand << "    run_excitation(FDTD, run_path, run_index, pulse_duration, max_steps, verbose=0";
	constexpr const char* faces[] = { "xmin", "xmax", "ymin", "ymax", "zmin", "zmax" };
	for (size_t face = 0; face < portExtension.cells.size(); ++face)
	{
		if (portExtension.cells[face])
			runCommand << ", energy_margin_" << faces[face] << "='" << portExtension.cells[face] << "'";
	}
	runCommand << ")\n\n";

	runCommand << 
		"    write_field_dump_norm_files(\n"
		"        run_path = run_path,\n"
		"        ports = ports,\n"
		"        excitation_settings = excitation_settings,\n"
		"        peak_power_w = 1.0\n"
		"    )\n"
		"\n";
}

void FDTDSolver::addPostprocessing(std::stringstream& runCommand)
{
	runCommand << "#=================================================================================\n";
	runCommand << "# Define post-processing\n";
	runCommand << "#=================================================================================\n";

	addSparameterPostprocessing(runCommand);
	addFarfieldPostprocessing(runCommand);
}

void FDTDSolver::addSparameterPostprocessing(std::stringstream& runCommand)
{
	runCommand <<
		"### S-parameter postprocessing\n"
		"freq = np.linspace(max(f_start, 1e-6 * f_stop), f_stop, f_samples)\n"
		"\n"
		"for run_index, excitation_settings in enumerate(excitation_list, start=1):\n"
		"    active_ports = [\n"
		"        port_number\n"
		"        for port_number, amplitude in excitation_settings.items()\n"
		"        if amplitude != 0.0\n"
		"    ]\n"
		"\n"
		"    # Ignore simultaneous port excitations for S-parameter evaluation\n"
		"    if len(active_ports) != 1:\n"
		"        continue\n"
		"\n"
		"    input_port = active_ports[0]\n"
		"    run_path = os.path.join(Sim_Path, f'run_{run_index}')\n"
		"\n"
		"    for port in ports.values():\n"
		"        port_number = int(port.number)\n"
		"        port_type = type(port).__name__\n"
		"\n"
		"        calc_port_arguments = {}\n"
		"\n"
		"        # Determine the propagation axis: 0=x, 1=y, 2=z\n"
		"        propagation_axis = None\n"
		"\n"
		"        if port_type == 'MSLPort':\n"
		"            propagation_axis = int(port.prop_ny)\n"
		"        elif port_type in ('RectWGPort', 'WaveguidePort', 'GeneralWaveguidePort'):\n"
		"            propagation_axis = int(port.exc_ny)\n"
		"\n"
		"        # LumpedPort does not support a reference-plane shift\n"
		"        if propagation_axis is not None:\n"
		"            start_pos = float(port.start[propagation_axis])\n"
		"            stop_pos = float(port.stop[propagation_axis])\n"
		"\n"
		"            if stop_pos == start_pos:\n"
		"                raise ValueError(\n"
		"                    f'Port {port_number}: cannot determine propagation '\n"
		"                    'direction because start and stop are identical '\n"
		"                    'along the propagation axis.'\n"
		"                )\n"
		"\n"
		"            direction = 1 if stop_pos > start_pos else -1\n"
		"\n"
		"            # Always refer to the original mesh, before port extension.\n"
		"            reference_pos = reference_bounds[propagation_axis][0 if direction > 0 else 1]\n"
		"\n"
		"            # Signed distance from port.start in propagation direction\n"
		"            # Use drawing units; do not multiply by gunit\n"
		"            calc_port_arguments['ref_plane_shift'] = (\n"
		"                direction * (reference_pos - start_pos)\n"
		"            )\n"
		"\n"
		"        port.CalcPort(\n"
		"            run_path,\n"
		"            freq,\n"
		"            **calc_port_arguments\n"
		"        )\n"
		"\n"
		"        u_time = getattr(\n"
		"            port,\n"
		"            'u_time',\n"
		"            port.u_data.ui_time[0]\n"
		"        )\n"
		"        i_time = getattr(\n"
		"            port,\n"
		"            'i_time',\n"
		"            port.i_data.ui_time[0]\n"
		"        )\n"
		"\n"
		"        save_xy_data(\n"
		"            u_time,\n"
		"            port.ut_tot,\n"
		"            f'run_{run_index}/port_u_{port_number}'\n"
		"        )\n"
		"        save_xy_data(\n"
		"            i_time,\n"
		"            port.it_tot,\n"
		"            f'run_{run_index}/port_i_{port_number}'\n"
		"        )\n"
		"\n"
		"        # Use the same reference impedance as the S-parameter calculation.\n"
		"        port_impedance = np.broadcast_to(\n"
		"            np.asarray(port.Z_ref, dtype=np.complex128),\n"
		"            freq.shape\n"
		"        )\n"
		"\n"
		"        save_xy_data(\n"
		"            freq,\n"
		"            port_impedance,\n"
		"            f'port_z_{port.number}'\n"
		"        )\n"
		"\n"
		"    incident_wave = power_wave(ports[input_port], True)\n"
		"    for output_port in sorted(ports.keys()):\n"
		"        s_parameter = power_wave(ports[output_port], False) / incident_wave\n"
		"\n"
		"        save_xy_data(\n"
		"            freq,\n"
		"            s_parameter,\n"
		"            f's{output_port},{input_port}'\n"
		"        )\n";
	//"    save_xy_data(\n"
	//"        freq,\n"
	//"        input_impedance,\n"
	//"        f'Zin{input_port}'\n"
	//"    )\n"
	//"\n"
	//"    save_xy_data(\n"
	//"        freq,\n"
	//"        ports[input_port].ZL,\n"
	//"        f'ZL_analytic_{input_port}'\n"
	//"    )\n"
	"\n";
}

void FDTDSolver::addFarfieldPostprocessing(std::stringstream& runCommand)
{
	// Loop through all farfield dumps and calculate the results

	runCommand <<
		"\n\n### Farfield postprocessing\n";

	// Define the class which is needed for accumulating all farfield data into a single table
	runCommand << R"PY(
import numpy as np

class FarFieldTable:
    COLUMNS = (
        "Frequency", "Theta", "Phi",
        "Etheta_Abs", "Etheta_Phase",
        "Ephi_Abs", "Ephi_Phase", "Eabs"
    )

    def __init__(self):
        self._blocks = []
        self._nrows = 0

    def append(
        self, ff, frequencies, theta_deg, phi_deg,
        normalization_factors=None
    ):
        frequencies = np.asarray(
            frequencies, dtype=np.float64
        ).reshape(-1)

        theta = np.asarray(
            theta_deg, dtype=np.float64
        ).reshape(-1)

        phi = np.asarray(
            phi_deg, dtype=np.float64
        ).reshape(-1)

        nf, nt, np_ = frequencies.size, theta.size, phi.size

        if normalization_factors is None:
            normalization_factors = np.ones(
                nf, dtype=np.complex128
            )
        else:
            normalization_factors = np.asarray(
                normalization_factors, dtype=np.complex128
            ).reshape(-1)

            if normalization_factors.size != nf:
                raise ValueError(
                    "One normalization factor per frequency is required."
                )

            if np.any(~np.isfinite(normalization_factors)):
                raise ValueError(
                    "Normalization factors must be finite."
                )
        if len(ff.E_theta) != nf or len(ff.E_phi) != nf:
            raise ValueError("Field count does not match frequency count.")

        nrows = nf * nt * np_
        if nrows == 0:
            return 0

        data = np.empty((nf, nt, np_, 8), dtype=np.float64)

        # Use the originally requested frequencies and angles.
        data[..., 0] = frequencies[:, None, None]
        data[..., 1] = theta[None, :, None]
        data[..., 2] = phi[None, None, :]

        for k in range(nf):
            # Apply the complex factor before extracting magnitude and phase.
            # This leaves the raw NF2FF result object unchanged.
            factor = normalization_factors[k]
            et = np.asarray(ff.E_theta[k], dtype=np.complex128) * factor
            ep = np.asarray(ff.E_phi[k], dtype=np.complex128) * factor

            if et.shape != (nt, np_) or ep.shape != (nt, np_):
                raise ValueError(
                    f"Frequency index {k}: expected shape {(nt, np_)}, "
                    f"got E_theta={et.shape}, E_phi={ep.shape}."
                )

            plane = data[k]
            np.abs(et, out=plane[..., 3])
            plane[..., 4] = np.angle(et, deg=True)
            np.abs(ep, out=plane[..., 5])
            plane[..., 6] = np.angle(ep, deg=True)
            np.hypot(plane[..., 3], plane[..., 5], out=plane[..., 7])

        self._blocks.append(data.reshape(nrows, 8))
        self._nrows += nrows
        return nrows

    def to_numpy(self):
        if not self._blocks:
            return np.empty((0, 8), dtype=np.float64)
        return np.concatenate(self._blocks, axis=0)

    def remove_duplicates(self, keep="last", key_decimals=None):
        if keep not in ("first", "last"):
            raise ValueError("keep must be 'first' or 'last'.")

        if key_decimals is not None and len(key_decimals) != 3:
            raise ValueError("key_decimals must contain three integers.")

        if self._nrows < 2:
            return 0

        data = self.to_numpy()
        keys = data[:, :3]

        # Optional: only round the comparison keys.
        if key_decimals is not None:
            keys = np.column_stack([
                np.round(keys[:, column], decimals=decimals)
                for column, decimals in enumerate(key_decimals)
            ])

        if keep == "last":
            _, indices = np.unique(
                keys[::-1], axis=0, return_index=True
            )
            indices = len(data) - 1 - indices
        else:
            _, indices = np.unique(
                keys, axis=0, return_index=True
            )

        removed = len(data) - len(indices)

        if removed:
            indices.sort()
            self._blocks = [data[indices]]
            self._nrows = len(indices)

        return removed

    def save_csv(self, filename, delimiter=";", header=True):
        with open(filename, "w", encoding="utf-8", newline="") as output:
            if header:
                output.write(delimiter.join(self.COLUMNS) + "\n")

            for block in self._blocks:
                np.savetxt(
                    output, block, delimiter=delimiter, fmt="%.17g"
                )

    def save_txt(self, filename, header=True):
        self.save_csv(filename, delimiter="\t", header=header)

    def clear(self):
        self._blocks.clear()
        self._nrows = 0

    def __len__(self):
        return self._nrows

)PY";

	// Process all farfield definitions, calculate the farfields and write them to the table
	runCommand <<
		"\n\nfor run_index, excitation_settings in enumerate(excitation_list, start=1):\n"
		"\n"
		"    run_path = os.path.join(Sim_Path, f'run_{run_index}')\n"
		"    far_fields = FarFieldTable()\n"
		"\n";

	for (auto farfieldDump : farfieldDumpList)
	{
		std::string frequencies = getFrequencyString(farfieldDump);
		std::string thetaAngles = getThetaAngles(farfieldDump);
		std::string phiAngles = getPhiAngles(farfieldDump);

		farfieldDumpFrequencies[farfieldDump->getName()] =
			getFrequencyList(farfieldDump);

		runCommand << "    ff_freq = [" << frequencies << "]\n";
		runCommand << "    theta_deg = [" << thetaAngles << "]\n";
		runCommand << "    phi_deg = [" << phiAngles << "]\n";

		runCommand <<
			"\n"
			"    ff = nf2ff.CalcNF2FF(\n"
			"        run_path, ff_freq, theta_deg, phi_deg,\n"
			"        radius=1.0,\n"
			"        center=[0, 0, 0],\n"
			"        read_cached=False\n"
			"    )\n"
			"\n"
			"    norm_factors = calculate_normalization_factors(\n"
			"        run_path=run_path,\n"
			"        ports=ports,\n"
			"        excitation_settings=excitation_settings,\n"
			"        frequencies=ff_freq,\n"
			"        peak_power_w=1.0\n"
			"    )\n"
			"\n"
			"    far_fields.append(\n"
			"        ff, ff_freq, theta_deg, phi_deg,\n"
			"        normalization_factors=norm_factors\n"
			"    )\n"
			"\n";
	}

	// Remove duplicates and write the result to the file farfields.txt
	runCommand <<
		"    far_fields.remove_duplicates(keep='last', key_decimals=(3, 9, 9))\n"
		"    far_fields.save_txt(os.path.join(run_path, 'farfields.txt'), header=True)\n"
		"\n";
}

std::string FDTDSolver::getThetaAngles(EntityFarfieldDump* farfieldDump)
{
	EntityPropertiesSelection* typeProperty = dynamic_cast<EntityPropertiesSelection*>(farfieldDump->getProperties().getProperty("Type"));
	if (typeProperty == nullptr) return "";

	bool fixedTheta = (typeProperty->getValue() == "1D (Theta constant)");

	std::stringstream angleList;
	angleList << std::defaultfloat << std::setprecision(6);

	if (fixedTheta)
	{
		EntityPropertiesDouble* thetaCutProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Theta cut (deg.)"));

		angleList << thetaCutProperty->getValue();
	}
	else
	{
		EntityPropertiesDouble* thetaMinProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Theta min (deg.)"));
		EntityPropertiesDouble* thetaMaxProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Theta max (deg.)"));
		EntityPropertiesInteger* thetaStepsProperty = dynamic_cast<EntityPropertiesInteger*>(farfieldDump->getProperties().getProperty("Theta steps"));

		double angleMin = thetaMinProperty->getValue();
		double angleMax = thetaMaxProperty->getValue();
		int angleSteps  = thetaStepsProperty->getValue();

		if (angleSteps > 0)
		{
			double angleStepWidth = (angleMax - angleMin) / angleSteps;

			for (int step = 0; step <= angleSteps; step++)
			{
				double angle = angleMin + step * angleStepWidth;

				if (step > 0) angleList << ", ";
				angleList << angle;
			}
		}
	}

	return angleList.str();
}

std::string FDTDSolver::getPhiAngles(EntityFarfieldDump* farfieldDump)
{
	EntityPropertiesSelection* typeProperty = dynamic_cast<EntityPropertiesSelection*>(farfieldDump->getProperties().getProperty("Type"));
	if (typeProperty == nullptr) return "";

	bool fixedPhi = (typeProperty->getValue() == "1D (Phi constant)");

	std::stringstream angleList;
	angleList << std::defaultfloat << std::setprecision(6);

	if (fixedPhi)
	{
		EntityPropertiesDouble* phiCutProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Phi cut (deg.)"));

		angleList << phiCutProperty->getValue();
	}
	else
	{
		EntityPropertiesDouble* phiMinProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Phi min (deg.)"));
		EntityPropertiesDouble* phiMaxProperty = dynamic_cast<EntityPropertiesDouble*>(farfieldDump->getProperties().getProperty("Phi max (deg.)"));
		EntityPropertiesInteger* phiStepsProperty = dynamic_cast<EntityPropertiesInteger*>(farfieldDump->getProperties().getProperty("Phi steps"));

		double angleMin = phiMinProperty->getValue();
		double angleMax = phiMaxProperty->getValue();
		int angleSteps  = phiStepsProperty->getValue();

		if (angleSteps > 0)
		{
			double angleStepWidth = (angleMax - angleMin) / angleSteps;

			for (int step = 0; step <= angleSteps; step++)
			{
				double angle = angleMin + step * angleStepWidth;

				if (step > 0) angleList << ", ";
				angleList << angle;
			}
		}
	}

	return angleList.str();
}

void FDTDSolver::convertAndStoreResults(const std::string& logFileText)
{
	timeStepWidth = readTimeStepWidthFromLogText(logFileText);
	if (timeStepWidth == 0.0) throw(std::string("Unable to determine time step width."));

	ResultManager result1D(application->getModelComponent(), tempDirPath, solverEntity->getNameOnly() + " - 1D", solverEntity->getName() + "/Results");
	ResultManager resultFarfields(application->getModelComponent(), tempDirPath, solverEntity->getNameOnly() + " - Farfields", solverEntity->getName() + "/Results");

	std::size_t runIndex = 1;

	std::list<std::string> excitationStringList;

	for (const auto& excitation : excitationList)
	{
		std::ostringstream stream;
		stream.imbue(std::locale::classic());
		stream << std::defaultfloat << std::setprecision(6);

		bool firstPort = true;

		for (const auto& [portNumber, amplitude] : excitation)
		{
			if (!firstPort)
				stream << '+';

			stream << portNumber;

			if (amplitude != 1.0)
				stream << '(' << amplitude << ')';

			firstPort = false;
		}

		const std::string excitationString = " (" + stream.str() + ")";

		// Process the current run here
		std::string resultFolderName = "run_" + std::to_string(runIndex) + "\\";

		// Convert the excitation signals
		convert1DTimeSignal("Excitation/E-Field" + excitationString, resultFolderName + "et", "E-Field Excitation", result1D);
		convert1DTimeSignal("Excitation/H-Field" + excitationString, resultFolderName + "ht", "H-Field Excitation", result1D);

		// Convert the port voltages and currents
		for (int port : portList)
		{
			std::string portName = std::to_string(port);

			convert1DTimeSignal("Ports/Currents/I" + portName + excitationString, resultFolderName + "port_i_" + portName, "Port " + portName + " Current", result1D, 1);
			convert1DTimeSignal("Ports/Voltages/V" + portName + excitationString, resultFolderName + "port_u_" + portName, "Port " + portName + " Voltage", result1D, 1);
		}

		// Convert the field dumps
		convertAndStoreFieldDumps(resultFolderName, excitationString);

		// Convert and store the farfield
		convertAndStoreFarfields(resultFolderName, excitationString, resultFarfields);

		excitationStringList.push_back(excitationString);

		++runIndex;
	}

	// Convert the port impedances
	convertAndStorePortImpedances(result1D);

	// Convert the S-parameters
	convertAndStoreSParameters(result1D);

	result1D.storeResults({}, {}, {}, 0.0, 0.0, 0.0, 0.0, std::string());

	double structureCx = 0.0, structureCy = 0.0, structureCz = 0.0, structureD = 0.0;
	determineStructureDimensions(structureCx, structureCy, structureCz, structureD);

	resultFarfields.storeResults(excitationStringList, farfieldDumpList, farfieldDumpFrequencies, structureCx, structureCy, structureCz, structureD, entityUnits->getFrequencyUnit());
	storePortModeResults();
}

void FDTDSolver::determineStructureDimensions(double& structureCx, double& structureCy, double& structureCz, double& structureD)
{
	double xmin = xLines.front();
	double xmax = xLines.back();
	double ymin = yLines.front();
	double ymax = yLines.back();
	double zmin = zLines.front();
	double zmax = zLines.back();
	
	structureCx = 0.5 * (xmin + xmax);
	structureCy = 0.5 * (ymin + ymax);
	structureCz = 0.5 * (zmin + zmax);

	structureD = sqrt((xmax - xmin) * (xmax - xmin) + (ymax - ymin) * (ymax - ymin) + (zmax - zmin) * (zmax - zmin));
}

void FDTDSolver::convertAndStoreFieldDumps(const std::string &resultFolderName, const std::string &excitationString)
{
	for (auto fieldDump : fieldDumpList)
	{
		std::string fieldDumpName = getFieldDumpName(fieldDump);

		std::string fieldType, unit;
		getFieldTypeAndUnit(fieldDump, fieldType, unit);

		if (isFrequencyDump(fieldDump))
		{
			convertAndStoreFrequencyDomainDump(resultFolderName, fieldDumpName, fieldType, excitationString, unit, fieldDump);
		}
		else
		{
			convertAndStoreTimeDomainDump(resultFolderName, fieldDumpName, fieldType, excitationString, unit, fieldDump);
		}
	}
}

void FDTDSolver::convertAndStoreFarfields(const std::string& resultFolderName, const std::string& excitationString, ResultManager &result1D)
{
	std::string fileName = tempDirPath + "\\" + resultFolderName + "farfields.txt";

	result1D.convertFarfield(fileName, entityUnits->getFrequencyUnit(), entityUnits->getScaleToSIFrequency(), excitationString);
}

void FDTDSolver::convertAndStoreSParameters(ResultManager &result1D)
{
	std::set<int> processedInputPorts;

	for (const auto& excitation : excitationList)
	{
		int inputPort = 0;
		std::size_t activePortCount = 0;

		for (const auto& [portNumber, amplitude] : excitation)
		{
			if (amplitude != 0.0)
			{
				inputPort = portNumber;
				++activePortCount;
			}
		}

		// Only process single-port excitations.
		if (activePortCount != 1)
			continue;

		// Avoid converting the same S-parameters more than once.
		if (!processedInputPorts.insert(inputPort).second)
			continue;

		for (const int outputPort : portList)
		{
			const std::string indices =
				std::to_string(outputPort) +
				"," +
				std::to_string(inputPort);

			convert1DFrequencySpectrum(
				"S-Parameter/S" + indices,
				"s" + indices,
				"S" + indices,
				result1D);
		}
	}
}

void FDTDSolver::convertAndStorePortImpedances(ResultManager& result1D)
{
	for (const int port : portList)
	{
		const std::string portName = std::to_string(port);

		convert1DFrequencySpectrum(
			"Ports/Impedances/Z" + portName,
			"port_z_" + portName,
			"Z" + portName,
			result1D);
	}
}

double FDTDSolver::readTimeStepWidthFromLogText(const std::string& logFileText)
{
	const std::string keyword = "FDTD timestep is: ";

	const std::size_t valueStart = logFileText.find(keyword);
	if (valueStart == std::string::npos) 
	{
		return 0.0;
	}

	const std::size_t numberStart = valueStart + keyword.length();
	const std::size_t semicolonPos = logFileText.find(';', numberStart);

	if (semicolonPos == std::string::npos) 
	{
		return 0.0;
	}

	try 
	{
		const std::string numberText =
			logFileText.substr(numberStart, semicolonPos - numberStart);

		return std::stod(numberText);
	}
	catch (const std::exception&) 
	{
		return 0.0;
	}
}

void FDTDSolver::convert1DTimeSignal(const std::string& resultName, const std::string& fileName, const std::string& quantityName, ResultManager &result1D, int readDataColumnOnly)
{
	result1D.convert1D(resultName, fileName, quantityName, "", "Time", entityUnits->getTimeUnit(), entityUnits->getScaleToSITime(), readDataColumnOnly);
}

void FDTDSolver::convert1DFrequencySpectrum(const std::string& resultName, const std::string& fileName, const std::string& quantityName, ResultManager& result1D)
{
	result1D.convert1D(resultName, fileName, quantityName, "", "Frequency", entityUnits->getFrequencyUnit(), entityUnits->getScaleToSIFrequency());
}

void FDTDSolver::convertAndStoreTimeDomainDump(const std::string& resultFolder, const std::string& resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump)
{
	// Search for files of the form resultName_00010.vtr

	auto escape_regex = [](const std::string& s) {
		return std::regex_replace(s, std::regex(R"([.^$|()\\[*+?{\]])"), R"(\$&)");
	};

	std::list<std::string> resultFileList;

	for (const auto& entry : std::filesystem::directory_iterator(tempDirPath + "\\" + resultFolder)) {
		if (entry.is_regular_file()) {
			std::string name = toLower(entry.path().filename().string());

			std::string pattern_str = "^" + escape_regex(toLower(resultName)) + R"(_\d+\.vtr$)";
			std::regex pattern(pattern_str);

			if (std::regex_match(name, pattern))
			{
				std::string fullPath = entry.path().string();

				resultFileList.push_back(fullPath);
			}
		}
	}

	if (!resultFileList.empty())
	{
		convertAndStoreSingleTimeDomainDump(resultFileList, resultName, fieldType, postfix, unit, fieldDump);
	}
}

void FDTDSolver::convertAndStoreFrequencyDomainDump(const std::string& resultFolder, const std::string &resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump *fieldDump)
{
	if (fieldType == "SAR-Raw")
	{
		return;
	}

	const bool isScalarSar = fieldType == "SAR-local" || fieldType == "SAR_1g" || fieldType == "SAR_10g";

	auto escape_regex = [](const std::string& s) {
		return std::regex_replace(s, std::regex(R"([.^$|()\\[*+?{\]])"), R"(\$&)");
	};

	const std::string escapedName = escape_regex(toLower(resultName));
	const std::regex pattern("^" + escapedName + (isScalarSar ? R"(_f=([^_]+)\.vtr$)" : R"(_[^_]+_abs\.vtr$)"));

	for (const auto& entry : std::filesystem::directory_iterator(tempDirPath + "\\" + resultFolder)) {
		if (entry.is_regular_file()) {
			const std::string name = toLower(entry.path().filename().string());
			std::smatch match;

			if (std::regex_match(name, match, pattern))
			{
				const std::string fullPath = entry.path().string();
				if (isScalarSar)
				{
					double frequency = 0.0;
					if (toDouble(match[1].str(), frequency))
					{
						const std::string frequencyLabel = doubleToString(frequency / entityUnits->getScaleToSIFrequency());
						convertAndStoreScalarFrequencyDomainDump(fullPath, resultName + "(f=" + frequencyLabel + ")" + postfix, fieldType, unit, frequency);
					}
					continue;
				}

				// remove "_abs.vtr" (8 characters)
				std::string base = fullPath.substr(0, fullPath.size() - 8);

				std::string absFile  = base + "_abs.vtr";
				std::string argFile  = base + "_arg.vtr";
				std::string normFile = base + ".norm";

				if (std::filesystem::exists(absFile) && std::filesystem::exists(argFile))
				{
					convertAndStoreSingleFrequencyDomainDump(absFile, argFile, normFile, fieldType, postfix, unit, fieldDump);
				}
			}
		}
	}
}

void FDTDSolver::convertAndStoreScalarFrequencyDomainDump(const std::string& fileName, const std::string& resultName, const std::string& fieldType, const std::string& unit, double frequency)
{
	const std::vector<char> fileData = readFile(fileName);
	if (fileData.size() <= 1)
	{
		application->getUiComponent()->displayMessage("ERROR: Cannot read SAR result file: " + fileName + "\n");
		return;
	}

	auto* modelComponent = application->getModelComponent();
	EntityResultVtkScalar vtkResult(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
	// readFile appends a terminator. Store the original VTK bytes.
	vtkResult.setData(fileData.data(), fileData.size() - 1);
	vtkResult.setScalarInfo(fieldType, frequency, 1.0 / entityUnits->getScaleToSIDimension());
	vtkResult.storeToDataBase();

	EntityVisVtkScalarVolume topology(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
	topology.setName(solverEntity->getName() + "/Results/3D Results/" + resultName);
	topology.setTreeItemEditable(true);
	topology.setInitiallyHidden(true);
	topology.createProperties();
	topology.setSource(vtkResult.getEntityID(), vtkResult.getEntityStorageVersion());
	topology.setUnit(unit);
	topology.storeToDataBase();

	modelComponent->addNewTopologyEntity(topology.getEntityID(), topology.getEntityStorageVersion(), false);
	modelComponent->addNewDataEntity(vtkResult.getEntityID(), vtkResult.getEntityStorageVersion(), topology.getEntityID());
}

void FDTDSolver::convertAndStoreSingleFrequencyDomainDump(const std::string& absFileName, const std::string& argFileName, const std::string& normFileName, const std::string &fieldType, const std::string& postfix, const std::string &unit, EntityFieldDump* fieldDump)
{
	// Extract result folder name from result file name
	std::string resultName = parseComplexResultFileName(absFileName);
	if (resultName.empty())
	{
		assert(0);
		return;
	}

	// Read scale factor from normalization file
	std::complex<double> normalizationFactor = readFieldDumpNormalization(normFileName);

	// Load the abs file data and store it as a binary data object
	std::vector<char> absFileData = readFile(absFileName);

	int gridNx = 0, gridNy = 0, gridNz = 0;
	getGridDimensions(absFileData, gridNx, gridNy, gridNz);

	EntityBinaryData* vtkAbsData = new EntityBinaryData(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	vtkAbsData->setData(absFileData.data(), absFileData.size());
	vtkAbsData->storeToDataBase();

	ot::UID vtkAbsDataEntityID = vtkAbsData->getEntityID();
	ot::UID vtkAbsDataEntityVersion = vtkAbsData->getEntityStorageVersion();
	absFileData.clear();

	// Load the arg file data and store it as a binary data object
	std::vector<char> argFileData = readFile(argFileName);

	EntityBinaryData* vtkArgData = new EntityBinaryData(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	vtkArgData->setData(argFileData.data(), argFileData.size());
	vtkArgData->storeToDataBase();

	ot::UID vtkArgDataEntityID = vtkArgData->getEntityID();
	ot::UID vtkArgDataEntityVersion = vtkArgData->getEntityStorageVersion();

	argFileData.clear();

	EntityResultVtkComplex* vtkResult = new EntityResultVtkComplex(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	vtkResult->setComplexData(fieldType, EntityResultVtkComplex::VECTOR_COMPLEX_MAG_PHASE, vtkAbsData, vtkArgData);
	vtkResult->setScaleFactor(1.0 / entityUnits->getScaleToSIDimension());
	vtkResult->setNormalizationFactor(normalizationFactor);
	vtkResult->storeToDataBase();

	EntityVisVtkVectorVolumeComplex* visualizationEntity = new EntityVisVtkVectorVolumeComplex(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	visualizationEntity->setName(solverEntity->getName() + "/Results/3D Results/" + resultName + postfix);
	visualizationEntity->setResultType(EntityResultBase::CARTESIAN_NODE);
	visualizationEntity->setTreeItemEditable(true);
	visualizationEntity->setInitiallyHidden(true);
	visualizationEntity->registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify,
		OT_INFO_SERVICE_TYPE_VisualizationService
	);

	visualizationEntity->createProperties();

	fixPlanePLocation(gridNx, gridNy, gridNz, visualizationEntity, fieldDump);

	visualizationEntity->setSource(vtkResult->getEntityID(), vtkResult->getEntityStorageVersion());
	visualizationEntity->setUnit(unit);

	visualizationEntity->storeToDataBase();

	application->getModelComponent()->addNewTopologyEntity(visualizationEntity->getEntityID(), visualizationEntity->getEntityStorageVersion(), false);
	application->getModelComponent()->addNewDataEntity(vtkAbsDataEntityID, vtkAbsDataEntityVersion, vtkResult->getEntityID());
	application->getModelComponent()->addNewDataEntity(vtkArgDataEntityID, vtkArgDataEntityVersion, vtkResult->getEntityID());
	application->getModelComponent()->addNewDataEntity(vtkResult->getEntityID(), vtkResult->getEntityStorageVersion(), visualizationEntity->getEntityID());

	delete visualizationEntity;
	visualizationEntity = nullptr;

	delete vtkResult;
	vtkResult = nullptr;
}

void FDTDSolver::fixPlanePLocation(int gridNx, int gridNy, int gridNz, EntityVis2D3D *visualizationEntity, EntityFieldDump *fieldDump)
{
	if (gridNx != 1 && gridNy != 1 && gridNz != 1) return;

	PlaneProperties properties;
	auto normalProperty = dynamic_cast<EntityPropertiesSelection*>(visualizationEntity->getProperties().getProperty(properties.GetPropertyNameNormal()));
	assert(normalProperty != nullptr);

	EntityPropertiesDouble* centerXProperty = dynamic_cast<EntityPropertiesDouble*>(visualizationEntity->getProperties().getProperty(properties.GetPropertyNameCenterX()));
	EntityPropertiesDouble* centerYProperty = dynamic_cast<EntityPropertiesDouble*>(visualizationEntity->getProperties().getProperty(properties.GetPropertyNameCenterY()));
	EntityPropertiesDouble* centerZProperty = dynamic_cast<EntityPropertiesDouble*>(visualizationEntity->getProperties().getProperty(properties.GetPropertyNameCenterZ()));
	assert(centerXProperty != nullptr && centerYProperty != nullptr && centerZProperty != nullptr);

	EntityPropertiesDouble* xMinProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Xmin", "Range"));
	EntityPropertiesDouble* xMaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Xmax", "Range"));
	EntityPropertiesDouble* yMinProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Ymin", "Range"));
	EntityPropertiesDouble* yMaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Ymax", "Range"));
	EntityPropertiesDouble* zMinProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Zmin", "Range"));
	EntityPropertiesDouble* zMaxProperty = dynamic_cast<EntityPropertiesDouble*>(fieldDump->getProperties().getProperty("Zmax", "Range"));
	assert(xMinProperty != nullptr && xMaxProperty != nullptr && yMinProperty != nullptr && yMaxProperty != nullptr && zMinProperty != nullptr && zMaxProperty != nullptr);

	// We will set a fixed plane in case of a degenerated volume
	if (gridNz == 1)
	{
		normalProperty->setValue("Z");
		normalProperty->setReadOnly(true);

		centerZProperty->setValue(0.5 * (zMinProperty->getValue() + zMinProperty->getValue()));
		centerZProperty->setReadOnly(true);
	}
	else if (gridNy == 1)
	{
		normalProperty->setValue("Y");
		normalProperty->setReadOnly(true);

		centerYProperty->setValue(0.5 * (yMinProperty->getValue() + yMinProperty->getValue()));
		centerYProperty->setReadOnly(true);
	}
	else if (gridNx == 1)
	{
		normalProperty->setValue("X");
		normalProperty->setReadOnly(true);

		centerXProperty->setValue(0.5 * (xMinProperty->getValue() + xMinProperty->getValue()));
		centerXProperty->setReadOnly(true);
	}
}


void FDTDSolver::convertAndStoreSingleTimeDomainDump(std::list<std::string>& resultFileList, const std::string& resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump)
{
	// First, write binary data items for all result data files
	std::list<std::pair<ot::UID, ot::UID>> dataEntityList;
	std::list<double>  dataEntityTimeList;

	double rangeMax = 0.0;
	int gridNx = 0, gridNy = 0, gridNz = 0;

	for (auto resultFile : resultFileList)
	{
		// Determine the time for this result
		double time = 0.0;

		size_t underscore_pos = resultFile.rfind('_');
		if (underscore_pos != std::string::npos)
		{
			size_t dot_pos = resultFile.rfind(".vtr");

			if (dot_pos != std::string::npos && dot_pos > underscore_pos)
			{
				std::string number_str = resultFile.substr(underscore_pos + 1, dot_pos - underscore_pos - 1);
				time = timeStepWidth * std::stoi(number_str) / entityUnits->getScaleToSITime();
			}
		}

		// Read the data
		std::vector<char> resultFileData = readFile(resultFile);

		// Determine the max value
		double dataRangeMax = fabs(extractRangeMax(resultFileData));
		rangeMax = std::max(rangeMax, dataRangeMax);
	
		// Determine the dimensions
		getGridDimensions(resultFileData, gridNx, gridNy, gridNz);

		EntityBinaryData* vtkData = new EntityBinaryData(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
		vtkData->setData(resultFileData.data(), resultFileData.size());
		vtkData->storeToDataBase();

		dataEntityList.push_back(std::pair<ot::UID, ot::UID>(vtkData->getEntityID(), vtkData->getEntityStorageVersion()));
		dataEntityTimeList.push_back(time);

		// Clear the storage (we need to load file by file, since the storage may be too large otherwise
		delete vtkData;
		vtkData = nullptr;
	}

	// Now we create a vtk result entity as a container for the binary data and the topology entity
	EntityResultVtkTime* vtkResult = new EntityResultVtkTime(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	vtkResult->setTimeData(fieldType, dataEntityList, dataEntityTimeList);
	vtkResult->setScaleFactor(1.0 / entityUnits->getScaleToSIDimension());
	vtkResult->storeToDataBase();

	EntityVisVtkVectorVolumeTime* visualizationEntity = new EntityVisVtkVectorVolumeTime(application->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
	visualizationEntity->setName(solverEntity->getName() + "/Results/3D Results/" + resultName + postfix);
	visualizationEntity->setResultType(EntityResultBase::CARTESIAN_NODE);
	visualizationEntity->setTreeItemEditable(true);
	visualizationEntity->setInitiallyHidden(true);
	visualizationEntity->registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection |
		ot::EntityCallbackBase::Callback::DataNotify,
		OT_INFO_SERVICE_TYPE_VisualizationService
	);

	visualizationEntity->createProperties();

	fixPlanePLocation(gridNx, gridNy, gridNz, visualizationEntity, fieldDump);

	visualizationEntity->setSource(vtkResult->getEntityID(), vtkResult->getEntityStorageVersion());
	visualizationEntity->setUnit(unit);
	visualizationEntity->setTimeList(dataEntityTimeList);
	visualizationEntity->setGlobalRange(-rangeMax, rangeMax);

	visualizationEntity->storeToDataBase();

	application->getModelComponent()->addNewTopologyEntity(visualizationEntity->getEntityID(), visualizationEntity->getEntityStorageVersion(), false);

	for (auto dataEntity : dataEntityList)
	{
		application->getModelComponent()->addNewDataEntity(dataEntity.first, dataEntity.second, vtkResult->getEntityID());
	}

	application->getModelComponent()->addNewDataEntity(vtkResult->getEntityID(), vtkResult->getEntityStorageVersion(), visualizationEntity->getEntityID());

	delete visualizationEntity;
	visualizationEntity = nullptr;

	delete vtkResult;
	vtkResult = nullptr;
}

double FDTDSolver::extractRangeMax(const std::vector<char>& data) 
{
	if (data.empty()) {
		return 0.0;
	}

	const char* begin = data.data();
	const char* end = begin + data.size();

	const char key[] = "RangeMax=\"";
	const std::size_t keyLen = sizeof(key) - 1;

	const char* pos = begin;

	while (pos + keyLen < end) {
		const void* found = std::memchr(pos, 'R', static_cast<std::size_t>(end - pos));
		if (!found) {
			return 0.0;
		}

		pos = static_cast<const char*>(found);

		if (pos + keyLen >= end) {
			return 0.0;
		}

		if (std::memcmp(pos, key, keyLen) == 0) {
			const char* valueBegin = pos + keyLen;
			const char* valueEnd = valueBegin;

			while (valueEnd < end && *valueEnd != '"') {
				++valueEnd;
			}

			if (valueEnd == end) {
				return 0.0;
			}

			double value = 0.0;
			auto result = std::from_chars(valueBegin, valueEnd, value);

			if (result.ec != std::errc() || result.ptr != valueEnd) {
				return 0.0;
			}

			return value;
		}

		++pos;
	}

	return 0.0;
}

std::string FDTDSolver::escapeBackslashes(const std::string& input) 
{
	std::string result;
	result.reserve(input.size() * 2);

	for (char c : input) {
		if (c == '\\') {
			result += "\\\\";
		}
		else {
			result += c;
		}
	}

	return result;
}

std::string FDTDSolver::toLower(std::string s) 
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
	return s;
}

std::vector<char> FDTDSolver::readFile(const std::string& filename) 
{
	std::ifstream file(filename, std::ios::binary | std::ios::ate);
	if (!file) return {};

	std::streamsize size = file.tellg();
	file.seekg(0, std::ios::beg);

	std::vector<char> buffer(size+1);

	if (!file.read(buffer.data(), size)) {
		return {};
	}

	buffer[size] = '\0';

	return buffer;
}

std::string FDTDSolver::parseComplexResultFileName(const std::string& input)
{
	// The input name has the format: <name>_f=<frequency>_abs.vtr

	if (entityUnits == nullptr)
	{
		assert(0);
		return std::string();
	}

	double frequency = 0.0;

	const std::string marker1 = "_f=";
	const std::string marker2 = "_abs.vtr";

	std::string lowerCaseInput = toLower(input);
	size_t pos1 = lowerCaseInput.find(marker1);
	size_t pos2 = lowerCaseInput.rfind(marker2);

	if (pos1 == std::string::npos || pos2 == std::string::npos || pos2 <= pos1)
		return std::string();

	// Extract name
	std::string name = input.substr(0, pos1);

	// Extract frequency
	std::string freqStr = input.substr(
		pos1 + marker1.size(),
		pos2 - (pos1 + marker1.size())
	);

	if (!toDouble(freqStr, frequency))
	{
		return std::string();
	}

	// Remove path
	size_t pos = name.rfind('\\');

	if (pos != std::string::npos) 
	{
		name = name.substr(pos + 1);
	}

	// Build new name with scaled frequency
	name = name + "(f=" + doubleToString(frequency / entityUnits->getScaleToSIFrequency()) + ")";

	return name;
}

bool FDTDSolver::toDouble(const std::string& s, double& value) 
{
	auto result = std::from_chars(s.data(), s.data() + s.size(), value);

	return result.ec == std::errc() && result.ptr == s.data() + s.size();
}


std::string FDTDSolver::doubleToString(double value) {
	char buffer[64];

	auto result = std::to_chars(
		buffer, buffer + sizeof(buffer),
		value,
		std::chars_format::general
	);

	if (result.ec != std::errc()) {
		return {};
	}

	return std::string(buffer, result.ptr);
}

std::list<std::map<int, double>> FDTDSolver::parseExcitations(std::string_view input)
{
	std::list<std::map<int, double>> excitations;
	std::size_t pos = 0;

	const auto skipWhitespace = [&]()
		{
			while (pos < input.size() &&
				std::isspace(static_cast<unsigned char>(input[pos])))
			{
				++pos;
			}
		};

	const auto fail = [&](const std::string& message)
		{
			throw std::string("Incorrect excitation port setting; " + message + " at position " + std::to_string(pos));
		};

	skipWhitespace();

	if (pos == input.size())
		fail("Excitation string is empty");

	while (pos < input.size())
	{
		std::map<int, double> excitation;

		while (true)
		{
			skipWhitespace();

			// Parse the port number
			const std::size_t portBegin = pos;

			while (pos < input.size() &&
				std::isdigit(static_cast<unsigned char>(input[pos])))
			{
				++pos;
			}

			if (portBegin == pos)
				fail("Expected a positive port number");

			int portNumber = 0;

			const auto portResult = std::from_chars(
				input.data() + portBegin,
				input.data() + pos,
				portNumber);

			if (portResult.ec != std::errc{} || portNumber < 1)
				fail("Invalid port number");

			skipWhitespace();

			// The default excitation amplitude is 1.0
			double amplitude = 1.0;

			if (pos < input.size() && input[pos] == '(')
			{
				++pos;
				skipWhitespace();

				const std::size_t amplitudeBegin = pos;
				const std::size_t closingBracket = input.find(')', pos);

				if (closingBracket == std::string_view::npos)
					fail("Missing closing bracket");

				std::size_t amplitudeEnd = closingBracket;

				while (amplitudeEnd > amplitudeBegin &&
					std::isspace(static_cast<unsigned char>(
						input[amplitudeEnd - 1])))
				{
					--amplitudeEnd;
				}

				if (amplitudeBegin == amplitudeEnd)
					fail("Excitation amplitude is empty");

				const char* first = input.data() + amplitudeBegin;
				const char* last = input.data() + amplitudeEnd;

				// std::from_chars does not necessarily accept a leading '+'
				if (first != last && *first == '+')
					++first;

				if (first == last)
					fail("Invalid excitation amplitude");

				const auto amplitudeResult = std::from_chars(
					first,
					last,
					amplitude,
					std::chars_format::general);

				if (amplitudeResult.ec != std::errc{} ||
					amplitudeResult.ptr != last)
				{
					fail("Invalid excitation amplitude");
				}

				pos = closingBracket + 1;
			}

			if (!excitation.emplace(portNumber, amplitude).second)
			{
				fail(
					"Port " + std::to_string(portNumber) +
					" occurs more than once in one excitation");
			}

			skipWhitespace();

			if (pos == input.size() || input[pos] == ',')
				break;

			if (input[pos] != '+')
				fail("Expected '+', ',' or end of string");

			++pos;
			skipWhitespace();

			if (pos == input.size() ||
				input[pos] == '+' ||
				input[pos] == ',')
			{
				fail("Expected a port number after '+'");
			}
		}

		excitations.push_back(std::move(excitation));

		if (pos == input.size())
			break;

		// Skip the comma between solver runs
		++pos;
		skipWhitespace();

		if (pos == input.size())
			fail("Trailing comma");
	}

	return excitations;
}

bool FDTDSolver::parsePortNumber(const std::string& name, int& portNumber)
{
	const std::size_t slashPos = name.find_last_of('/');

	const std::string portName =
		slashPos == std::string::npos
		? name
		: name.substr(slashPos + 1);

	if (portName.empty())
		return false;

	const char* begin = portName.data();
	const char* end = begin + portName.size();

	const auto result = std::from_chars(begin, end, portNumber);

	return result.ec == std::errc{} &&
		result.ptr == end &&
		portNumber >= 1;
}

void FDTDSolver::findPortRange(
	double position,
	const std::vector<double>& gridLines,
	const std::string& minBoundary,
	const std::string& maxBoundary,
	double nx,
	double &from,
	double &to)
{
	constexpr std::size_t portIntervals = GeneralPort::probeDistance;
	constexpr std::size_t pmlOffset = GeneralPort::excitationOffset;

	if (gridLines.size() <= portIntervals)
		throw std::string("Not enough grid lines for the port.");

	if (!std::isfinite(position))
		throw std::string("The port position is not finite.");

	if (!std::isfinite(nx) || nx == 0.0)
		throw std::string("The port normal component must not be zero.");

	// Grid lines must be strictly increasing.
	for (std::size_t i = 1; i < gridLines.size(); ++i)
	{
		if (gridLines[i] <= gridLines[i - 1])
		{
			throw std::string("Grid lines must be strictly increasing.");
		}
	}

	if (position < gridLines.front()) position = gridLines.front();
	if (position > gridLines.back()) position = gridLines.back();

	const auto isPML = [](const std::string& boundary)
		{
			return boundary.rfind("PML", 0) == 0;
		};

	// Find the grid line closest to the requested position.
	const auto upper = std::lower_bound(
		gridLines.begin(),
		gridLines.end(),
		position);

	std::size_t fromIndex;

	if (upper == gridLines.begin())
	{
		fromIndex = 0;
	}
	else if (upper == gridLines.end())
	{
		fromIndex = gridLines.size() - 1;
	}
	else
	{
		const std::size_t upperIndex =
			static_cast<std::size_t>(upper - gridLines.begin());

		const std::size_t lowerIndex = upperIndex - 1;

		fromIndex =
			std::abs(gridLines[upperIndex] - position) <
			std::abs(position - gridLines[lowerIndex])
			? upperIndex
			: lowerIndex;
	}

	if (nx > 0.0)
	{
		// The wave propagates from the minimum boundary towards + direction.
		if (isPML(minBoundary))
			fromIndex = std::max(fromIndex, pmlOffset);

		if (fromIndex + portIntervals >= gridLines.size())
		{
			throw std::string("Not enough grid lines behind the port in positive direction.");
		}

		from = gridLines[fromIndex];
		to = gridLines[fromIndex + portIntervals];

		return;
	}

	// The wave propagates from the maximum boundary towards - direction.
	if (isPML(maxBoundary))
	{
		if (gridLines.size() <= pmlOffset)
		{
			throw std::string("Not enough grid lines for the requested PML distance.");
		}

		fromIndex = std::min(
			fromIndex,
			gridLines.size() - 1 - pmlOffset);
	}

	if (fromIndex < portIntervals)
	{
		throw std::string("Not enough grid lines behind the port in negative direction.");
	}

	from = gridLines[fromIndex];
	to = gridLines[fromIndex - portIntervals];
}

// Requires Geometry::Node::getNormal(int).
std::size_t FDTDSolver::moveMergedNodesOutward(
	std::vector<Geometry::Node>& nodes,
	double mergeTolerance,
	double clearance)
{
	if (!std::isfinite(clearance) || clearance <= 0.0)
		throw std::invalid_argument("Invalid PEC clearance");

	mergeCloseNodes(nodes, mergeTolerance);

	using Vector = std::array<double, 3>;

	struct NodeGroup {
		std::vector<std::size_t> indices;
		std::vector<Vector> normals;
	};

	// Coordinates are exactly identical after mergeCloseNodes().
	std::map<Vector, NodeGroup> groups;

	for (std::size_t i = 0; i < nodes.size(); ++i) {
		const Vector position = {
			nodes[i].getCoord(0),
			nodes[i].getCoord(1),
			nodes[i].getCoord(2)
		};

		Vector normal = {
			nodes[i].getNormal(0),
			nodes[i].getNormal(1),
			nodes[i].getNormal(2)
		};

		const double length = std::hypot(
			normal[0], normal[1], normal[2]);

		if (!std::isfinite(length) || length <= 1.0e-15)
			throw std::runtime_error("Invalid node normal");

		for (double& component : normal)
			component /= length;

		NodeGroup& group = groups[position];
		group.indices.push_back(i);

		// Avoid weighting identical face normals multiple times.
		bool alreadyPresent = false;

		for (const Vector& existing : group.normals) {
			const double dot =
				normal[0] * existing[0] +
				normal[1] * existing[1] +
				normal[2] * existing[2];

			if (dot > 1.0 - 1.0e-10) {
				alreadyPresent = true;
				break;
			}
		}

		if (!alreadyPresent)
			group.normals.push_back(normal);
	}

	for (auto& [position, group] : groups) {
		Vector direction = { 0.0, 0.0, 0.0 };

		for (const Vector& normal : group.normals)
			for (int axis = 0; axis < 3; ++axis)
				direction[axis] += normal[axis];

		const double length = std::hypot(
			direction[0], direction[1], direction[2]);

		if (!std::isfinite(length) || length <= 1.0e-12)
			throw std::runtime_error(
				"Cannot determine outward direction");

		for (double& component : direction)
			component /= length;

		// Ensure at least 'clearance' in every incident normal direction.
		double minimumProjection = 1.0;

		for (const Vector& normal : group.normals) {
			const double projection =
				direction[0] * normal[0] +
				direction[1] * normal[1] +
				direction[2] * normal[2];

			minimumProjection =
				std::min(minimumProjection, projection);
		}

		if (minimumProjection <= 1.0e-3)
			throw std::runtime_error(
				"Ambiguous outward direction at mesh node");

		const double displacement =
			clearance / minimumProjection;

		const Vector movedPosition = {
			position[0] + displacement * direction[0],
			position[1] + displacement * direction[1],
			position[2] + displacement * direction[2]
		};

		for (std::size_t index : group.indices) {
			nodes[index].setCoords(
				movedPosition[0],
				movedPosition[1],
				movedPosition[2]);
		}
	}

	return groups.size();
}

// C++17. Include the header defining Geometry::Node BEFORE this header.
// Uses getCoord(int) and setCoords(double, double, double).
// The getters do not need to be const. Normals and UV parameters are preserved.
// Merge connected components of the ORIGINAL point-distance graph:
// each pair at Euclidean distance <= tolerance belongs to the same component.
// All component members receive the original coordinates of its first point.
// Connectivity is transitive: long chains can move a point by more than tolerance.
// No entries are removed or reordered; existing triangle indices remain valid.
// Return the number of non-representative points, including exact duplicates.
// Use on export coordinates before float conversion and STL serialization.
// Afterward check triangles for collapsed edges/zero area and check closure.
std::size_t FDTDSolver::mergeCloseNodes(std::vector<Geometry::Node>& nodes, double tolerance)
{
	if (!std::isfinite(tolerance) || tolerance <= 0.0)
		throw std::invalid_argument("Invalid merge tolerance");

	for (auto& node : nodes)
		for (int axis = 0; axis < 3; ++axis)
			if (!std::isfinite(node.getCoord(axis)))
				throw std::invalid_argument("Non-finite node coordinate");

	const std::size_t count = nodes.size();
	if (count < 2)
		return 0;

	using Cell = std::array<std::int64_t, 3>;
	std::map<Cell, std::vector<std::size_t>> grid;
	std::vector<std::size_t> parent(count);
	std::iota(parent.begin(), parent.end(), std::size_t{ 0 });

	auto findRoot = [&](std::size_t index) {
		while (parent[index] != index) {
			parent[index] = parent[parent[index]];
			index = parent[index];
		}
		return index;
		};

	// Subtract a local origin to avoid large absolute spatial-index coordinates.
	const std::array<long double, 3> origin = {
		nodes[0].getCoord(0), nodes[0].getCoord(1), nodes[0].getCoord(2) };

	for (std::size_t i = 0; i < count; ++i) {
		Cell cell;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			// Cell width 2*tolerance leaves a margin for division rounding.
			const long double scaled =
				((static_cast<long double>(nodes[i].getCoord(static_cast<int>(axis)))
					- origin[axis])
					/ static_cast<long double>(tolerance)) * 0.5L;

			// Also safe when long double has only double precision (MSVC).
			if (!std::isfinite(scaled) || std::abs(scaled) > 1.0e14L)
				throw std::out_of_range("Coordinate span too large for tolerance");
			cell[axis] = static_cast<std::int64_t>(std::floor(scaled));
		}

		// Include neighboring cells, not just points with the same rounded key.
		for (int dx = -1; dx <= 1; ++dx)
			for (int dy = -1; dy <= 1; ++dy)
				for (int dz = -1; dz <= 1; ++dz) {
					const Cell neighbor = { cell[0] + dx, cell[1] + dy, cell[2] + dz };
					const auto bucket = grid.find(neighbor);
					if (bucket == grid.end())
						continue;

					for (std::size_t j : bucket->second) {
						std::size_t a = findRoot(i);
						std::size_t b = findRoot(j);
						if (a == b)
							continue;

						const double distance = std::hypot(
							nodes[i].getCoord(0) - nodes[j].getCoord(0),
							nodes[i].getCoord(1) - nodes[j].getCoord(1),
							nodes[i].getCoord(2) - nodes[j].getCoord(2));

						if (distance <= tolerance) {
							if (a > b)
								std::swap(a, b);
							parent[b] = a; // Keep the first point as representative.
						}
					}
				}
		grid[cell].push_back(i);
	}

	// Only now modify coordinates: all searches above used original positions.
	std::size_t merged = 0;
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t representative = findRoot(i);
		if (i == representative)
			continue;
		nodes[i].setCoords(nodes[representative].getCoord(0),
			nodes[representative].getCoord(1),
			nodes[representative].getCoord(2));
		++merged;
	}
	return merged;
}

bool FDTDSolver::getGridDimensions(const std::vector<char>& data, int& nx, int& ny, int& nz)
{
	if (data.empty())
	{
		return false;
	}

	const std::string_view xml(data.data(), data.size());

	const auto tagBegin = xml.find("<RectilinearGrid");
	if (tagBegin == std::string_view::npos)
	{
		return false;
	}

	const auto tagEnd = xml.find('>', tagBegin);
	const auto attribute = xml.find("WholeExtent", tagBegin);

	if (tagEnd == std::string_view::npos ||
		attribute == std::string_view::npos ||
		attribute > tagEnd)
	{
		return false;
	}

	const auto quoteBegin = xml.find('"', attribute);
	const auto quoteEnd = quoteBegin != std::string_view::npos
		? xml.find('"', quoteBegin + 1)
		: std::string_view::npos;

	if (quoteBegin == std::string_view::npos ||
		quoteEnd == std::string_view::npos ||
		quoteEnd > tagEnd)
	{
		return false;
	}

	std::istringstream stream{
		std::string(xml.substr(
			quoteBegin + 1,
			quoteEnd - quoteBegin - 1))
	};

	std::array<int, 6> extent;

	for (int& value : extent)
	{
		if (!(stream >> value))
		{
			return false;
		}
	}

	if (extent[1] < extent[0] ||
		extent[3] < extent[2] ||
		extent[5] < extent[4])
	{
		return false;
	}

	// Assign output values only after successful validation
	nx = extent[1] - extent[0] + 1;
	ny = extent[3] - extent[2] + 1;
	nz = extent[5] - extent[4] + 1;

	return true;
}

double FDTDSolver::snapToMeshLine(double coordinate, const std::vector<double>& meshLines)
{
	if (meshLines.empty())
		throw std::invalid_argument("Mesh line vector is empty");

	auto upper = std::lower_bound(
		meshLines.begin(),
		meshLines.end(),
		coordinate);

	if (upper == meshLines.begin())
		return *upper;

	if (upper == meshLines.end())
		return meshLines.back();

	const auto lower = std::prev(upper);

	// Prefer the lower mesh line if both distances are equal.
	return coordinate - *lower <= *upper - coordinate
		? *lower
		: *upper;
}

std::complex<double> FDTDSolver::readFieldDumpNormalization(const std::string& normFileName)
{
	std::ifstream file(normFileName);

	if (!file.is_open())
	{
		throw std::runtime_error(
			"Cannot open normalization file: " + normFileName);
	}

	// Use a decimal point independently of the system locale.
	file.imbue(std::locale::classic());

	double magnitude = 0.0;
	double phase = 0.0;

	if (!(file >> magnitude >> phase))
	{
		throw std::runtime_error(
			"Invalid normalization file format: " + normFileName);
	}

	if (!std::isfinite(magnitude) ||
		!std::isfinite(phase) ||
		magnitude < 0.0)
	{
		throw std::runtime_error(
			"Invalid normalization values: " + normFileName);
	}

	return std::polar(magnitude, phase);
}
