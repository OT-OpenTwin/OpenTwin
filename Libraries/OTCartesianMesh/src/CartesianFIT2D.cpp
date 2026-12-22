// @otlicense
// File: CartesianFIT2D.cpp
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

#include "OTCartesianMesh/CartesianFIT2D.h"

#include <climits>
#include <cmath>
#include <stdexcept>

namespace
{
	std::vector<double> widths(const std::vector<double>& lines, double scale)
	{
		std::vector<double> result(lines.size() - 1);
		for (size_t i = 0; i < result.size(); ++i)
		{
			result[i] = (lines[i + 1] - lines[i]) * scale;
			if (!std::isfinite(result[i]) || result[i] <= 0.)
				throw std::invalid_argument("FIT grid lines must be finite and strictly increasing");
		}
		return result;
	}

	void add(CartesianFIT2D::Incidence& matrix, int column, std::int8_t sign)
	{
		if (column < 0) return;
		matrix.column.push_back(column);
		matrix.sign.push_back(sign);
	}
}

CartesianFIT2D::CartesianFIT2D(const std::vector<double>& u, const std::vector<double>& v,
	const std::vector<char>& mask, const std::vector<CartesianMeshFill::ItemIndex>& fill,
	const std::vector<Material>& materials, double metresPerUnit)
	: CartesianFIT2D(u, v, mask, fill, materials, metresPerUnit, {})
{
}

