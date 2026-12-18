// @otlicense
// File: QueryDescriptionBuilder.cpp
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

#include "OTResultDataAccess/QueryDescriptionBuilder.h"

ot::QueryDescription QueryDescriptionBuilder::create(const ot::ValueComparisonDescription& _valueDescription, const MetadataParameter* _parameter)
{	
	ot::QueryDescription queryDescription;
	queryDescription.setComparisonDescription(_valueDescription);

	ot::QueryTargetDescription queryTargetDescription;
	
	ot::TupleInstance parameterTuple;
	parameterTuple.setTupleUnits({ _parameter->unit });
	parameterTuple.setTupleElementDataTypes({ _parameter->typeName });
	parameterTuple.setTupleFormatName("");
	parameterTuple.setTupleTypeName("");
	queryTargetDescription.setTupleInstance(parameterTuple);
		
	queryTargetDescription.setTargetLabel(_parameter->parameterLabel);
	queryTargetDescription.setMongoDBFieldName(std::to_string(_parameter->parameterUID));
	queryTargetDescription.setDimension({ 1 });
	
	queryDescription.setQueryTargetDescription(queryTargetDescription);
	return queryDescription;
}

ot::QueryDescription QueryDescriptionBuilder::create(const ot::ValueComparisonDescription& _valueDescription, const MetadataQuantity* _quantity)
{
	ot::QueryDescription queryDescription;
	queryDescription.setComparisonDescription(_valueDescription);
	
	ot::QueryTargetDescription queryTargetDescription;
	queryTargetDescription.setTupleInstance(_quantity->m_tupleDescription);
	queryTargetDescription.setTargetLabel(_quantity->quantityLabel);
	queryTargetDescription.setMongoDBFieldName(std::to_string( _quantity->quantityIndex));
	queryTargetDescription.setDimension(_quantity->dataDimensions);
	
	queryDescription.setQueryTargetDescription(queryTargetDescription);

	return queryDescription;
}

ot::QueryDescription QueryDescriptionBuilder::create(const MetadataSeries* _series)
{
	// Simply a Series = id
	ot::TupleInstance seriesTuple;
	seriesTuple.setTupleUnits({""});
	seriesTuple.setTupleElementDataTypes({ ot::TypeNames::getInt64TypeName()});
	seriesTuple.setTupleFormatName("");
	seriesTuple.setTupleTypeName("");
	
	ot::QueryDescription queryDescription;
	ot::ValueComparisonDescription valueDescription(MetadataSeries::getFieldName(), "=", std::to_string(_series->getSeriesIndex()), seriesTuple);
	queryDescription.setComparisonDescription(valueDescription);

	ot::QueryTargetDescription queryTargetDescription;
	queryTargetDescription.setTupleInstance(seriesTuple);
	queryTargetDescription.setTargetLabel(_series->getLabel());
	queryTargetDescription.setMongoDBFieldName(MetadataSeries::getFieldName());
	queryTargetDescription.setDimension({ 1 });
	queryDescription.setQueryTargetDescription(queryTargetDescription);
	return queryDescription;
}
