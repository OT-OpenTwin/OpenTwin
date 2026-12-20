// @otlicense
// File: SimulationResults.cpp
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

#include "SimulationResults.h"
// Open Twin Header
#include "OTModelAPI/ModelServiceAPI.h"

// C++ Header
#include <regex>
#include <cstring>

SimulationResults* SimulationResults::instance = nullptr;

SimulationResults* SimulationResults::getInstance()
{
    
    if (!instance) {
        instance = new SimulationResults();
    }
    return instance;
    
}

void SimulationResults::addToResultMap(const std::string& key, double value)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    resultMap[key].realValues.push_back(value);
}

void SimulationResults::addToResultMap(const std::string& key, std::complex<double> value)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& vec = resultMap[key];
    vec.isComplex = true;
    vec.complexValues.push_back(value);
}

void SimulationResults::parseResults(const QJsonValue& _result) {
    static_assert(sizeof(std::complex<double>) == 2 * sizeof(double), "std::complex<double> must match double[2] layout");

    QJsonArray resultsArray = _result.toArray();

    for (const QJsonValue& value : resultsArray) {
        if (value.isObject())
        {
            QJsonObject obj = value.toObject();
            QString key = obj["key"].toString();
            const bool isComplex = obj["is_complex"].toBool(false);

            ResultVector resultVector;
            resultVector.isComplex = isComplex;

            if (obj.contains("values_b64"))
            {
                QByteArray decoded = QByteArray::fromBase64(obj["values_b64"].toString().toUtf8());
                if (isComplex)
                {
                    const size_t count = static_cast<size_t>(decoded.size() / sizeof(std::complex<double>));
                    resultVector.complexValues.resize(count);
                    if (count > 0) {
                        std::memcpy(resultVector.complexValues.data(), decoded.constData(), count * sizeof(std::complex<double>));
                    }
                }
                else
                {
                    const size_t count = static_cast<size_t>(decoded.size() / sizeof(double));
                    resultVector.realValues.resize(count);
                    if (count > 0) {
                        std::memcpy(resultVector.realValues.data(), decoded.constData(), count * sizeof(double));
                    }
                }
            }
            else
            {
                QJsonArray valuesArray = obj["values"].toArray();
                if (isComplex)
                {
                    resultVector.complexValues.reserve(static_cast<size_t>(valuesArray.size()));
                    for (const QJsonValue& val : valuesArray) {
                        if (val.isArray()) {
                            QJsonArray pair = val.toArray();
                            const double realPart = pair.size() > 0 ? pair[0].toDouble() : 0.0;
                            const double imagPart = pair.size() > 1 ? pair[1].toDouble() : 0.0;
                            resultVector.complexValues.emplace_back(realPart, imagPart);
                        }
                        else if (val.isObject()) {
                            QJsonObject pairObj = val.toObject();
                            const double realPart = pairObj["real"].toDouble();
                            const double imagPart = pairObj["imag"].toDouble();
                            resultVector.complexValues.emplace_back(realPart, imagPart);
                        }
                        else {
                            resultVector.complexValues.emplace_back(val.toDouble(), 0.0);
                        }
                    }
                }
                else
                {
                    resultVector.realValues.reserve(static_cast<size_t>(valuesArray.size()));
                    for (const QJsonValue& val : valuesArray) {
                        resultVector.realValues.push_back(val.toDouble());
                    }
                }
            }

            resultMap[key.toStdString()] = std::move(resultVector);
        }
    }
}

void SimulationResults::addResults(const QJsonValue& _result) {

    parseResults(_result);

    m_blockEntityHandler.setModelComponent(this->getInstance()->_modelComponent);
    m_blockEntityHandler.setUIComponent(this->getInstance()->_uiComponent);
    m_blockEntityHandler.createResultCurves(solverName, simulationType, circuitName, m_outputTimesteps);
    this->resultMap.clear();
}

void SimulationResults::setSolverInformation(std::string _solverName, std::string _simulationType, std::string _circuitName, bool _outputTimesteps) {
    std::lock_guard<std::mutex> lock(m_mutex);


    this->solverName = _solverName;
    this->simulationType = _simulationType;
    this->circuitName = _circuitName;
    this->m_outputTimesteps = _outputTimesteps;
	this->m_lastProgress = -1;
}

void SimulationResults::displayMessage(std::string _message) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<int> percentages = findPercentage(_message);

    if (!percentages.empty()) {
        for (int value : percentages) {
			if (value != m_lastProgress)
			{
				m_lastProgress = value;
				_uiComponent->setProgress(value);
			}
        }
    }
    else {
        this->logData.append(_message + "\n");
        this->getInstance()->_uiComponent->displayMessage(_message);
        
    }
 
    
}