CartesianFIT2D::CartesianFIT2D(const std::vector<double>& u, const std::vector<double>& v,
	const std::vector<char>& mask, const std::vector<CartesianMeshFill::ItemIndex>& fill,
	const std::vector<Material>& materials, double metresPerUnit, MagneticWalls pmc)
{
	if (u.size() < 2 || v.size() < 2 || !(metresPerUnit > 0.))
		throw std::invalid_argument("Invalid FIT section dimensions or length scale");
	const size_t nu = u.size() - 1, nv = v.size() - 1;
	if (nu > INT_MAX / 2 / nv) throw std::overflow_error("FIT section exceeds index range");
	if (mask.size() != nu * nv || fill.size() != mask.size())
		throw std::invalid_argument("FIT mask and fill must match the local grid");
	const auto du = widths(u, metresPerUnit);
	const auto dv = widths(v, metresPerUnit);
	auto& index = m_indices;
	auto& d = m_diagonals;
	index.hw.assign(nu * nv, -1);
	index.ew.assign((nu + 1) * (nv + 1), -1);
	index.eu.assign(nu * (nv + 1), -1);
	index.ev.assign((nu + 1) * nv, -1);

	// Each active cell has one longitudinal magnetic field at its centre.
	for (size_t j = 0; j < nv; ++j)
	{
		for (size_t i = 0; i < nu; ++i)
		{
			const size_t k = i + nu * j;
			if (!mask[k] || !fill[k]) continue;
			if (fill[k] >= materials.size()) throw std::invalid_argument("Unknown FIT material index");
			const auto& m = materials[fill[k]];
			if (m.pec) continue;
			if (!std::isfinite(m.epsilonR) || !std::isfinite(m.sigma) || !std::isfinite(m.muR) || m.muR <= 0.)
				throw std::invalid_argument("Invalid FIT material parameters");
			index.hw[k] = static_cast<int>(d.area.size());
			d.area.push_back(du[i] * dv[j]);
			d.muW.push_back(mu0 * m.muR * d.area.back());
		}
	}

	// At a PMC wall the dual cell ends on the wall (half area, or
	// quarter area at two PMC walls). Any incident PEC still fixes E_w.
	const size_t uBegin = pmc.uMin ? 0 : 1, uEnd = pmc.uMax ? nu + 1 : nu;
	const size_t vBegin = pmc.vMin ? 0 : 1, vEnd = pmc.vMax ? nv + 1 : nv;
	for (size_t j = vBegin; j < vEnd; ++j)
	{
		for (size_t i = uBegin; i < uEnd; ++i)
		{
			double area = 0., epsilon = 0., sigma = 0.;
			bool pec = false;
			for (size_t y = j ? j - 1 : 0; y <= j && y < nv; ++y)
			for (size_t x = i ? i - 1 : 0; x <= i && x < nu; ++x)
			{
				const size_t cell = x + nu * y;
				if (index.hw[cell] < 0)
				{
					pec = true;
					continue;
				}
				const auto& m = materials[fill[cell]];
				const double quarter = 0.25 * d.area[index.hw[cell]];
				area += quarter;
				epsilon += quarter * m.epsilonR;
				sigma += quarter * m.sigma;
			}
			if (pec) continue;
			index.ew[i + (nu + 1) * j] = static_cast<int>(d.dualArea.size());
			d.dualArea.push_back(area);
			d.epsilonW.push_back(epsilon0 * epsilon);
			d.sigmaW.push_back(sigma);
		}
	}

	// At PMC the missing cell contributes zero width to the dual edge,
	// hence its permeability is harmonic along the dual edge.
	m_gradient.columns = d.dualArea.size();
	auto edge = [&](int& id, size_t start, size_t end, size_t left, size_t right,
		double length, double a, double b)
	{
		if (index.hw[left] < 0 || index.hw[right] < 0) return;
		const auto& l = materials[fill[left]];
		const auto& r = materials[fill[right]];
		id = static_cast<int>(d.length.size());
		d.length.push_back(length);
		d.dualLength.push_back(0.5 * (a + b));
		d.epsilonT.push_back(epsilon0 * (a * l.epsilonR + b * r.epsilonR) / (2. * length));
		d.sigmaT.push_back((a * l.sigma + b * r.sigma) / (2. * length));
		d.muT.push_back(mu0 * 2. * length / (a / l.muR + b / r.muR));
		add(m_gradient, index.ew[start], -1);
		add(m_gradient, index.ew[end], 1);
		m_gradient.offsets.push_back(m_gradient.column.size());
	};
	for (size_t j = vBegin; j < vEnd; ++j)
	{
		for (size_t i = 0; i < nu; ++i)
		{
			const size_t k = i + j * nu, p = k + j;
			edge(index.eu[k], p, p + 1, j ? k - nu : k, j < nv ? k : k - nu,
				du[i], j ? dv[j - 1] : 0., j < nv ? dv[j] : 0.);
		}
	}
	for (size_t j = 0; j < nv; ++j)
	{
		for (size_t i = uBegin; i < uEnd; ++i)
		{
			const size_t k = i + j * nu, p = k + j;
			edge(index.ev[p], p, p + nu + 1, i ? k - 1 : k, i < nu ? k : k - 1,
				dv[j], i ? du[i - 1] : 0., i < nu ? du[i] : 0.);
		}
	}

	// A constrained transverse edge joins equipotential PEC nodes. This
	// includes the implicit wall of the port mask and field-free cells.
	// Sum the dual loops of connected nodes. With Q=(H_v,-H_u), an
	// outgoing primal edge contributes +Q and an incoming edge -Q.
	m_conductorLoops.columns = d.length.size();
	std::vector<char> visited(index.ew.size(), false);
	std::vector<size_t> pending;
	for (size_t seed = 0; seed < index.ew.size(); ++seed)
	{
		if (index.ew[seed] >= 0 || visited[seed]) continue;
		visited[seed] = true;
		pending.push_back(seed);
		auto visit = [&](size_t neighbour, int edge, std::int8_t sign)
		{
			if (edge >= 0) add(m_conductorLoops, edge, sign);
			else if (!visited[neighbour])
			{
				visited[neighbour] = true;
				pending.push_back(neighbour);
			}
		};
		while (!pending.empty())
		{
			const size_t p = pending.back();
			pending.pop_back();
			const size_t i = p % (nu + 1), j = p / (nu + 1);
			if (i > 0) visit(p - 1, index.eu[p - j - 1], -1);
			if (i < nu) visit(p + 1, index.eu[p - j], 1);
			if (j > 0) visit(p - (nu + 1), index.ev[p - (nu + 1)], -1);
			if (j < nv) visit(p + (nu + 1), index.ev[p], 1);
		}
		m_conductorLoops.offsets.push_back(m_conductorLoops.column.size());
	}

	// Positive circulation around each active cell, with constrained edges omitted.
	m_curl.columns = d.length.size();
	for (size_t j = 0; j < nv; ++j)
	{
		for (size_t i = 0; i < nu; ++i)
		{
			const size_t k = i + j * nu, p = k + j;
			if (index.hw[k] < 0) continue;
			add(m_curl, index.eu[k], 1);
			add(m_curl, index.ev[p + 1], 1);
			add(m_curl, index.eu[k + nu], -1);
			add(m_curl, index.ev[p], -1);
			m_curl.offsets.push_back(m_curl.column.size());
		}
	}
}
