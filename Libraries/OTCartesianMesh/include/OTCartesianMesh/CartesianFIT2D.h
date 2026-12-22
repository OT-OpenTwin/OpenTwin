// @otlicense
// File: CartesianFIT2D.h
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
#pragma warning(disable : 4251)

#include "OTCartesianMesh/CartesianMeshFill.h"

//! Non-conformal, locally uniform extrusion along W. Mask edges are PEC unless marked PMC on the grid perimeter.
//! E uses primal voltages, Q = (H_v, -H_u) uses the corresponding dual voltages.
//! Longitudinal fields are per unit length. All diagonal matrices use SI units.
class __declspec(dllexport) CartesianFIT2D
{
public:
	struct MagneticWalls
	{
		bool uMin = false, uMax = false, vMin = false, vMax = false;
	};

	struct Material
	{
		bool pec = false;
		double epsilonR = 1.;
		double muR = 1.;
		double sigma = 0.;
	};

	//! Signed incidence matrix in compressed row format, zero-based indices.
	struct Incidence
	{
		size_t columns = 0;
		std::vector<size_t> offsets{ 0 };
		std::vector<int> column;
		std::vector<std::int8_t> sign;
		size_t rows() const { return offsets.size() - 1; }
	};

	//! All maps are U-fast. -1 denotes a constrained or excluded unknown.
	//! U and V edges share one index space (U first), E_w and H_w have separate indices.
	struct Indices
	{
		std::vector<int> eu; // nu x (nv+1)
		std::vector<int> ev; // (nu+1) x nv
		std::vector<int> ew; // (nu+1) x (nv+1)
		std::vector<int> hw; // nu x nv
	};

	struct Diagonals
	{
		std::vector<double> length, dualLength; // transverse E and Q edges
		std::vector<double> area, dualArea;     // H_w cells and E_w nodes
		std::vector<double> epsilonT, sigmaT, muT;
		std::vector<double> epsilonW, sigmaW, muW;
	};

	//! Local grid lines, cropped mask and matching plane fill. Material index 0
	//! always denotes field-free space. A material background has its own index.
	CartesianFIT2D(const std::vector<double>& u, const std::vector<double>& v,
		const std::vector<char>& mask, const std::vector<CartesianMeshFill::ItemIndex>& fill,
		const std::vector<Material>& materials, double metresPerUnit);
	CartesianFIT2D(const std::vector<double>& u, const std::vector<double>& v,
		const std::vector<char>& mask, const std::vector<CartesianMeshFill::ItemIndex>& fill,
		const std::vector<Material>& materials, double metresPerUnit, MagneticWalls pmc);

	const Indices& indices() const { return m_indices; }
	const Diagonals& diagonals() const { return m_diagonals; }
	const Incidence& gradient() const { return m_gradient; }
	const Incidence& curl() const { return m_curl; }
	//! Signed dual-edge circulation for each connected PEC boundary, exterior first.
	const Incidence& conductorLoops() const { return m_conductorLoops; }

	// Same vacuum constants as FITTDService.
	static constexpr double epsilon0 = 8.854187817E-12;
	static constexpr double mu0 = 1.256637061E-6;

private:
	Indices m_indices;
	Diagonals m_diagonals;
	Incidence m_gradient, m_curl, m_conductorLoops;
};
