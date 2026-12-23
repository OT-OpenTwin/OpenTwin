// @otlicense
// File: FDTDSolver.h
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

#pragma once

#include <string>
#include <vector>
#include <list>
#include <map>
#include <set>
#include <complex>
#include <memory>

#include "PortModeFields.h"
class Application;

class EntityBase;
class EntityMeshCartesian;
class EntityMeshCartesianData;
class EntityUnits;
class ResultManager;
class EntityModalPort;
class EntityLumpedFDTDPort;
class EntityFieldDump;
class EntityFarfieldDump;
class EntityVis2D3D;

class FDTDSolver
{
public:
	FDTDSolver(Application *_application, EntityBase* _solverEntity, EntityMeshCartesian* _meshEntity, const std::string &_openEMSPath, const std::string& _tempDirPath);
	virtual ~FDTDSolver();

	std::string generateRunCommand();
	static GeneralPort::Section extractPortSection(EntityBase& solver, EntityMeshCartesian& mesh, EntityModalPort& port, bool forFDTD);
	void convertAndStoreResults(const std::string &logFileText);
	double getEnergyStopLevel() const { return energyStopLevel; };

	// Python script generation independent of the model service.
	static void addPreparationData(std::stringstream& runCommand, const std::string& openEMSPath, const std::string& tempDirPath);
	static void addSolverRun(std::stringstream& runCommand, const std::list<std::map<int, double>>& excitationList,
		const OpenEMSMeshFill::Extension& portExtension, bool debugFlag);
	static void addSparameterPostprocessing(std::stringstream& runCommand);

private:
	void checkCartesianMesh(std::stringstream& runCommand);
	void addSolverSetup(std::stringstream& runCommand);
	void addMesh(std::stringstream& runCommand);
	void addPostprocessing(std::stringstream& runCommand);
	void addFarfieldPostprocessing(std::stringstream& runCommand);
	void addUnits(std::stringstream& runCommand);
	void addPorts(std::stringstream& runCommand);
	void addWaveguidePorts(std::stringstream& runCommand);
	void addLumpedPorts(std::stringstream& runCommand);
	void addFieldDumps(std::stringstream& runCommand);
	void addFarfieldDumps(std::stringstream& runCommand);
	static std::string escapeBackslashes(const std::string& input);
	void convertAndStoreFrequencyDomainDump(const std::string& resultFolder, const std::string& resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump);
	void convertAndStoreTimeDomainDump(const std::string& resultFolder, const std::string& resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump);
	void convertAndStoreScalarFrequencyDomainDump(const std::string& fileName, const std::string& resultName, const std::string& fieldType, const std::string& unit, double frequency);
	void convertAndStoreSingleFrequencyDomainDump(const std::string& absFileName, const std::string& argFileName, const std::string& normFileName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump);
	void convertAndStoreSingleTimeDomainDump(std::list<std::string>& resultFileList, const std::string& resultName, const std::string& fieldType, const std::string& postfix, const std::string& unit, EntityFieldDump* fieldDump);
	std::string toLower(std::string s);
	std::vector<char> readFile(const std::string& filename);
	std::string parseComplexResultFileName(const std::string& input);
	bool toDouble(const std::string& s, double& value);
	std::string doubleToString(double value);
	double extractRangeMax(const std::vector<char>& data);
	void convert1DTimeSignal(const std::string& resultName, const std::string& fileName, const std::string& quantityName, ResultManager& result1D, int readDataColumnOnly = -1);
	void convert1DFrequencySpectrum(const std::string& resultName, const std::string& fileName, const std::string& quantityName, ResultManager& result1D);
	double readTimeStepWidthFromLogText(const std::string& logFileText);
	std::unique_ptr<EntityMeshCartesianData> readMeshLineInformation();
	void addMeshFill(EntityMeshCartesianData& meshData, std::stringstream& runCommand);
	void writeLinesArray(const std::string& direction, const std::vector<double>& linesArray, std::stringstream& runCommand);
	void readExcitation();
	void readFieldDumps();
	void readFarfieldDumps();
	std::list<std::map<int, double>> parseExcitations(std::string_view input);
	void readPorts();
	bool parsePortNumber(const std::string& name, int& portNumber);
	void convertAndStoreSParameters(ResultManager& result1D);
	void convertAndStorePortImpedances(ResultManager& result1D);
	void convertAndStoreFarfields(const std::string &resultFolderName, const std::string &excitationString, ResultManager &result1D);
	void convertAndStoreFieldDumps(const std::string& resultFolderName, const std::string& excitationString);
	bool getFieldDumpTypeAndMode(EntityFieldDump* fieldDump, int& dumpType, int& dumpMode);
	bool getFieldTypeAndUnit(EntityFieldDump* fieldDump, std::string &fieldType, std::string &unit);
	std::string getFrequencyString(EntityBase* fieldDump);
	std::list<std::string> getFrequencyList(EntityBase* fieldDump);
	std::string getSubsamplingString(EntityFieldDump* fieldDump);
	std::string getResolutionString(EntityFieldDump* fieldDump);
	std::string getFieldDumpName(EntityFieldDump* fieldDump);
	std::string getStartStopString(EntityFieldDump* fieldDump, int dumpMode);
	std::string getThetaAngles(EntityFarfieldDump* farfieldDump);
	std::string getPhiAngles(EntityFarfieldDump* farfieldDump);
	void addFrequencies(EntityFarfieldDump* fieldDump, std::set<double>& farfieldFrequencyList);
	bool isFrequencyDump(EntityFieldDump* fieldDump);
	bool getGridDimensions(const std::vector<char>& data, int& nx, int& ny, int& nz);
	void fixPlanePLocation(int gridNx, int gridNy, int gridNz, EntityVis2D3D* visualizationEntity, EntityFieldDump* fieldDump);
	static double snapToMeshLine(double coordinate, const std::vector<double>& meshLines);
	std::size_t removeNearlyEqualFrequencies(std::set<double>& frequencies, double relativeTolerance = 1e-3, double absoluteTolerance = 0.0);
	void determineStructureDimensions(double& structureCx, double& structureCy, double& structureCz, double& structureD);
	std::complex<double> readFieldDumpNormalization(const std::string& normFileName);

	Application* application;
	EntityBase *solverEntity;
	EntityMeshCartesian *meshEntity;
	std::string openEMSPath;
	std::string tempDirPath;
	double timeStepWidth = 0.0;
	double minimumMeshStepWidth = 0.0;
	int maximumObjectPriority = 0;

	std::vector<double> xLines, yLines, zLines;
	OpenEMSMeshFill::Extension portExtension;
	std::map<int, GeneralPort::Section> portSections;
	std::map<int, std::vector<GeneralPort::ResultField>> portModeFields;
	void storePortModeResults();
	std::list<std::map<int, double>> excitationList;
	std::list<EntityModalPort*> waveguidePortList;
	std::list<EntityLumpedFDTDPort*> lumpedPortList;
	std::list<EntityFieldDump*> fieldDumpList;
	std::list<EntityFarfieldDump*> farfieldDumpList;
	std::set<int> portList;
	std::map<std::string, std::list<std::string>> farfieldDumpFrequencies;

	std::string xminBoundary;
	std::string xmaxBoundary;
	std::string yminBoundary;
	std::string ymaxBoundary;
	std::string zminBoundary;
	std::string zmaxBoundary;

	EntityUnits* entityUnits;

	double energyStopLevel = 0.0;
};
