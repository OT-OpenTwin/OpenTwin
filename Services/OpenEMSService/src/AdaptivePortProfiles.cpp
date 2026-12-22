// @otlicense
// File: AdaptivePortProfiles.cpp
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

#include "AdaptivePortProfiles.h"
#include "OTCartesianMesh/CartesianFIT2D.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
	using Mode = PortModeSolver::Mode;
	using Profile = GeneralPort::ModeProfile;
	constexpr double tolerance = 0.001;
	constexpr size_t maxProfiles = 33;

	// Symmetric power overlap of two real, forward, 1 W transverse fields.
	double overlap(const Mode& a, const Mode& b)
	{
		double sum = 0.;
		for (size_t i = 0; i < a.e.size(); ++i)
			sum += a.e[i] * b.q[i].real() + b.e[i] * a.q[i].real();
		return 0.25 * sum;
	}

	double midpointError(const CartesianFIT2D& fit, const Profile& a, const Profile& mid, const Profile& b)
	{
		const auto& d = fit.diagonals();
		double ee = 0., hh = 0., de = 0., dh = 0.;
		for (size_t i = 0; i < mid.mode.e.size(); ++i)
		{
			const double e = mid.sign * mid.mode.e[i], h = mid.sign * mid.mode.q[i].real();
			const double re = e - 0.5 * (a.sign * a.mode.e[i] + b.sign * b.mode.e[i]);
			const double rh = h - 0.5 * (a.sign * a.mode.q[i].real() + b.sign * b.mode.q[i].real());
			ee += d.epsilonT[i] * e * e;
			hh += d.muT[i] * h * h;
			de += d.epsilonT[i] * re * re;
			dh += d.muT[i] * rh * rh;
		}
		if (!(ee > 0. && hh > 0.)) throw std::runtime_error("Invalid modal energy");
		return std::sqrt(std::max(de / ee, dh / hh));
	}
}

GeneralPort::AdaptiveProfiles GeneralPort::adaptiveProfiles(const CartesianFIT2D& fit, const Mode& source,
	double sourceHz, double low, double high)
{
	if (!(low >= 0. && high > low && std::isfinite(high)))
		throw std::invalid_argument("Invalid frequency range for modal projection");
	// The static eigenproblem is singular. Clamp the profiles below this point.
	if (low == 0.) low = 0.01 * high;

	auto sample = [&](double f, const Mode& reference, double sign) {
		Mode mode;
		if (f == sourceHz) mode = source;
		else
		{
			auto modes = PortModeSolver::solve(fit, f, 1);
			mode = std::move(modes.at(0));
		}
		if (!(mode.betaSquared > 0.)) throw std::runtime_error("fundamental mode below cutoff");
		const double match = overlap(reference, mode);
		if (!std::isfinite(match) || std::abs(match) < 0.5)
			throw std::runtime_error("ambiguous fundamental mode overlap");
		return Profile{ f, std::move(mode), sign * std::copysign(1., match) };
	};

	AdaptiveProfiles result;
	auto& points = result.points;
	points.push_back(sample(low, source, 1.));
	points.push_back(sample(high, points.front().mode, points.front().sign));
	struct Interval
	{
		double error;
		Profile mid;
	};
	std::vector<Interval> intervals;
	auto check = [&](size_t i) {
		const auto& a = points[i];
		const auto& b = points[i+1];
		const double f = std::sqrt(0.5 * (a.frequency * a.frequency + b.frequency * b.frequency));
		auto mid = sample(f, a.mode, a.sign);
		const double error = midpointError(fit, a, mid, b);
		if (!std::isfinite(error)) throw std::runtime_error("invalid interpolation error");
		return Interval{ error, std::move(mid) };
	};
	intervals.push_back(check(0));
	// Split the worst remaining interval and reuse its control mode.
	for (;;)
	{
		const auto worst = std::max_element(intervals.begin(), intervals.end(),
			[](const Interval& a, const Interval& b) { return a.error < b.error; });
		result.error = worst->error;
		if (result.error <= tolerance) break;
		if (points.size() >= maxProfiles)
		{
			result.limited = true;
			break;
		}
		const auto i = worst - intervals.begin();
		points.insert(points.begin() + i + 1, std::move(worst->mid));
		intervals[i] = check(i);
		intervals.insert(intervals.begin() + i + 1, check(i + 1));
	}
	for (size_t i = 1; i < points.size(); ++i)
	{
		auto& b = points[i];
		const auto& a = points[i-1];
		b.previousOverlap = a.sign * b.sign * overlap(a.mode, b.mode);
	}
	return result;
}
