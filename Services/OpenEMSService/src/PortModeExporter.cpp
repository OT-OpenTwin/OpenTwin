// @otlicense
// File: PortModeExporter.cpp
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

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace
{
	std::vector<double> staggered(const std::vector<double>& lines)
	{
		std::vector<double> result;
		for (size_t i = 1; i < lines.size(); ++i)
		{
			result.push_back(lines[i - 1]);
			result.push_back(0.5 * (lines[i - 1] + lines[i]));
		}
		result.push_back(lines.back());
		return result;
	}
}

void GeneralPort::writePort(const Section& section, const CartesianFIT2D& fit, const PortModeSolver::Mode& mode, double frequencyHz,
	int number, const std::string& directory, std::ostream& command)
{
	const std::string name = "port_" + std::to_string(number) + "_mode_1";
	if (!(frequencyHz > 0.) || !std::isfinite(frequencyHz))
		throw std::runtime_error(name + ": invalid mode frequency.");
	if (!(mode.betaSquared > 0.))
		throw std::runtime_error(name + ": first mode is below cutoff at the selected mode frequency.");

	const auto x = staggered(section.u), y = staggered(section.v);
	const size_t nu = section.u.size() - 1, nv = section.v.size() - 1;
	const auto& id = fit.indices();
	// Match the analytical TE10 convention (negative E_v). WaveguidePort already
	// applies the propagation sign to the H probe, so always export for +w.
	// A symmetric coax has several equally strong edges of opposite sign.
	// Resolve ties in fixed grid order, independently of eigensolver roundoff.
	double peak = 0.;
	for (double e : mode.e) peak = std::max(peak, std::abs(e));
	const auto anchor = std::find_if(mode.e.begin(), mode.e.end(),
		[peak](double e) { return std::abs(e) >= peak * (1. - 1.e-6); });
	const bool alongV = std::find(id.ev.begin(), id.ev.end(), anchor - mode.e.begin()) != id.ev.end();
	const double sign = std::copysign(1., *anchor) * (alongV ? -1. : 1.);

	std::ofstream out(std::filesystem::path(directory) / (name + ".bin"), std::ios::binary);
	out.exceptions(std::ios::badbit | std::ios::failbit);
	auto write = [&](const std::vector<double>& values) {
		out.write(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(double));
	};
	write(x);
	write(y);
	// Each pair E_u/H_v or E_v/-H_u shares a native FIT sample. Preserve it
	// exactly and interpolate only the missing locations on the combined grid.
	for (bool electric : { true, false })
	{
		for (bool first : { true, false })
		{
			const bool alongU = electric == first;
			const auto& edges = alongU ? id.eu : id.ev;
			const auto& lines = alongU ? x : y;
			const size_t n = alongU ? nu : nv, m = alongU ? nv : nu;
			std::vector<double> values(x.size() * y.size(), 0.);
			auto value = [&](size_t i, size_t j) -> double& {
				return values[alongU ? i * y.size() + j : j * y.size() + i];
			};
			for (size_t j = 0; j <= m; ++j)
			{
				auto edge = [&](size_t i) { return edges[alongU ? i + nu * j : j + (nu + 1) * i]; };
				for (size_t i = 0; i < n; ++i)
				{
					const int e = edge(i);
					if (e < 0) continue;
					const double component = edgeField(fit, mode, e, electric).real();
					value(2*i+1, 2*j) = (!electric && first ? -sign : sign) * component;
				}
				for (size_t i = 0; i <= n; ++i)
				{
					const bool left = i && edge(i - 1) >= 0, right = i < n && edge(i) >= 0;
					const size_t k = 2*i;
					if (left && right)
					{
						const double t = (lines[k] - lines[k-1]) / (lines[k+1] - lines[k-1]);
						value(k, 2*j) = (1.-t) * value(k-1, 2*j) + t * value(k+1, 2*j);
					}
					else if (left || right)
						value(k, 2*j) = value(left ? k-1 : k+1, 2*j);
				}
			}
			for (size_t j = 0; j < m; ++j)
				for (size_t i = 0; i < n; ++i)
				{
					if (id.hw[alongU ? i + nu*j : j + nu*i] < 0) continue;
					for (size_t k = 2*i; k <= 2*i+2; ++k)
						value(k, 2*j+1) = 0.5 * (value(k, 2*j) + value(k, 2*j+2));
				}
			write(values);
		}
	}
	out.close();

	const int w = section.plane.normal, u = (w + 1) % 3, v = (w + 2) % 3;
	std::array<double, 3> start{}, stop{};
	start[w] = section.excitationPosition.value_or(section.mask.getPlanePosition());
	stop[w] = section.measurementPosition;
	start[u] = x.front();
	stop[u] = x.back();
	start[v] = y.front();
	stop[v] = y.back();
	// Field impedance, not the terminal voltage/current ratio of a TEM line.
	const auto& metric = fit.diagonals();
	double e2 = 0., h2 = 0.;
	for (size_t i = 0; i < mode.e.size(); ++i)
	{
		const double ratio = metric.dualLength[i] / metric.length[i];
		e2 += mode.e[i] * mode.e[i] * ratio;
		h2 += std::norm(mode.q[i]) / ratio;
	}
	const double impedance = std::sqrt(e2 / h2);
	const auto firstCell = std::find(id.hw.begin(), id.hw.end(), 0) - id.hw.begin();
	const auto& material = section.materials.at(section.cells.at(firstCell));
	bool homogeneous = true;
	for (size_t i = 0; i < id.hw.size(); ++i)
	{
		if (id.hw[i] < 0) continue;
		const auto& m = section.materials.at(section.cells[i]);
		if (m.epsilon != material.epsilon || m.mu != material.mu) homogeneous = false;
	}
	const double k = 2. * std::acos(-1.) * frequencyHz *
		std::sqrt(CartesianFIT2D::epsilon0 * CartesianFIT2D::mu0 * material.epsilon * material.mu);
	const double kc2 = k * k - mode.betaSquared;
	const bool tem = std::abs(kc2) < 1.e-8 * k * k;
	const double kc = homogeneous && !tem ? std::sqrt(std::max(0., kc2)) : 0.;
	const double eta = std::sqrt(CartesianFIT2D::mu0 * material.mu / (CartesianFIT2D::epsilon0 * material.epsilon));
	const char* kind = !homogeneous ? "fixed" : tem ? "TEM" : impedance > eta ? "TE" : "TM";
	command << "\nimport h5py\n"
		<< "profile = Path(Sim_Path) / '" << name << "'\n"
		<< "nx, ny = " << x.size() << ", " << y.size() << "\n"
		<< R"PY(with profile.with_suffix('.bin').open('rb') as raw:
    x_mode = np.fromfile(raw, dtype=np.float64, count=nx)
    y_mode = np.fromfile(raw, dtype=np.float64, count=ny)
    for field in ('E', 'H'):
        with h5py.File(str(profile) + '_' + field + '.h5', 'w') as f:
            f.attrs['Version'] = np.float64(1.)
            f['x'], f['y'] = x_mode, y_mode
            for component in ('Vx', 'Vy'):
                f[component] = np.fromfile(raw, dtype=np.float64, count=nx*ny).reshape(nx, ny)
)PY"
		// WaveguidePort copies stop[w] into an array inferred from start. Integer
		// literals would truncate fractional measurement planes to whole units.
		<< "ports[" << number << "] = GeneralWaveguidePort(CSX, " << number << ", np.array(["
		<< start[0] << ", " << start[1] << ", " << start[2] << "], dtype=float), np.array(["
		<< stop[0] << ", " << stop[1] << ", " << stop[2] << "], dtype=float), '" << "xyz"[w]
		<< "', None, None, " << kc << ", excite=1, E_WG_file=str(profile)+'_E.h5', H_WG_file=str(profile)+'_H.h5')\n"
		<< "ports[" << number << "].calibrate(" << frequencyHz << ", " << mode.beta.real() << ", "
		<< impedance << ", '" << kind << "'";
	if (mode.lineImpedance) command << ", line_impedance=" << *mode.lineImpedance;
	command << ")\n";
}
