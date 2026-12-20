// @otlicense
// File: NGSpice.cpp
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

//Service Header
#include "NGSpice.h"
#include "SimulationResults.h"
#include "ConnectionManager.h"
#include "Application.h"

// C++ Header
#include <thread>


void NGSpice::runNGSpice(std::list<std::string> _netlist) {
	std::thread workerThread(&NGSpice::init, _netlist);
	workerThread.detach();
}


// Callback Functions for NGSpice
int NGSpice::MySendCharFunction(char* output, int ident, void* userData) {

	std::string callback = std::string(output);

	if (callback.rfind("stdout",0) == 0) {
		
		const std::string stdoutPrefix = "stdout";
		callback.erase(0, stdoutPrefix.size());

		if(callback.find("Simulation Completed!") != std::string::npos)
		{
			//The results are being pushed in the callbacks to SimulationResults map
			//Application::getInstance()->getConnectionManager()->sendBackResults(SimulationResults::getInstance()->getResultMap());
			/*OT_LOG_W("Sended Back INIT Results and Thread is ended");*/

		}
		SimulationResults::getInstance()->triggerCallback("Message", callback);
	}
	else if (callback.rfind("stderr",0) == 0) {
		
		const std::string sterrPrefix = "stderr";
		callback.erase(0, sterrPrefix.size());

		// Ignore the benign standalone-DLL startup warning when no external spinit file is deployed
		if (callback.find("can't find the initialization file spinit") != std::string::npos) {
			OT_LOG_D(std::string(output));
			return 0;
		}

		SimulationResults::getInstance()->triggerCallback("Error", callback);
	}
	
#ifdef _DEBUG
	OT_LOG_D(std::string(output));
#endif // !_DEBUG

	
	
	return 0;
}

int NGSpice::MySendStat(char* outputReturn, int ident, void* userData) {
	
	SimulationResults::getInstance()->triggerCallback("Message", std::string(outputReturn));
#ifdef _DEBUG
	OT_LOG_D(std::string(outputReturn));
#endif // !_DEBUG


	return 0;
}

int NGSpice::MyControlledExit(int exitstatus, bool immediate, bool quitexit, int ident, void* userdata) {
	
	if (immediate || (exitstatus >= 1 && !quitexit)) {
		SimulationResults::getInstance()->triggerCallback("UnrecoverableError", "NGSpice fatal error, check Circuit and try again");
		
	}
	else if (quitexit && immediate) {
		SimulationResults::getInstance()->triggerCallback("UnrecoverableError", "NGSpice fata error, check Circuit and try again");
	}
	else if (exitstatus == 1 && !immediate && quitexit) {
		SimulationResults::getInstance()->triggerCallback("Message", "Simulation ended normally without error");
	}
	else {
		SimulationResults::getInstance()->triggerCallback("UnrecoverableError", "Unexpected exit condition, restarting ngspice");
	}

	OT_LOG_E(std::to_string(immediate));
	OT_LOG_E(std::to_string(quitexit));
	OT_LOG_E(std::to_string(exitstatus));

	SimulationResults::getInstance()->getResultMap().clear();
	SimulationResults::getInstance()->getVectorTargets().clear();
	return 0;
}



