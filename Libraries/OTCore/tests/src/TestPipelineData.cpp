#include "gtest/gtest.h"
#include "OTCore/Pipeline/PipelineData.h"

TEST(PipelineDataTests, ReadsLegacyResultDataWithoutSelectedSeries)
{
	ot::JsonDocument input;
	ASSERT_TRUE(input.fromJson(R"({"Data":[],"Meta":{"Selected Campaign":{"Name":"Test Campaign","series":[]},"Selected Series label":"Unused"}})"));
	ot::PipelineData data;
	data.setFromJsonObject(input.getConstObject());
	EXPECT_EQ(data.getType(), ot::PipelineData::ResultData);
	EXPECT_FALSE(data.getMetadata().HasMember("Selected Series label"));
	const auto campaign = data.getMetadataCampaign();
	ASSERT_TRUE(campaign.has_value());
	EXPECT_EQ(campaign->getCampaignName(), "Test Campaign");
}

TEST(PipelineDataTests, RoundTripsEntityIDsAndTheirMetadata)
{
	ot::JsonDocument ids;
	ASSERT_TRUE(ids.fromJson("[1,18446744073709551615]"));
	ot::JsonDocument metadata;
	ASSERT_TRUE(metadata.fromJson(R"({"Origin":"Selection"})"));
	ot::PipelineData data;
	data.setData(ids, ot::PipelineData::EntityIDs);
	data.setMetadata(metadata);

	ot::JsonDocument wire;
	data.addToJsonObject(wire, wire.GetAllocator());
	ot::PipelineData restored;
	restored.setFromJsonObject(wire.getConstObject());
	EXPECT_EQ(restored.getType(), ot::PipelineData::EntityIDs);
	ASSERT_EQ(restored.getData().Size(), 2);
	EXPECT_EQ(restored.getData()[1].GetUint64(), ids[1].GetUint64());
	EXPECT_EQ(ot::json::getString(restored.getMetadata(), "Origin"), "Selection");
	EXPECT_FALSE(restored.getMetadataCampaign().has_value());
}

TEST(PipelineDataTests, ChangingTypeClearsMetadataAndRejectsInvalidIDs)
{
	ot::PipelineData data;
	MetadataCampaign campaign;
	campaign.setCampaignName("Test Campaign");
	data.setMetadataCampaign(campaign);
	ot::JsonDocument invalidIDs;
	ASSERT_TRUE(invalidIDs.fromJson("[-1]"));
	EXPECT_THROW(data.setData(invalidIDs, ot::PipelineData::EntityIDs), std::invalid_argument);
	EXPECT_EQ(data.getType(), ot::PipelineData::ResultData);
	EXPECT_TRUE(data.getMetadataCampaign().has_value());

	ot::JsonArray emptyIDs;
	data.setData(emptyIDs, ot::PipelineData::EntityIDs);
	EXPECT_TRUE(data.getMetadata().ObjectEmpty());
	EXPECT_THROW(data.setMetadataCampaign(campaign), std::invalid_argument);
}

TEST(PipelineDataTests, RestoresResultMetadataForStorage)
{
	MetadataParameter parameter;
	parameter.parameterName = "Frequency";
	parameter.parameterLabel = "Frequency";
	parameter.parameterUID = 1;
	MetadataQuantity quantity;
	quantity.quantityName = "Magnitude";
	quantity.quantityLabel = "Magnitude";
	quantity.dependingParameterIds = {1};
	MetadataSeries series("Curve");
	series.addParameter(parameter);
	series.addQuantity(quantity);
	MetadataCampaign campaign;
	campaign.addSeriesMetadata(std::move(series));

	ot::PipelineData data;
	data.setMetadataCampaign(campaign);
	const auto metadata = data.getMetadataCampaign();
	ASSERT_TRUE(metadata.has_value());
	EXPECT_EQ(metadata->getMetadataParameterByLabel().at("Frequency")->parameterName, "Frequency");
	const auto& quantities = metadata->getMetadataQuantitiesByLabel();
	ASSERT_EQ(quantities.count("Magnitude"), 1);
	EXPECT_EQ(quantities.at("Magnitude")->dependingParameterLabels, std::vector<std::string>{"Frequency"});
}
