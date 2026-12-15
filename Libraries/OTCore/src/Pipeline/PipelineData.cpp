#include "OTCore/Pipeline/PipelineData.h"

#include <stdexcept>

namespace
{
	constexpr const char* typeKey = "Type";
	constexpr const char* dataKey = "Data";
	constexpr const char* metadataKey = "Meta";
	constexpr const char* campaignKey = "Selected Campaign";
	constexpr const char* legacySeriesKey = "Selected Series label";
}

ot::PipelineData::PipelineData()
{
	auto& allocator = m_payload.GetAllocator();
	m_payload.AddMember(JsonString(typeKey, allocator), JsonString(ResultData, allocator), allocator);
	m_payload.AddMember(JsonString(dataKey, allocator), JsonValue(), allocator);
	m_payload.AddMember(JsonString(metadataKey, allocator), JsonObject(), allocator);
}

ot::PipelineData::PipelineData(const PipelineData& _other)
{
	m_payload.CopyFrom(_other.m_payload, m_payload.GetAllocator(), true);
}

ot::PipelineData::PipelineData(PipelineData&& _other) noexcept
{
	m_payload.Swap(_other.m_payload);
}

ot::PipelineData& ot::PipelineData::operator=(const PipelineData& _other)
{
	if (this != &_other)
	{
		PipelineData copy(_other);
		m_payload.Swap(copy.m_payload);
	}
	return *this;
}

ot::PipelineData& ot::PipelineData::operator=(PipelineData&& _other) noexcept
{
	m_payload.Swap(_other.m_payload);
	return *this;
}

std::string ot::PipelineData::getType() const
{
	return json::getString(m_payload, typeKey);
}

const ot::JsonValue& ot::PipelineData::getData() const
{
	return m_payload[dataKey];
}

const ot::JsonValue& ot::PipelineData::getMetadata() const
{
	return m_payload[metadataKey];
}

void ot::PipelineData::setData(const JsonValue& _data)
{
	setData(_data, getType());
}

void ot::PipelineData::setData(const JsonValue& _data, const std::string& _type)
{
	if (_type.empty())
		throw std::invalid_argument("Pipeline data type cannot be empty.");
	if (_type == EntityIDs || _type == EntityNames)
	{
		if (!_data.IsArray())
			throw std::invalid_argument("Pipeline data of type " + _type + " must be an array.");
		for (const auto& entry : _data.GetArray())
		{
			if (_type == EntityIDs ? !entry.IsUint64() : !entry.IsString())
				throw std::invalid_argument("Invalid entry in pipeline data of type " + _type + ".");
		}
	}

	auto& allocator = m_payload.GetAllocator();
	JsonValue data;
	data.CopyFrom(_data, allocator, true);
	if (_type != getType())
	{
		m_payload[typeKey].SetString(_type.data(), static_cast<rapidjson::SizeType>(_type.size()), allocator);
		m_payload[metadataKey].SetObject();
	}
	m_payload[dataKey] = data.Move();
}

void ot::PipelineData::setMetadata(const JsonValue& _metadata)
{
	if (!_metadata.IsObject())
		throw std::invalid_argument("Pipeline metadata must be a JSON object.");
	JsonObject metadata;
	metadata.CopyFrom(_metadata, m_payload.GetAllocator(), true);
	if (getType() == ResultData)
		metadata.RemoveMember(legacySeriesKey);
	m_payload[metadataKey] = metadata.Move();
}

void ot::PipelineData::setMetadataCampaign(const MetadataCampaign& _campaign)
{
	if (getType() != ResultData)
		throw std::invalid_argument("Only ResultData supports campaign metadata.");
	auto& allocator = m_payload.GetAllocator();
	JsonObject campaign;
	_campaign.addToJsonObject(campaign, allocator);
	auto& metadata = m_payload[metadataKey];
	metadata.RemoveMember(campaignKey);
	metadata.AddMember(JsonString(campaignKey, allocator), campaign, allocator);
}

std::optional<MetadataCampaign> ot::PipelineData::getMetadataCampaign() const
{
	if (getType() != ResultData || !getMetadata().HasMember(campaignKey))
		return std::nullopt;
	const auto& campaignJson = getMetadata()[campaignKey];
	if (!campaignJson.IsObject() || campaignJson.ObjectEmpty())
		return std::nullopt;
	MetadataCampaign campaign;
	campaign.setFromJsonObject(campaignJson.GetObject());
	return campaign;
}

void ot::PipelineData::addToJsonObject(JsonValue& _object, JsonAllocator& _allocator) const
{
	for (const auto& member : m_payload.GetObject())
	{
		JsonValue name(member.name, _allocator, true);
		JsonValue value(member.value, _allocator, true);
		_object.AddMember(name, value, _allocator);
	}
}

void ot::PipelineData::setFromJsonObject(const ConstJsonObject& _object)
{
	if (!_object.HasMember(dataKey) || !_object.HasMember(metadataKey))
		throw std::invalid_argument("Pipeline data requires 'Data' and 'Meta' fields.");
	PipelineData payload;
	const std::string type = _object.HasMember(typeKey) ? json::getString(_object, typeKey) : ResultData;
	payload.setData(_object[dataKey], type);
	payload.setMetadata(_object[metadataKey]);
	m_payload.Swap(payload.m_payload);
}
