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
#include <vector>
#include "gtest/gtest.h"
#include "QtCore/qbytearray.h"
#include "QtCore/qjsonarray.h"
#include "QtCore/qjsonobject.h"
#include "OTCore/TypeNames.h"
#include "OTCore/Variable/Variable.h"
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"
#include "SimulationResults.h"

TEST(CircuitSimulatorResults, ParseRealAndComplexBase64AndFallback) {
    auto* simResults = SimulationResults::getInstance();
    simResults->clearUp();

    const std::vector<double> expectedReal = { 0.0, 1.5, 3.0 };
    const std::vector<std::complex<double>> expectedComplex = {
        std::complex<double>(1.25, -2.5),
        std::complex<double>(-0.5, 4.0)
    };

    QJsonObject realObj;
    realObj["key"] = "time";
    realObj["is_complex"] = false;
    realObj["values_b64"] = QString::fromUtf8(QByteArray::fromRawData(
        reinterpret_cast<const char*>(expectedReal.data()),
        static_cast<int>(expectedReal.size() * sizeof(double))).toBase64());

    QJsonObject complexObj;
    complexObj["key"] = "v(out)";
    complexObj["is_complex"] = true;
    complexObj["values_b64"] = QString::fromUtf8(QByteArray::fromRawData(
        reinterpret_cast<const char*>(expectedComplex.data()),
        static_cast<int>(expectedComplex.size() * sizeof(std::complex<double>))).toBase64());

    QJsonObject fallbackPairObj;
    fallbackPairObj["key"] = "i(r1)";
    fallbackPairObj["is_complex"] = true;
    QJsonArray fallbackValues;
    QJsonArray pair1;
    pair1.append(0.1);
    pair1.append(-0.2);
    fallbackValues.append(pair1);
    QJsonObject obj2;
    obj2["real"] = -0.3;
    obj2["imag"] = 0.4;
    fallbackValues.append(obj2);
    fallbackValues.append(0.5);
    fallbackPairObj["values"] = fallbackValues;

    QJsonArray resultsArray;
    resultsArray.append(realObj);
    resultsArray.append(complexObj);
    resultsArray.append(fallbackPairObj);

    simResults->parseResults(resultsArray);

    const auto& map = simResults->getResultMap();
    ASSERT_EQ(map.count("time"), 1u);
    ASSERT_FALSE(map.at("time").isComplex);
    ASSERT_EQ(map.at("time").realValues.size(), expectedReal.size());
    for (size_t i = 0; i < expectedReal.size(); ++i) {
        EXPECT_DOUBLE_EQ(map.at("time").realValues[i], expectedReal[i]);
    }

    ASSERT_EQ(map.count("v(out)"), 1u);
    ASSERT_TRUE(map.at("v(out)").isComplex);
    ASSERT_EQ(map.at("v(out)").complexValues.size(), expectedComplex.size());
    for (size_t i = 0; i < expectedComplex.size(); ++i) {
        EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[i].real(), expectedComplex[i].real());
        EXPECT_DOUBLE_EQ(map.at("v(out)").complexValues[i].imag(), expectedComplex[i].imag());
    }

    ASSERT_EQ(map.count("i(r1)"), 1u);
    ASSERT_TRUE(map.at("i(r1)").isComplex);
    ASSERT_EQ(map.at("i(r1)").complexValues.size(), 3u);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[0].real(), 0.1);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[0].imag(), -0.2);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[1].real(), -0.3);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[1].imag(), 0.4);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[2].real(), 0.5);
    EXPECT_DOUBLE_EQ(map.at("i(r1)").complexValues[2].imag(), 0.0);

    simResults->clearUp();
}

TEST(CircuitSimulatorResults, DefineComplexQuantityDescriptionCurve) {
    QuantityDescriptionCurve quantity;
    EXPECT_NO_THROW(quantity.defineQuantityAsComplex(ot::ComplexNumberFormat::Cartesian, ot::TypeNames::getDoubleTypeName(), "", ""));
    quantity.setName("v(out)-AC");

    quantity.reserveDatapointSize(2);
    ot::Variable v0(std::complex<double>(1.0, -2.0));
    ot::Variable v1(std::complex<double>(-3.0, 4.0));
    quantity.addDatapoint(std::move(v0));
    quantity.addDatapoint(std::move(v1));

    const auto& points = quantity.getDataPoints();
    ASSERT_EQ(points.size(), 2u);
    ASSERT_TRUE(points[0].isComplex());
    ASSERT_TRUE(points[1].isComplex());
    EXPECT_DOUBLE_EQ(points[0].getComplex().real(), 1.0);
    EXPECT_DOUBLE_EQ(points[0].getComplex().imag(), -2.0);
    EXPECT_DOUBLE_EQ(points[1].getComplex().real(), -3.0);
    EXPECT_DOUBLE_EQ(points[1].getComplex().imag(), 4.0);
}