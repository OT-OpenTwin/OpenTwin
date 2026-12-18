// @otlicense
// File: DataLakeQueryCfg.h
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

#include "OTCore/CoreAPIExport.h"
#include "OTCore/Serializable.h"
#include "OTCore/QueryDescription/ValueComparisonDescription.h"

class OT_CORE_API_EXPORT DataLakeQueryCfg : public ot::Serializable
{
public:
	void setSeriesLabel(const std::string& _seriesLabel);
	void setCollectionName(const std::string& _collectionName);
	void setValueDescriptionParameters(const std::list<ot::ValueComparisonDescription>& _valueCompares);
	void setValueDescriptionQuantities(const ot::ValueComparisonDescription& _valueCompares);
	void setValueDescriptionSeriesMD(const std::list<ot::ValueComparisonDescription>& _valueCompares);

	const std::list<ot::ValueComparisonDescription>& getValueDescriptionParameters() const;
	const ot::ValueComparisonDescription& getValueDescriptionQuantities() const;
	const std::list<ot::ValueComparisonDescription>& getValueDescriptionSeriesMD() const;
	
	const std::string& getSeriesLabel() const { return m_seriesLabel; }
	const std::string& getCollectionName() const { return m_collectionName; }

	void setParameterOptions(const std::vector<std::string>& _options) { m_parameterOptions = _options; }
	const std::vector<std::string>& getParameterOptions() const { return m_parameterOptions; }

	// Inherited via Serializable
	void addToJsonObject(ot::JsonValue& _jsonObject, ot::JsonAllocator& _allocator) const override;
	void setFromJsonObject(const ot::ConstJsonObject& _jsonObject) override;

	// Only for used for setting curve properties
	void setMatrixDimensions(const std::vector<uint32_t>& _dimension) { m_dimension = _dimension; }
	const std::vector<uint32_t>& getMatrixDimensions() const { return m_dimension; }

	bool operator==(const DataLakeQueryCfg& _other) const;
	bool operator!=(const DataLakeQueryCfg& _other) const;
private:
	std::vector<uint32_t> m_dimension;
	std::string m_seriesLabel;
	std::string m_collectionName;
	std::list<ot::ValueComparisonDescription> m_valueDescriptionsParameters;
	ot::ValueComparisonDescription m_valueDescriptionsQuantities;
	std::list<ot::ValueComparisonDescription> m_valueDescriptionsSeriesMD;

	std::vector <std::string> m_parameterOptions;
};
