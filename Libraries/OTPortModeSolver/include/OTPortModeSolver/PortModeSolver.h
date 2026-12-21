// @otlicense
// File: PortModeSolver.h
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

#include <complex>
#include <optional>
#include <vector>

class CartesianFIT2D;

//! Fully vectorial modes of a lossless, uniform guide. Phasors use exp(j omega t - j beta w).
class __declspec(dllexport) PortModeSolver
{
public:
	struct Mode
	{
		double betaSquared; // 1/m^2
		std::complex<double> beta; // positive real or negative imaginary, 1/m
		double residual; // ||K e - beta^2 e|| / (max(k0^2, |beta^2|) ||e||)

		// Indexed like CartesianFIT2D. Transverse components are line integrals.
		std::vector<double> e; // (E_u, E_v) along primal edges [V]
		std::vector<std::complex<double>> q; // (H_v, -H_u) on the paired dual edges [A]
		std::vector<std::complex<double>> ew, hw; // longitudinal E [V/m], H [A/m]
		std::vector<std::complex<double>> conductorCurrents; // peak A, exterior first, positive along +w
		std::optional<double> lineImpedance; // power-current impedance [Ohm] of a two-conductor line

		std::complex<double> power() const
		{
			std::complex<double> sum = 0.;
			for (size_t i = 0; i < e.size(); ++i) sum += e[i] * std::conj(q.at(i));
			return 0.5 * sum;
		}
	};

	//! Largest beta^2 first. Normalize to 1 W forward power or unit reactive
	//! power magnitude for evanescent modes. Exact cutoff has no power normalization.
	//! Throws on invalid input, unsupported losses, cutoff or failure to converge.
	static std::vector<Mode> solve(const CartesianFIT2D& fit, double frequencyHz, size_t count);
};