void SimulationResults::displayError(std::string _message) {
    std::lock_guard<std::mutex> lock(m_mutex);
    ot::StyledTextBuilder errorMessage;
    errorMessage << "[" << ot::StyledText::Bold << ot::StyledText::Error << "Error" << ot::StyledText::ClearStyle << "] " << _message;
    this->logData.append(_message + "\n");
    this->getInstance()->_uiComponent->displayStyledMessage(errorMessage);
    
}

void SimulationResults::handleResults(const QJsonValue& _result) {
    std::lock_guard<std::mutex> lock(m_mutex);

    addResults(_result);
    OT_LOG_D("Added Results to Curves");
    
}

void SimulationResults::handleUnknownMessageType(std::string _message) {
    std::lock_guard<std::mutex> lock(m_mutex);
    this->getInstance()->_uiComponent->displayErrorPrompt("Unknown Message Type: " + _message);
}

void SimulationResults::storeLogDataInResultText() {
    std::lock_guard<std::mutex> lock(m_mutex);

    std::list<ot::UID> topologyEntityIDList;
    std::list<ot::UID> topologyEntityVersionList;
    std::list<bool> topologyEntityForceVisibleList;
    std::list<ot::UID> dataEntityIDList;
    std::list<ot::UID> dataEntityVersionList;
    std::list<ot::UID> dataEntityParentList;

    // Store log output
    EntityResultText* output = _modelComponent->addResultTextEntity(solverName + "/Output", logData);

    topologyEntityIDList.push_back(output->getEntityID());
    topologyEntityVersionList.push_back(output->getEntityStorageVersion());
    topologyEntityForceVisibleList.push_back(false);

    dataEntityIDList.push_back(output->getTextDataStorageId());
    dataEntityVersionList.push_back(output->getTextDataStorageVersion());
    dataEntityParentList.push_back(output->getEntityID());

    // Store netlist (generated before simulation, persisted alongside results)
    if (!m_netlistData.empty())
    {
        EntityResultText* netlistEntity = _modelComponent->addResultTextEntity(solverName + "/Netlist", m_netlistData);

        topologyEntityIDList.push_back(netlistEntity->getEntityID());
        topologyEntityVersionList.push_back(netlistEntity->getEntityStorageVersion());
        topologyEntityForceVisibleList.push_back(false);

        dataEntityIDList.push_back(netlistEntity->getTextDataStorageId());
        dataEntityVersionList.push_back(netlistEntity->getTextDataStorageVersion());
        dataEntityParentList.push_back(netlistEntity->getEntityID());
    }

    ot::ModelServiceAPI::addEntitiesToModel(topologyEntityIDList, topologyEntityVersionList, topologyEntityForceVisibleList, dataEntityIDList, dataEntityVersionList, dataEntityParentList, "added Circuit Simulation results");
}

void SimulationResults::handleCircuitExecutionTiming(const QDateTime& _timePoint, std::string timeType) {
    std::lock_guard<std::mutex> lock(m_mutex);
    ot::StyledTextBuilder timeMessage;

    if(timeType == "startingInitTime") {
        
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Starting Initialization Time of CircuitExecution: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();  
    } else if (timeType == "startingNetlistTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Starting Netlist Generation Time: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    } else if (timeType == "finishedNetlistTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Finished Netlist Generation Time: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    } else if (timeType == "finishedInitTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Finished Initialization Time of CircuitExecution: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else if (timeType == "startingNgSpiceTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Starting NGSpice Simulation Time: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else if (timeType == "finishedNgSpiceTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Finished NGSpice Simulation Time: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else if (timeType == "finishedCircuitExecutionTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Finished Time of CircuitExecution: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else if (timeType == "startingResultCreationTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Starting Creation Time of Result Curves: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else if (timeType == "finishedResultCreationTime") {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Finished Creation Time of Result Curves: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    else {
        timeMessage << "[" << ot::StyledText::Bold << ot::StyledText::Highlight << "Unidentified Time: " << ot::StyledText::ClearStyle
            << _timePoint.toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString();
    }
    

    this->getInstance()->_uiComponent->displayStyledMessage(timeMessage);
}

void SimulationResults::clearUp() {
    this->logData.clear();
    this->resultMap.clear();
    this->m_netlistData.clear();
}

void SimulationResults::setNetlist(const std::string& _netlist) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_netlistData = _netlist;
}

std::vector<int> SimulationResults::findPercentage(const std::string& input) {
    
    std::vector<int> values;
	static const std::regex prozentRegex(R"((\d+(\.\d+)?)%)", std::regex_constants::optimize); 
    std::smatch match;

    auto start = input.cbegin();
    while (std::regex_search(start, input.cend(), match, prozentRegex)) {
        int wert = static_cast<int>(std::stod(match[1]));
        values.push_back(wert);
        start = match.suffix().first; // next search area
    }

    return values;
}


