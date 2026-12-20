// @otlicense
// File: ConnectionManager.cpp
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

// Service Header
#include "ConnectionManager.h"
#include "NGSpice.h"
#include "SimulationResults.h"

// Qt Header
#include "QtCore/qjsondocument.h"
#include "QtCore/qjsonobject.h"
#include "QtCore/qjsonarray.h"
#include "QtCore/qtimer.h"

QString ConnectionManager::toString(RequestType _type) {

    switch (_type) {
    case ConnectionManager::SendResults: return "SendResults";
    case ConnectionManager::Message: return "Message";
    case ConnectionManager::Error: return "Error";

    default:
        OT_LOG_E("Unknown request type (" + std::to_string((int)_type) + ")");
        return "";
    }
}

ConnectionManager::ConnectionManager(QObject* parent) :QObject(parent) {

    m_socket = new QLocalSocket(this);
    healthCheckTimer = nullptr;
    SimulationResults* simulationResults = SimulationResults::getInstance();

    QObject::connect(m_socket, &QLocalSocket::connected, this, &ConnectionManager::handleConnected);
	QObject::connect(m_socket, &QLocalSocket::readyRead, this, &ConnectionManager::receiveResponse);
    QObject::connect(m_socket, &QLocalSocket::errorOccurred, this, &ConnectionManager::handleError);
    QObject::connect(m_socket, &QLocalSocket::disconnected, this, &ConnectionManager::handleDisconnected);
    QObject::connect(simulationResults, &SimulationResults::callback, this, &ConnectionManager::sendMessage);

    waitForHealthcheck = false;

}

ConnectionManager::~ConnectionManager() {
    if (healthCheckTimer != nullptr) {
        healthCheckTimer->stop();
        delete healthCheckTimer;
        healthCheckTimer = nullptr;
    }
    

    delete m_socket;
    m_socket = nullptr;
}


void ConnectionManager::connectToCircuitSimulatorService(const QString& serverName) {

    /*OT_LOG_D("Connecting to Server:" + serverName.toStdString());*/
    m_socket->connectToServer(serverName);
    if (!m_socket->waitForConnected()) {
        OT_LOG_E("Failed to connect to server:" + m_socket->errorString().toStdString());
    }
    else {
        OT_LOG_D("Connected to Server");
    }

}

void ConnectionManager::sendMessage(std::string messageType, std::string message) {
    QJsonObject jsonObject;

    jsonObject["type"] = messageType.c_str();
    jsonObject["results"] = message.c_str();

    QJsonDocument jsonDoc(jsonObject);
    QByteArray data = jsonDoc.toJson(QJsonDocument::Compact);

    data.append('\n');
#ifndef _DEBUG
    OT_LOG(data.toStdString(), ot::OUTGOING_MESSAGE_LOG);
#endif // !_DEBUG
    sendJson(data);
}

void ConnectionManager::receiveResponse() {
    QByteArray jsonReceive = m_socket->readAll();
    QByteArray buffer = jsonReceive;

#ifndef _DEBUG
    OT_LOG(buffer.toStdString(), ot::INBOUND_MESSAGE_LOG);
#endif // !_DEBUG

while (true) {
        int newlineIndex = buffer.indexOf('\n');
        if (newlineIndex == -1 || newlineIndex == 0) {
            break;
        }
          
        QByteArray line = buffer.left(newlineIndex);
        buffer.remove(0, newlineIndex + 1);

        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            qWarning() << "JSON parse error:" << parseError.errorString();
            continue;
        }

        QJsonObject jsonObject = doc.object();

        QString typeString = jsonObject["type"].toString();
        QJsonArray jsonArray = jsonObject["data"].toArray();
        if (jsonArray.isEmpty() && jsonObject.contains("results")) {
            jsonArray.append(jsonObject["results"].toString());
        }

        handleActionType(typeString, jsonArray);
    }

    


 

}

void ConnectionManager::handleError(QLocalSocket::LocalSocketError error) {
    OT_LOG_E("Error in establishing connection to CircuitSimulatorService: " + m_socket->errorString().toStdString());
    exit(1);
}

void ConnectionManager::handleDisconnected() {
    OT_LOG_D("Client disconnected from server");
    SimulationResults::getInstance()->getResultMap().clear();
	SimulationResults::getInstance()->getVectorTargets().clear();
	stopHealthCheck();
    exit(0);
}

void ConnectionManager::sendHealthCheck() {
    if (m_socket->state() == QLocalSocket::ConnectedState) {
        if (waitForHealthcheck == false)             {
            waitForHealthcheck = true;
            OT_LOG_D("Sending Ping. waitForHealthcheck: " + std::to_string(waitForHealthcheck));
            sendMessage("Ping", "Healthcheck");
        }
        else{
            OT_LOG_W("Ping timeout. waitForHealthcheck: " + std::to_string(waitForHealthcheck));
            OT_LOG_E("Terminating CircuitExecution");
            exit(1);
        }
    }    
}

