// @otlicense
// File: SolverThermalStationary.h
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

#include "SolverBase.h"

class SolverThermalStationary : public SolverBase {
public:
	void writeInputFile(std::ofstream& controlFile, Application* app) override;
	std::string runSolver(const std::string& tempDirPath, ot::components::UiComponent* uiComponent) override;
	void convertResults(const std::string& tempDirPath, Application* app, EntityBase* solverEntity) override;

private:
	std::string temperatureUnit;
	std::map<size_t, std::string> fixedTemperatureBodies;
};
