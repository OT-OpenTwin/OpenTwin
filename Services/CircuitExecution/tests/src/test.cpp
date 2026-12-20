// @otlicense
// File: test.cpp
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

#include <complex>
#include <cstring>
#include <map>
#include <string>
#include "gtest/gtest.h"
#include "QtCore/qbytearray.h"
#include "QtCore/qjsonarray.h"
#include "QtCore/qjsondocument.h"
#include "QtCore/qjsonobject.h"
#include "SimulationResults.h"
#include "ConnectionManager.h"

TEST(CircuitExecutionResults, AddRealAndComplexValues) {
    auto* simResults = SimulationResults::getInstance();
    simResults->getResultMap().clear();

    simResults->addToResultMap("time", 0.0);
    simResults->addToResultMap("time", 1.0e-3);
    simResults->addToResultMap("v(out)", std::complex<double>(1.5, -2.5));
    simResults->addToResultMap("v(out)", std::complex<double>(-0.25, 3.75));

    const auto& map = simResults->getResultMap();
    ASSERT_EQ(map.count("time"), 1u);
    ASSERT_FALSE(map.at("time").isComplex);
    ASSERT_EQ(map.at("time").size(), 2u);
    EXPECT_DOUBLE_EQ(map.at("time").realValues[0], 0.0);
    EXPECT_DOUBLE_EQ(map.at("time").realValues[1], 1.0e-3);

    ASSERT_EQ(map.count("v(out)"), 1u);
    ASSERT_TRUE(map.at("v(out)").isComplex);
    ASSERT_EQ(map.at("v(out)").size(), 2u);
    EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[0].real(), 1.5);
    EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[0].imag(), -2.5);
    EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[1].real(), -0.25);
    EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[1].imag(), 3.75);

    simResults->getResultMap().clear();
}

TEST(CircuitExecutionResults, SerializeResultsBase64RoundTrip) {
    std::map<std::string, ResultVector> results;

    ResultVector realVec;
    realVec.isComplex = false;
    realVec.realValues = { 10.0, 100.0, 1000.0 };
    results["time"] = std::move(realVec);

    ResultVector complexVec;
    complexVec.isComplex = true;
    complexVec.complexValues = {
        std::complex<double>(1.0, -2.0),
        std::complex<double>(-3.5, 4.25),
        std::complex<double>(0.0, -0.125)
    };
    results["v(out)"] = std::move(complexVec);

    const QByteArray payload = ConnectionManager::serializeResults(results);
    ASSERT_TRUE(payload.endsWith('\n'));

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(payload.trimmed(), &err);
    ASSERT_EQ(err.error, QJsonParseError::NoError);
    ASSERT_TRUE(doc.isObject());

    const QJsonObject root = doc.object();
    EXPECT_EQ(root["type"].toString(), QStringLiteral("SendResults"));
    const QJsonArray arr = root["results"].toArray();
    ASSERT_EQ(arr.size(), 2);

    bool checkedReal = false;
    bool checkedComplex = false;
    for (const QJsonValue& item : arr) {
        const QJsonObject obj = item.toObject();
        const std::string key = obj["key"].toString().toStdString();
        const bool isComplex = obj["is_complex"].toBool();
        const QByteArray decoded = QByteArray::fromBase64(obj["values_b64"].toString().toUtf8());

        if (key == "time") {
            ASSERT_FALSE(isComplex);
            ASSERT_EQ(static_cast<size_t>(decoded.size()), 3u * sizeof(double));
            std::vector<double> vals(3);
            std::memcpy(vals.data(), decoded.constData(), vals.size() * sizeof(double));
            EXPECT_DOUBLE_EQ(vals[0], 10.0);
            EXPECT_DOUBLE_EQ(vals[1], 100.0);
            EXPECT_DOUBLE_EQ(vals[2], 1000.0);
            checkedReal = true;
        }
        else if (key == "v(out)") {
            ASSERT_TRUE(isComplex);
            ASSERT_EQ(static_cast<size_t>(decoded.size()), 3u * sizeof(std::complex<double>));
            std::vector<std::complex<double>> vals(3);
            std::memcpy(vals.data(), decoded.constData(), vals.size() * sizeof(std::complex<double>));
            EXPECT_DOUBLE_EQ(vals[0].real(), 1.0);
            EXPECT_DOUBLE_EQ(vals[0].imag(), -2.0);
            EXPECT_DOUBLE_EQ(vals[1].real(), -3.5);
            EXPECT_DOUBLE_EQ(vals[1].imag(), 4.25);
            EXPECT_DOUBLE_EQ(vals[2].real(), 0.0);
            EXPECT_DOUBLE_EQ(vals[2].imag(), -0.125);
            checkedComplex = true;
        }
    }

    EXPECT_TRUE(checkedReal);
    EXPECT_TRUE(checkedComplex);
}