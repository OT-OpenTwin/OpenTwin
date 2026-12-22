// @otlicense
// File: PortModeFields.cpp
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

#include "PortModeFields.h"

#include <array>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

CartesianFIT2D GeneralPort::makeFit(const Section& section, double metresPerUnit)
{
	std::vector<CartesianFIT2D::Material> materials;
	for (const auto& m : section.materials)
		materials.push_back({ m.pec, m.epsilon, m.mu, m.conductivity });
	return CartesianFIT2D(section.u, section.v, section.mask.getMask(), section.cells, materials, metresPerUnit, section.pmc);
}

std::complex<double> GeneralPort::edgeField(const CartesianFIT2D& fit, const PortModeSolver::Mode& mode, int edge, bool electric)
{
	if (edge < 0) return 0.;
	const auto& metric = fit.diagonals();
	return electric ? mode.e.at(edge) / metric.length[edge] : mode.q.at(edge) / metric.dualLength[edge];
}

GeneralPort::FieldData GeneralPort::makeField(const Section& section, const CartesianFIT2D& fit,
	const PortModeSolver::Mode& mode, bool electric)
{
	using Complex = std::complex<double>;
	const auto& id = fit.indices();
	const size_t nu = section.u.size() - 1, nv = section.v.size() - 1;
	const int w = section.plane.normal, u = (w + 1) % 3, v = (w + 2) % 3;
	const double direction = section.plane.positive ? 1. : -1.;
	const std::vector<double> position{ section.mask.getPlanePosition() };
	const std::vector<double>* lines[3];
	lines[u] = &section.u;
	lines[v] = &section.v;
	lines[w] = &position;

	// Use project coordinates and unit geometric scale. Values are already SI.
	std::ostringstream extent, magnitude, phase, active, tail;
	extent.imbue(std::locale::classic());
	tail.imbue(std::locale::classic());
	tail << std::setprecision(17);
	active.imbue(std::locale::classic());
	extent << "0 " << lines[0]->size() - 1 << " 0 " << lines[1]->size() - 1 << " 0 " << lines[2]->size() - 1;
	const char* name = electric ? "E" : "H";
	for (auto out : { &magnitude, &phase })
	{
		out->imbue(std::locale::classic());
		*out << std::setprecision(12)
			<< "<VTKFile type=\"RectilinearGrid\" version=\"1.0\" byte_order=\"LittleEndian\">"
			<< "<RectilinearGrid WholeExtent=\"" << extent.str() << "\"><Piece Extent=\"" << extent.str()
			<< "\"><CellData Vectors=\"" << name << "\"><DataArray type=\"Float64\" Name=\"" << name
			<< "\" NumberOfComponents=\"3\" format=\"ascii\">";
	}

	auto edge = [&](int e) { return edgeField(fit, mode, e, electric); };
	auto longitudinal = [&](int e) -> Complex { return e < 0 ? Complex{} : mode.ew.at(e); };

	// VTK orders X fastest. For a Y-normal port V=X precedes U=Z.
	for (size_t t = 0; t < nu * nv; ++t)
	{
		const size_t i = u < v ? t % nu : t / nv;
		const size_t j = u < v ? t / nu : t % nv;
		const size_t cell = i + nu * j, p = cell + j;
		const int h = id.hw.at(cell);
		std::array<Complex, 3> vector{};
		if (h >= 0)
		{
			const Complex a = 0.5 * (edge(id.eu[cell]) + edge(id.eu[cell + nu]));
			const Complex b = 0.5 * (edge(id.ev[p]) + edge(id.ev[p + 1]));
			// Q = (H_v,-H_u). Reversal changes H_t and E_w, leaving E_t and H_w unchanged.
			if (electric)
			{
				vector[u] = a;
				vector[v] = b;
				vector[w] = 0.25 * direction * (longitudinal(id.ew[p]) + longitudinal(id.ew[p + 1])
					+ longitudinal(id.ew[p + nu + 1]) + longitudinal(id.ew[p + nu + 2]));
			}
			else
			{
				vector[u] = -direction * b;
				vector[v] = direction * a;
				vector[w] = mode.hw.at(h);
			}
		}
		active << (h < 0 ? "0 " : "1 ");
		for (const auto& x : vector)
		{
			magnitude << std::abs(x) << ' ';
			phase << (x == Complex{} ? 0. : std::arg(x)) << ' ';
		}
	}
	tail << "</DataArray>";
	if (fit.curl().rows() != nu * nv)
		tail << "<DataArray type=\"UInt8\" Name=\"otActiveCell\" format=\"ascii\">" << active.str() << "</DataArray>";
	tail << "</CellData><Coordinates>";
	for (const auto axis : lines)
	{
		tail << "<DataArray type=\"Float64\" format=\"ascii\">";
		for (double x : *axis) tail << x << ' ';
		tail << "</DataArray>";
	}
	tail << "</Coordinates></Piece></RectilinearGrid></VTKFile>";
	return { magnitude.str() + tail.str(), phase.str() + tail.str() };
}
