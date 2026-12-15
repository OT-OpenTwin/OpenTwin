#pragma once

#include "OTCore/CoreAPIExport.h"
#include "OTCore/MetadataHandle/MetadataCampaign.h"

#include <optional>

namespace ot
{
	//! @brief A typed payload and its metadata, shared by pipeline blocks and Python ports.
	class OT_CORE_API_EXPORT PipelineData : public Serializable
	{
	public:
		static constexpr const char* ResultData = "ResultData";
		static constexpr const char* EntityIDs = "EntityIDs";
		static constexpr const char* EntityNames = "EntityNames";

		PipelineData();
		PipelineData(const PipelineData& _other);
		PipelineData(PipelineData&& _other) noexcept;
		PipelineData& operator=(const PipelineData& _other);
		PipelineData& operator=(PipelineData&& _other) noexcept;

		std::string getType() const;
		const JsonValue& getData() const;
		const JsonValue& getMetadata() const;
		void setData(const JsonValue& _data);
		//! @brief Replace the payload with a new type. Changing type clears the previous metadata.
		void setData(const JsonValue& _data, const std::string& _type);
		void setMetadata(const JsonValue& _metadata);

		void setMetadataCampaign(const MetadataCampaign& _campaign);
		std::optional<MetadataCampaign> getMetadataCampaign() const;

		void addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const override;
		void setFromJsonObject(const ConstJsonObject& _object) override;

	private:
		JsonDocument m_payload;
	};
}
