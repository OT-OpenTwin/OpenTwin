// @otlicense
// File: TestMetadataCampaign.cpp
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

#include "gtest/gtest.h"
#include "OTCore/MetadataHandle/MetadataCampaign.h"

TEST(MetadataCampaignTests, NumericRepresentationsShareMetadataIdentity)
{
	MetadataParameter frequency;
	frequency.parameterName = "Frequency";
	frequency.unit = "kHz";
	frequency.typeName = ot::TypeNames::getFloatTypeName();
	MetadataParameter derivedFrequency = frequency;
	derivedFrequency.typeName = ot::TypeNames::getDoubleTypeName();
	EXPECT_TRUE(frequency == derivedFrequency);
	derivedFrequency.typeName = ot::TypeNames::getStringTypeName();
	EXPECT_FALSE(frequency == derivedFrequency);
	derivedFrequency.typeName = ot::TypeNames::getDoubleTypeName();
	derivedFrequency.unit = "Hz";
	EXPECT_FALSE(frequency == derivedFrequency);

	MetadataQuantity magnitude;
	magnitude.quantityName = "Magnitude";
	magnitude.dataDimensions = {1};
	magnitude.m_tupleDescription.setTupleElementDataTypes({ot::TypeNames::getFloatTypeName()});
	MetadataQuantity derivedMagnitude = magnitude;
	derivedMagnitude.m_tupleDescription.setTupleElementDataTypes({ot::TypeNames::getInt64TypeName()});
	EXPECT_TRUE(magnitude == derivedMagnitude);
	derivedMagnitude.m_tupleDescription.setTupleElementDataTypes({ot::TypeNames::getStringTypeName()});
	EXPECT_FALSE(magnitude == derivedMagnitude);
	derivedMagnitude.m_tupleDescription.setTupleElementDataTypes({ot::TypeNames::getDoubleTypeName(), ot::TypeNames::getDoubleTypeName()});
	EXPECT_FALSE(magnitude == derivedMagnitude);
}

TEST(MetadataCampaignTests, SharedQuantityIncludesParametersFromEachSeries)
{
	MetadataCampaign campaign;
	MetadataParameter parameter;
	parameter.parameterName = "Frequency";
	parameter.parameterLabel = "Frequency";
	parameter.parameterUID = 1;
	MetadataQuantity quantity;
	quantity.quantityName = "Magnitude";
	quantity.quantityLabel = "Magnitude";
	quantity.quantityIndex = 3;
	quantity.dependingParameterIds = {1};

	MetadataSeries original("Original");
	original.addParameter(parameter);
	original.addQuantity(quantity);
	campaign.addSeriesMetadata(std::move(original));
	campaign.updateMetadataOverviewFromLastAddedSeries();

	parameter.parameterLabel = "Frequency_1";
	parameter.parameterUID = 2;
	quantity.dependingParameterIds = {2};
	MetadataSeries derived("NegativeSeries");
	derived.addParameter(parameter);
	derived.addQuantity(quantity);
	campaign.addSeriesMetadata(std::move(derived));
	campaign.updateMetadataOverviewFromLastAddedSeries();

	const std::vector<ot::UID> expectedDependencies{1, 2};
	EXPECT_EQ(campaign.getMetadataQuantitiesByUID().at(3).dependingParameterIds, expectedDependencies);
	EXPECT_EQ(campaign.getSeriesMetadata().back().getQuantities().front().dependingParameterIds, quantity.dependingParameterIds);

	campaign.updateMetadataOverview();
	EXPECT_EQ(campaign.getMetadataQuantitiesByUID().at(3).dependingParameterIds, expectedDependencies);
}
