// @otlicense
// File: QuantityDescriptionMatrix.cpp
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

#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionMatrix.h"

void QuantityDescriptionMatrix::initiateZeroFilledValueMatrices(uint64_t _numberOfEntries)
{
	m_quantityValues.reserve(_numberOfEntries);
	
	ot::MatrixEntryPointer matrixPointer;
	matrixPointer.setColumn(m_metadataQuantity.dataDimensions[0]);
	matrixPointer.setRow(m_metadataQuantity.dataDimensions[1]);

	for (uint64_t i = 0; i < _numberOfEntries; i++)
	{
		m_quantityValues.push_back(ot::GenericDataStructMatrix(matrixPointer));
	}
}

QuantityDescriptionMatrix::QuantityDescriptionMatrix(const ot::MatrixEntryPointer& _matrixDimensions)
{
	m_metadataQuantity.dataDimensions = { _matrixDimensions.getRow(), _matrixDimensions.getColumn() };
}

QuantityDescriptionMatrix::QuantityDescriptionMatrix(const ot::MatrixEntryPointer& _matrixDimensions, uint64_t _reserveNumberOfEntries)
	:QuantityDescriptionMatrix(_matrixDimensions)
{
	m_quantityValues.reserve(_reserveNumberOfEntries);
}

void QuantityDescriptionMatrix::setValues(const std::vector<ot::GenericDataStructMatrix>& _values)
{ 
	m_quantityValues = _values; 
}

uint64_t QuantityDescriptionMatrix::getNumberOfEntries() const
{
	return m_quantityValues.size();
}

void QuantityDescriptionMatrix::optimizeMemory()
{
	m_quantityValues.shrink_to_fit();
}

void QuantityDescriptionMatrix::setValue(uint64_t _index, const ot::MatrixEntryPointer& _matrixEntry, ot::Variable& _value)
{
	m_quantityValues[_index].setValue(_matrixEntry, _value);
}

