// @otlicense
// File: AdaptivePortProfiles.h
//
// License:
// Copyright 2026 by OpenTwin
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

#include "OTPortModeSolver/PortModeSolver.h"

namespace GeneralPort
{
	struct ModeProfile
	{
		double frequency;
		PortModeSolver::Mode mode;
		double sign;
		double previousOverlap = 1.;
	};

	struct AdaptiveProfiles
	{
		std::vector<ModeProfile> points;
		double error = 0.;
		bool limited = false;
	};

	AdaptiveProfiles adaptiveProfiles(const CartesianFIT2D& fit, const PortModeSolver::Mode& source,
		double sourceHz, double low, double high);
}