void ConnectionManager::handleConnected() {
    OT_LOG_D("Hello CircuitSimulatorService!");

    waitForHealthcheck = false;
#ifndef _DEBUG
    // Adding healthcheck
    healthCheckTimer = new QTimer(this);
    QObject::connect(healthCheckTimer, &QTimer::timeout, this, &ConnectionManager::sendHealthCheck);
    healthCheckTimer->setInterval(5000);
    healthCheckTimer->start();
#endif // !_DEBUG
}

void ConnectionManager::handleActionType(QString _actionType, QJsonArray _data) {
    if (_actionType.toStdString() == "ExecuteNetlist") {
        std::list<std::string> netlist;

        for (const QJsonValue& value : _data) {
            
            QString item = value.toString();
            netlist.push_back(item.toStdString());  
        }
        handleRunSimulation(netlist);
    }
    else if (_actionType.toStdString() == "Disconnect") {
        handleDisconnected();
    }
    else if (_actionType.toStdString() == "Ping") {
        OT_LOG_D("Sending Ping. waitForHealthcheck: " + std::to_string(waitForHealthcheck));
        sendMessage("ResultPing", "Healthcheck");    
    }
    else if (_actionType.toStdString() == "ResultPing") {
        OT_LOG_D("Received ResultPing. waitForHealthcheck before reset: " + std::to_string(waitForHealthcheck));
        waitForHealthcheck = false;
    }
    else if (_actionType.toStdString() == "SetLogFlags") {
        if (!_data.isEmpty() && _data[0].isString()) {
            ot::LogFlags flags(static_cast<uint64_t>(std::stoull(_data[0].toString().toStdString())));
            ot::LogDispatcher::instance().setLogFlags(flags);
            OT_LOG_D("Log flags updated to: " + std::to_string(flags.underlying()));
        }
    }
    else {
        
        QJsonDocument doc(_data);
        QString jsonString = doc.toJson(QJsonDocument::Compact);
        OT_LOG_D("Normal Message:" + jsonString.toStdString());
    }
}

void ConnectionManager::handleRunSimulation(std::list<std::string> _netlist) {
    
    NGSpice::runNGSpice(_netlist);


}

void ConnectionManager::sendJson(QByteArray _data) {
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState) {
        qint64 bytesWritten = m_socket->write(_data);

        if (bytesWritten == -1) {
            OT_LOG_E("Error writing data");
            return;
        }

        // wait until all bytes are written
        if (!m_socket->waitForBytesWritten()) {
            OT_LOG_E("Error: waitForBytesWritten failed " + m_socket->error());

        }
        else {
            OT_LOG_D("Data successfully sent.");
        }

    }
    else {
        OT_LOG_E("Socket not connected!");
        return;
    }

}

void ConnectionManager::stopHealthCheck()
{
	if (healthCheckTimer != nullptr) {
		healthCheckTimer->stop();
		healthCheckTimer->deleteLater();
		healthCheckTimer = nullptr;
	}
	waitForHealthcheck = false;
}

QByteArray ConnectionManager::serializeResults(const std::map<std::string, ResultVector>& _results) {
    static_assert(sizeof(std::complex<double>) == 2 * sizeof(double), "std::complex<double> must match double[2] layout");

    QJsonObject jsonObject;
    QJsonArray jsonArray;

    for (const auto& pair : _results) {
        QJsonObject entry;
        entry["key"] = QString::fromStdString(pair.first);
        entry["is_complex"] = pair.second.isComplex;

        if (pair.second.isComplex) {
            const std::vector<std::complex<double>>& vec = pair.second.complexValues;
            QByteArray rawBytes = QByteArray::fromRawData(reinterpret_cast<const char*>(vec.data()), static_cast<int>(vec.size() * sizeof(std::complex<double>)));
            entry["values_b64"] = QString::fromUtf8(rawBytes.toBase64());
        }
        else {
            const std::vector<double>& vec = pair.second.realValues;
            QByteArray rawBytes = QByteArray::fromRawData(reinterpret_cast<const char*>(vec.data()), static_cast<int>(vec.size() * sizeof(double)));
            entry["values_b64"] = QString::fromUtf8(rawBytes.toBase64());
        }
        jsonArray.append(entry);
    }

    jsonObject["results"] = jsonArray;

    //Adding Action
    jsonObject["type"] = toString(ConnectionManager::SendResults);

    QJsonDocument jsonDoc(jsonObject);
    QByteArray data = jsonDoc.toJson(QJsonDocument::Compact);
    data.append('\n');

    return data;
}

void ConnectionManager::sendBackResults(std::map<std::string, ResultVector>& _results) {

    if (_results.empty()) {
        OT_LOG_E("No Results");
		QMetaObject::invokeMethod(this, [this]() {stopHealthCheck(); handleDisconnected(); }, Qt::QueuedConnection);
        return;
    }

    QByteArray data = serializeResults(_results);

	QMetaObject::invokeMethod(this, [this, data = std::move(data)]() { stopHealthCheck(); OT_LOG_D("Sending Back Results"); sendJson(data); }, Qt::QueuedConnection);
}
