// @otlicense
// File: SimulationResults.h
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
// C++ Header
#include <vector>
#include <map>
#include <string>


// Service Header
#include "ConnectionManager.h"



class SimulationResults: public QObject {
    Q_OBJECT
public:

    static SimulationResults* getInstance();
    void addToResultMap(const std::string& key, double value);
    std::map<std::string, std::vector<double>>& getResultMap() { return resultMap; }

    //Setter
    void setVecAmount(int amount) {
        this->vecAmount = amount;
    }

    //Getter
    int getVecAmount() {
        return this->vecAmount;
    }

	std::vector<std::vector<double>*>&  getVectorTargets() { return m_vectorTargets;}

    void triggerCallback(std::string messageType, std::string message);

Q_SIGNALS:
    void callback(std::string messageType, std::string message);

private:

    SimulationResults() { this->vecAmount = 0; }
    static SimulationResults* instance;
    std::map<std::string, std::vector<double>> resultMap;
    int vecAmount;
	std::vector<std::vector<double> *> m_vectorTargets;
   
};