int NGSpice::MySendDataFunction(pvecvaluesall vectorsAll, int numStructs, int idNumNGSpiceSharedLib, void* userData) {


	auto &vectorTargets = SimulationResults::getInstance()->getVectorTargets();
	const size_t targetCount = vectorTargets.size();

	for (int i = 0; i < vectorsAll->veccount; ++i) {
		if (static_cast<size_t>(i) >= targetCount)
		{
			break;
		}
		ResultVector* targetVector = vectorTargets[static_cast<size_t>(i)];
		if (targetVector == nullptr)
		{
			continue;
		}

		// Guard against duplicate callbacks for the same vector index (e.g. skipped internal steps with .options interp)
		if (vectorsAll->vecindex >= 0 && static_cast<size_t>(vectorsAll->vecindex) < targetVector->size())
		{
			continue;
		}

		if (vectorsAll->vecsa[i]->is_complex) {
			if (!targetVector->isComplex) {
				targetVector->complexValues.reserve(targetVector->realValues.size() + 1);
				for (double realVal : targetVector->realValues) {
					targetVector->complexValues.emplace_back(realVal, 0.0);
				}
				targetVector->realValues.clear();
				targetVector->realValues.shrink_to_fit();
				targetVector->isComplex = true;
			}
			targetVector->complexValues.emplace_back(vectorsAll->vecsa[i]->creal, vectorsAll->vecsa[i]->cimag);
		}
		else {
			if (targetVector->isComplex) {
				targetVector->complexValues.emplace_back(vectorsAll->vecsa[i]->creal, 0.0);
			}
			else {
				targetVector->realValues.push_back(vectorsAll->vecsa[i]->creal);
			}
		}
	}
	return 0;
}

int NGSpice::MySendInitDataFunction(pvecinfoall vectorInfoAll, int idNumNGSpiceSharedLib, void* userData) {

	auto* simResults = SimulationResults::getInstance();
	auto& resultMap = simResults->getResultMap();
	auto& vectorTargets = simResults->getVectorTargets();

	resultMap.clear();
	vectorTargets.clear();
	vectorTargets.resize(static_cast<size_t>(vectorInfoAll->veccount), nullptr);
	simResults->setVecAmount(vectorInfoAll->veccount);


	for (int i = 0; i < vectorInfoAll->veccount; i++) {
		std::string name = vectorInfoAll->vecs[i]->vecname;
		if (name != "voltagemeterconnection")
		{
			ResultVector resultVector;
			resultVector.isComplex = !vectorInfoAll->vecs[i]->is_real;
			if (resultVector.isComplex)
			{
				resultVector.complexValues.reserve(4096);
			}
			else
			{
				resultVector.realValues.reserve(4096);
			}
			auto [it, inserted] = resultMap.insert_or_assign(name, std::move(resultVector));
			vectorTargets[static_cast<size_t>(i)] = &(it->second);
		}
	}
	return 0;
}



void NGSpice::init(std::list<std::string> _netlist) {

	//Initialize Callbacks of NGSpice
	initializeCallbacks();

	//Intialize NGSpice
	intializeNGSpice();

	
	//Executing run from NGSpice
	SimulationResults::getInstance()->triggerCallback("Timing", "startingNgSpiceTime");
	runSimulation(_netlist);
	SimulationResults::getInstance()->triggerCallback("Timing", "finishedNgSpiceTime");

	auto& results = SimulationResults::getInstance()->getResultMap();
	if (!results.empty()) {
		Application::getInstance()->getConnectionManager()->sendBackResults(results);
	}
	else {
		OT_LOG_E("No results after simulation, skipping sendBackResults");
		// Send error to SimulatorService synchronously before shutting down
		SimulationResults::getInstance()->triggerCallback("Error", "No results produced by simulation - check circuit and solver configuration");
		// sendBackResults handles disconnect + process exit for empty results
		Application::getInstance()->getConnectionManager()->sendBackResults(results);
	}
}

void NGSpice::runSimulation(std::list<std::string>& _netlist) {
	for (const std::string& command : _netlist) {
		ngSpice_Command(const_cast<char*>(command.c_str()));
	}
}

void NGSpice::initializeCallbacks() {
	SendChar* printfcn = MySendCharFunction;
	SendStat* statfcn = MySendStat;
	ControlledExit* ngexit = MyControlledExit;
	SendData* datfcn = MySendDataFunction;
	SendInitData* initData = MySendInitDataFunction;
}

void NGSpice::intializeNGSpice() {
	int status =ngSpice_Init(MySendCharFunction, MySendStat, MyControlledExit, MySendDataFunction, MySendInitDataFunction, nullptr, nullptr);
	if (status == 0) {
		OT_LOG_D("Worked");
	}
	else if (status == 1) {
		OT_LOG_E("Something went wrong");
	}
}
