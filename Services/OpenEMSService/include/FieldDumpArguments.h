// @otlicense
// File: FieldDumpArguments.h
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

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

inline void limitFieldDumpToCellCentres(const std::vector<double>& lines, double& low, double& high)
{
	if (lines.size() < 2 || low > high) throw std::invalid_argument("Invalid field dump range.");
	// ProcessFields snaps outwards (SnapMethod 1). Rounding an exact
	// centre outwards can include another cell. Stay just inside the
	// span of centres without crossing a cell boundary.
	const double inset = lines.size() > 2 && low != high ? 0.01 : 0.;
	const double first = std::lerp(lines.front(), lines[1], 0.5 + inset);
	const double last = std::lerp(lines[lines.size() - 2], lines.back(), 0.5 - inset);
	low = std::clamp(low, first, last);
	high = std::clamp(high, first, last);
}

inline std::string fieldDumpFrequencyArguments(const std::string& frequencies)
{
	// Leave time dumps on the solver setting. Frequency dumps otherwise
	// default to plain Nyquist sampling, aliasing the Gaussian upper tail.
	if (frequencies.empty()) return {};
	return ", frequency=[" + frequencies + "], over_sampling=2";
}
