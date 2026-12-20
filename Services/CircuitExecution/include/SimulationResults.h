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
#include <complex>
#include <vector>
#include <map>
#include <string>

// Qt Header
#include "QtCore/qobject.h"

struct ResultVector {
    bool isComplex = false;
    std::vector<double> realValues;
    std::vector<std::complex<double>> complexValues;

    size_t size() const { return isComplex ? complexValues.size() : realValues.size(); }
    bool empty() const { return isComplex ? complexValues.empty() : realValues.empty(); }
    void clear() {
        realValues.clear();
        realValues.shrink_to_fit();
        complexValues.clear();
        complexValues.shrink_to_fit();
    }
};

class SimulationResults: public QObject {
    Q_OBJECT
public:

    static SimulationResults* getInstance();
    void addToResultMap(const std::string& key, double value);
    void addToResultMap(const std::string& key, std::complex<double> value);
    std::map<std::string, ResultVector>& getResultMap() { return resultMap; }

    //Setter
    void setVecAmount(int amount) {
        this->vecAmount = amount;
    }

    //Getter
    int getVecAmount() {
        return this->vecAmount;
    }

	std::vector<ResultVector*>& getVectorTargets() { return m_vectorTargets; }

    void triggerCallback(std::string messageType, std::string message);

Q_SIGNALS:
    void callback(std::string messageType, std::string message);

private:

    SimulationResults() { this->vecAmount = 0; }
    static SimulationResults* instance;
    std::map<std::string, ResultVector> resultMap;
    int vecAmount;
	std::vector<ResultVector*> m_vectorTargets;
   
};