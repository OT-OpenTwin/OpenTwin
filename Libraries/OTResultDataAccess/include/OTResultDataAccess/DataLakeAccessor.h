// @otlicense
// File: DataLakeAccessor.h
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
#include "OTDataStorage/Helper/QueryBuilder.h"
#include "OTCore/QueryDescription/ValueComparisonDescription.h"
#include "OTCore/QueryDescription/QueryDescription.h"
#include "mongocxx/options/find.hpp"
#include "OTCore/ValueProcessing/ValueProcessing.h"
#include "OTResultDataAccess/ResultCollection/ResultCollectionMetadataAccess.h"
#include "OTCore/QueryDescription/DataLakeAccessCfg.h"
#include "OTServiceFoundation/ApplicationBase.h"
#include "OTResultDataAccess/ResultDataAccessAPIExport.h"

#include <map>
#include <functional>
#include <string>

class OT_RESULTDATAACCESS_API_EXPORT DataLakeAccessor
{
public:
	DataLakeAccessor(ot::ApplicationBase* _thisApplicationBase);
	~DataLakeAccessor();
	//! @brief Will pull all metadata about the given collection
	void accessPartition(const std::string& _collectionName);
	//! @brief Uses the given metadata campaign for accessing metadata. Nothing else is being loaded.
	void accessPartition(const MetadataCampaign& _campaign, const std::string& _collectionName);
	
	void accessPartition(ResultCollectionMetadataAccess* _resultCollectionMetadataAccess);
	void createQueryDescriptionsSeries(const std::list<ot::ValueComparisonDescription>& _valueComparisons, const std::string& _seriesLabel);
	void createQueryDescriptionsParameter(const std::list<ot::ValueComparisonDescription>& _valueComparisons);
	void createQueryDescriptionQuantity(const ot::ValueComparisonDescription& _valueComparisons);
	
	ot::JsonDocument executeQuery(mongocxx::options::find _options);
	ot::DataLakeAccessCfg createConfig();

	ot::JsonDocument executeQuery(ot::DataLakeAccessCfg& _config, mongocxx::options::find _options);
private:
	std::list<ot::QueryDescription> m_queryDescriptionsSeries;
	std::list<ot::QueryDescription> m_queryDescriptionsQuantities;
	std::list<ot::QueryDescription> m_queryDescriptionsParameters;
	std::map<std::string, ot::ValueProcessing> m_inverseParameterTransformationsByFieldKey;
	std::map<std::string, std::list<ot::ValueProcessing>> m_inverseQuantityTransformationsByFieldKey;

	ot::ApplicationBase* m_applicationBase = nullptr;
	ResultCollectionMetadataAccess* m_resultCollectionMetadataAccess = nullptr;
	bool owning = false;

	std::string m_collectionName;
	const std::string m_transformedCollectionEnding = ".transformed";
	const std::string m_resultCollectionEnding = ".results";
	const std::string m_resultDataField = "Data";
	
	void clear();

	void addValueDescriptionsParameters(const std::list<ot::QueryDescription>& _queryDescriptions);
	
	void createQueries(BsonViewOrValue& _resultCollectionQueries, BsonViewOrValue& _transformedCollectionQueries);
	
	//! @brief  If there is a mismatch between the query tuple format and the stored tuple format, it becomes necessary to transform the tuple.
	bool transformationNecessary(const ot::TupleInstance& _storedFormat, const ot::TupleInstance& _queryFormat);
	
	//! @brief Transformed tuple are stored in a "<collectionID>.transformed" collection. 
	//! A simple check is performed that counts the number of documents in the result collection which hold the target quantity. 
	//! Since currently no documents are deleted, the data is completely transformed if the number of documents matches the number of documents of the quantity in the transformed collection.
	bool alreadyStoredTransformation(const ot::QueryDescription& _queryDescription);

	//! @brief Store transformed tuple in SI base unit in "<collectionID>.transformed" collection
	void storeTransformation(const ot::QueryDescription& _queryDescription);

	ot::JsonDocument createClearTextResult(const ot::JsonDocument& _databaseResults);
	ot::JsonDocument createClearTextResult(ot::DataLakeAccessCfg& _config, const ot::JsonDocument& _databaseResults);
	std::map<std::string,std::string> createFieldKeyLabelLookup(const std::list<ot::QueryDescription>& _queryDescription);

	//! @brief All provided series are valid options and each document has only one series it belongs to. Thus, the series query is assembled as an or connected list of series ID options
	//! @return Empty if not series was provided. Should be prevented at a higher level, since queries without series specification will target every datapoint regardless of the modelstate.
	BsonViewOrValue generateSeriesQuery();
	
	//! @brief All parameter filter are generated separately. They are intended to be added to an $and chain.
	std::list<BsonViewOrValue> generateParameterQueries();

	//! @brief All provided quantities are valid options and each document holds only one quantity. Thus, the quantity query is assembled as an or connected list of quantity ID options.
	//! Depending on the targeted and stored tuple format, data points may be transformed and stored in another collection.
	void generateQuantityQueries(BsonViewOrValue& _resultCollectionQueries, BsonViewOrValue& _transformedCollectionQueries);

	ot::QueryDescription createQuantityValueQueryDescription(ot::QueryDescription _queryDescription);

	using ChainBuilder = std::function<ot::ValueProcessing(const std::string&, const std::string&)>;
	std::optional<BsonViewOrValue> generateComparisonConsideringUnits(ot::QueryDescription& _queryDescription, bool _quantity, ChainBuilder& _chainBuilder);

};
