// @otlicense
// File: ValueProcessingChainBuilder.h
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

#include "OTCore/ValueProcessing/ValueProcessing.h"
#include "OTCore/ValueProcessing/ResolvedToken.h"
#include "OTCore/ValueProcessing/UnitToken.h"
#include "OTCore/CoreAPIExport.h"
class OT_CORE_API_EXPORT ValueProcessingChainBuilder
{
public:
	ot::ValueProcessing build(const std::string& _unitStringCurrent , const std::string& _unitStringTarget);
    ot::ValueProcessing buildToSIChain(const std::string& unitExpr);

private:
	std::vector<ResolvedToken> resolveTokens(const std::vector<UnitToken>& _tokens);
   
	void dimensionCompatibilityGuard(std::vector<ResolvedToken>& _tokensTgt, std::vector<ResolvedToken>& _tokensCurrent, const std::string& _currentExpr, const std::string& _tgtExpr);

    // Computes the net SI scale factor for a list of resolved tokens.
    // scale = product of (prefix.factor * base.toSIScale) ^ exponent
    double netSIScale(const std::vector<ResolvedToken>& tokens);

    ot::ValueProcessing buildChain(const std::vector<ResolvedToken>& _current, const std::vector<ResolvedToken>& _tgt);
    void buildAffineChain(const ResolvedToken& _current, const ResolvedToken& _tgt, ot::ValueProcessing& _processorChain);
    const ResolvedToken* findLogToken(const std::vector<ResolvedToken>& _tokens);
    bool useAffineConversion(const std::vector<ResolvedToken>& _tokens);

    bool summationIsRelevant(double _summand);
    bool multiplicationIsRelevant(double _factor);

    // Computes the net SI scale and SI offset for a single resolved token list.
    // Returns the factor by which the source value must be multiplied to reach
    // the SI base value. For affine units the offset is returned separately.
    struct SIBaseConversion {
        double scaleFactor = 1.0;
        double offsetToSI = 0.0; // added AFTER scaling (affine only)
        bool   isAffine = false;
    };

    SIBaseConversion computeSIBase(const std::vector<ResolvedToken>& tokens);

};
