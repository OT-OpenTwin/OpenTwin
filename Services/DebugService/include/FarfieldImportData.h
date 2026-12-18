// @otlicense
// File: FarfieldImportData.h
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
#include <memory>
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"
#include "OTCore/MetadataHandle/MetadataParameter.h"
struct FarfieldImportData
{
    // Row-wise coordinates:
    // frequency.values[i], theta.values[i], phi.values[i]
    // belong to data point i of each quantity.
    MetadataParameter frequency;
    MetadataParameter theta;
    MetadataParameter phi;

    std::unique_ptr<QuantityDescriptionCurve> directivity;
    std::unique_ptr<QuantityDescriptionCurve> thetaComponent;
    std::unique_ptr<QuantityDescriptionCurve> phiComponent;
    std::unique_ptr<QuantityDescriptionCurve> axialRatio;

    std::size_t numberOfDatapoints = 0;
};