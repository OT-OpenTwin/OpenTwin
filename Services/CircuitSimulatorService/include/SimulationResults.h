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
//Service Header
#include "BlockEntityHandler.h"


//Qt Header
#include "QtCore/qjsonarray.h"
#include "QtCore/qjsondocument.h"
#include "QtCore/qjsonobject.h"

//Open Twin Header
#include "OTServiceFoundation/BusinessLogicHandler.h"
#include "OTModelEntities/EntityResultText.h"
//C++ Header
#include <complex>
#include <vector>
#include <map>
#include <string>
#include <mutex>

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

class SimulationResults : public BusinessLogicHandler
{

public:
    
    static SimulationResults* getInstance();
    void addToResultMap(const std::string& key, double value);
    void addToResultMap(const std::string& key, std::complex<double> value);
    std::map<std::string, ResultVector>& getResultMap() { return resultMap; }

    void parseResults(const QJsonValue& _result);
    void addResults(const QJsonValue& _result);
    void setSolverInformation(std::string solverName, std::string simulationType, std::string circuitName, bool outputTimesteps = false);

    //Message handling
    void displayMessage(std::string _message);
    void displayError(std::string _message);
    void handleResults(const QJsonValue& _result);
    void handleUnknownMessageType(std::string _message);
    void storeLogDataInResultText();

    //Netlist
    void setNetlist(const std::string& _netlist);

    //Time Handling
    void handleCircuitExecutionTiming(const QDateTime& _timePoint, std::string timeType);

    //Setter
    void setVecAmount(int amount)
    {
        this->vecAmount = amount;
    }

    //Getter
    int getVecAmount()
    {
        return this->vecAmount;
    }

    void clearUp();
private:

    SimulationResults() { this->vecAmount = 0; }
    static SimulationResults* instance;
    std::map<std::string, ResultVector> resultMap;
    int vecAmount;
    BlockEntityHandler m_blockEntityHandler;
    std::string solverName;
    std::string simulationType;
    std::string circuitName;
    bool m_outputTimesteps = false;
    std::mutex m_mutex;
    std::string logData;
    std::string m_netlistData;

    std::vector<int> findPercentage(const std::string& input);
	int m_lastProgress = -1;
};


