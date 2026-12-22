// @otlicense
// File: PortModeSolverTest.cpp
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

#include "OTPortModeSolver/PortModeSolver.h"
#include "OTCartesianMesh/CartesianFIT2D.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
	using FIT = CartesianFIT2D;
	using Fill = std::vector<CartesianMeshFill::ItemIndex>;
	const double pi = std::acos(-1.);
	const double c0 = 1. / std::sqrt(FIT::epsilon0 * FIT::mu0);

	std::vector<double> lines(int n, double width, double start = 0.)
	{
		std::vector<double> grid;
		for (int i = 0; i <= n; ++i) grid.push_back(start + width * i / n);
		return grid;
	}

	FIT rectangle(int nx, int ny, double a, double b)
	{
		return FIT(lines(nx, a), lines(ny, b), std::vector<char>(nx * ny, 1),
			Fill(nx * ny, 1), { {}, {} }, 1.);
	}

	double squared(double x) { return x * x; }
}

TEST(PortModeSolver, ParallelPlatesWithMagneticSideWalls)
{
	const double width = .008, height = .002, f = 2.e9;
	for (bool rotate : { false, true })
	{
		const FIT fit(lines(12, rotate ? height : width), lines(10, rotate ? width : height),
			std::vector<char>(120, 1), Fill(120, 1), { {}, { false, 4. } }, 1.,
			{ !rotate, !rotate, rotate, rotate });
		ASSERT_EQ(fit.conductorLoops().rows(), 2u);
		const auto mode = PortModeSolver::solve(fit, f, 1).front();
		EXPECT_NEAR(mode.beta.real(), 4. * pi * f / c0, 1.e-6);
		ASSERT_TRUE(mode.lineImpedance);
		EXPECT_NEAR(*mode.lineImpedance, std::sqrt(FIT::mu0 / (4. * FIT::epsilon0)) * height / width, 1.e-6);
	}
}

TEST(PortModeSolver, WR90AboveAndBelowCutoff)
{
	const int nx = 32, ny = 16;
	const double a = 0.02286, b = 0.01016, f = 10.e9;
	const FIT fit = rectangle(nx, ny, a, b);
	const auto modes = PortModeSolver::solve(fit, f, 3);
	ASSERT_EQ(modes.size(), 3u);
	const double k02 = squared(2. * pi * f / c0);
	const int m[] = { 1, 2, 0 }, n[] = { 0, 0, 1 };
	for (int i = 0; i < 3; ++i)
	{
		const auto& mode = modes[i];
		const double exact = k02 - squared(m[i] * pi / a) - squared(n[i] * pi / b);
		const double discrete = k02 - squared(2. * nx / a * std::sin(m[i] * pi / (2 * nx)))
			- squared(2. * ny / b * std::sin(n[i] * pi / (2 * ny)));
		std::cout << "TE" << m[i] << n[i] << " beta^2 = " << mode.betaSquared << ", discrete = " << discrete
			<< ", analytical = " << exact << ", residual = " << mode.residual << std::endl;
		EXPECT_NEAR(mode.betaSquared, discrete, 1.e-8 * k02);
		EXPECT_NEAR(mode.betaSquared, exact, 0.01 * std::abs(exact));
		EXPECT_LT(mode.residual, 1.e-9);
		EXPECT_NEAR(std::abs(mode.power()), 1., 1.e-10);
		if (i == 0)
		{
			EXPECT_GT(mode.beta.real(), 0.);
			EXPECT_NEAR(mode.power().real(), 1., 1.e-10);
		}
		else
		{
			EXPECT_LT(mode.beta.imag(), 0.);
			EXPECT_DOUBLE_EQ(mode.power().real(), 0.);
		}
	}
	// The TE10 voltage is parallel to V and sinusoidal in U.
	const auto& first = modes.front();
	EXPECT_EQ(first.conductorCurrents.size(), 1u);
	EXPECT_FALSE(first.lineImpedance);
	const double peak = first.e[fit.indices().ev[nx / 2]];
	ASSERT_GT(peak, 0.);
	for (int edge : fit.indices().eu)
		if (edge >= 0) EXPECT_NEAR(first.e[edge] / peak, 0., 1.e-7);
	for (int j = 0; j < ny; ++j)
		for (int i = 1; i < nx; ++i)
			EXPECT_NEAR(first.e[fit.indices().ev[i + j * (nx + 1)]] / peak, std::sin(i * pi / nx), 1.e-7);
}

TEST(PortModeSolver, SquareGuideRetainsBothPolarizations)
{
	const auto fit = rectangle(12, 12, 0.02, 0.02);
	const auto modes = PortModeSolver::solve(fit, 12.e9, 2);
	ASSERT_EQ(modes.size(), 2u);
	EXPECT_NEAR(modes[0].betaSquared, modes[1].betaSquared, 1.e-5);
	double overlap = 0.;
	for (size_t i = 0; i < modes[0].e.size(); ++i)
		overlap += modes[0].e[i] * modes[1].q[i].real();
	EXPECT_NEAR(overlap, 0., 1.e-7);
}

static double coaxImpedanceError(int n, double outer = 0.003, double er = 2.25, double f = 2.e9)
{
	const double inner = 0.001;
	const auto grid = lines(n, 2. * outer, -outer);
	std::vector<char> mask(n * n, 1);
	Fill cells(n * n, 1);
	for (int j = 0; j < n; ++j)
		for (int i = 0; i < n; ++i)
		{
			const double r = std::hypot(0.5 * (grid[i] + grid[i + 1]), 0.5 * (grid[j] + grid[j + 1]));
			if (r < inner) cells[i + n * j] = 2;
			if (r > outer) mask[i + n * j] = 0;
		}
	const FIT fit(grid, grid, mask, cells, { {}, { false, er }, { true } }, 1.);
	const auto mode = PortModeSolver::solve(fit, f, 1).front();
	const double beta = 2. * pi * f * std::sqrt(er) / c0;
	EXPECT_NEAR(mode.beta.real(), beta, 1.e-8 * beta);
	// A homogeneous TEM line satisfies beta Q = omega M_e E on every edge.
	double error = 0., norm = 0.;
	for (size_t i = 0; i < mode.e.size(); ++i)
	{
		const double exact = 2. * pi * f * fit.diagonals().epsilonT[i] * mode.e[i] / beta;
		error += std::norm(mode.q[i] - exact);
		norm += squared(exact);
	}
	std::cout << "Coax f=" << f << " relative Q error=" << std::sqrt(error / norm) << std::endl;
	EXPECT_LT(std::sqrt(error / norm), 1.e-3);
	EXPECT_NEAR(mode.power().real(), 1., 1.e-10);
	double voltage = 0.;
	for (int i = n / 2; i < n; ++i)
	{
		const int edge = fit.indices().eu[i + n * (n / 2)];
		if (edge >= 0) voltage += mode.e[edge];
	}
	EXPECT_EQ(mode.conductorCurrents.size(), 2u);
	if (mode.conductorCurrents.size() == 2)
		EXPECT_LT(std::abs(mode.conductorCurrents[0] + mode.conductorCurrents[1]), 1.e-8);
	EXPECT_TRUE(mode.lineImpedance.has_value());
	const double impedance = mode.lineImpedance.value_or(0.);
	EXPECT_NEAR(impedance, squared(voltage) / (2. * mode.power().real()), 1.e-6 * impedance);
	const double analytical = std::sqrt(FIT::mu0 / (er * FIT::epsilon0)) * std::log(outer / inner) / (2. * pi);
	std::cout << n << "x" << n << " TEM beta = " << mode.beta.real() << ", analytical = " << beta << ", residual = " << mode.residual
		<< ", Z = " << impedance << ", analytical Z = " << analytical << std::endl;
	EXPECT_NEAR(impedance, analytical, 0.03 * analytical);
	double maxE = 0., maxH = 0.;
	for (auto value : mode.ew) maxE = std::max(maxE, std::abs(value));
	for (auto value : mode.hw) maxH = std::max(maxH, std::abs(value));
	EXPECT_LT(maxE, 1.e-4);
	EXPECT_LT(maxH, 1.e-6);
	return std::abs(impedance / analytical - 1.);
}

TEST(PortModeSolver, LowFrequencyCoax)
{
	for (double f : { 1.e9, 1.e8, 1.e7, 1.e6 })
		coaxImpedanceError(144, 0.003, 2.25, f);
	// At 100 kHz beta alone can appear exact even when Q is inaccurate.
	try
	{
		coaxImpedanceError(144, 0.003, 2.25, 1.e5);
		FAIL() << "Expected rejection of an inaccurate TEM field";
	}
	catch (const std::runtime_error& error)
	{
		EXPECT_NE(std::string(error.what()).find("field accuracy"), std::string::npos) << error.what();
	}
}

TEST(PortModeSolver, DielectricCoaxTEM)
{
	coaxImpedanceError(144, 0.0023, 1.);
	coaxImpedanceError(144, 0.0035, 1.);
	coaxImpedanceError(144, 0.0033, 2.04);
	const double coarse = coaxImpedanceError(72);
	const double fine = coaxImpedanceError(144);
	EXPECT_LT(fine, coarse);
	EXPECT_LT(fine, 0.02);
}

// Dimensions in mm. The lower PEC wall is the ground plane. Grade the
// mesh away from the strip edges without moving the material interfaces.
static double microstrip(double width, double er, int refinement, double clearance, double frequency = 3.e9)
{
	const double thickness = 0.035;
	auto graded = [refinement](double span) {
		std::vector<double> points{ 0. };
		const double first = refinement == 1 ? 0.028 : 0.035 / refinement;
		for (double step = first; points.back() + 1.5 * step < span; step *= 1. + 0.25 / refinement)
			points.push_back(points.back() + step);
		points.push_back(span);
		return points;
	};
	const auto side = graded(clearance), half = graded(width / 2.), substrate = graded(1.);
	std::vector<double> x, y;
	for (auto i = side.rbegin(); i != side.rend(); ++i) x.push_back(-width / 2. - *i);
	for (size_t i = 1; i < half.size(); ++i) x.push_back(-width / 2. + half[i]);
	for (size_t i = x.size() - 1; i > 0; --i) x.push_back(-x[i - 1]);
	for (auto i = substrate.rbegin(); i != substrate.rend(); ++i) y.push_back(1. - *i);
	for (int i = 1; i < refinement; ++i) y.push_back(1. + thickness * i / refinement);
	for (double v : side) y.push_back(1. + thickness + v);
	const size_t nx = x.size() - 1, ny = y.size() - 1;
	Fill cells(nx * ny, 1);
	for (size_t j = 0; j < ny; ++j)
		for (size_t i = 0; i < nx; ++i)
		{
			if (y[j] < 1.) cells[i + nx * j] = 2;
			else if (y[j] < 1. + thickness && x[i] >= -width / 2. && x[i + 1] <= width / 2.)
				cells[i + nx * j] = 3;
		}
	const FIT fit(x, y, std::vector<char>(cells.size(), 1), cells, { {}, {}, { false, er }, { true } }, 0.001);
	const auto mode = PortModeSolver::solve(fit, frequency, 1).front();
	if (frequency >= 1.e9) EXPECT_LT(mode.residual, 1.e-9);
	else EXPECT_LT(mode.residual, 1.e-3);
	EXPECT_EQ(mode.conductorCurrents.size(), 2u);
	EXPECT_TRUE(mode.lineImpedance.has_value());
	const double z = mode.lineImpedance.value_or(0.);
	std::cout << "Microstrip f=" << frequency << " w=" << width << " er=" << er << " clearance=" << clearance
		<< " grid=" << nx << "x" << ny << " Zpi=" << z << " residual=" << mode.residual << std::endl;
	return z;
}

TEST(PortModeSolver, LowFrequencyMicrostrip)
{
	for (int refinement : { 1, 2, 3 })
	{
		const double reference = microstrip(0.5, 4.4, refinement, 20., 1.e9);
		EXPECT_NEAR(reference, 92.6248, 0.02 * 92.6248);
		for (double f : { 3.e8, 1.e8, 1.e7, 1.e6 })
			EXPECT_NEAR(microstrip(0.5, 4.4, refinement, 20., f), reference, 0.05);
	}
}

TEST(PortModeSolver, MicrostripQuasiTEM)
{
	// Hammerstad & Jensen (1980), quasi-static with finite thickness
	// correction, h = 1 mm, t = 35 um, unbounded air above the substrate.
	struct Case { double width, er, reference; };
	for (const Case c : { Case{ 0.5, 4.4, 92.6248 }, { 1., 4.4, 69.6357 }, { 2., 4.4, 48.0741 },
		{ 4., 4.4, 30.3530 }, { 3., 2.2, 50.3456 }, { 1., 9.8, 48.4564 } })
	{
		EXPECT_NEAR(microstrip(c.width, c.er, 1, 20., 1.e9), c.reference, 0.02 * c.reference);
		EXPECT_NEAR(microstrip(c.width, c.er, 2, 20., 1.e7), c.reference, 0.02 * c.reference);
		EXPECT_NEAR(microstrip(c.width, c.er, 2, 20., 1.e9), c.reference, 0.02 * c.reference);
		EXPECT_NEAR(microstrip(c.width, c.er, 2, 20.), c.reference, 0.02 * c.reference);
	}
	const double fine = microstrip(2., 4.4, 3, 20.);
	EXPECT_NEAR(microstrip(2., 4.4, 1, 20.), fine, 0.02 * fine);
	EXPECT_NEAR(microstrip(2., 4.4, 3, 10.), fine, 0.01 * fine);
}

TEST(PortModeSolver, LineImpedanceRequiresTwoConductorsAndFundamentalMode)
{
	const auto grid = lines(20, 0.006);
	Fill cells(400, 1);
	for (int j = 0; j < 20; ++j)
		for (int i = 0; i < 20; ++i)
			if (i >= 7 && i < 13 && j >= 7 && j < 13) cells[i + 20 * j] = 2;
			else if (j < 10) cells[i + 20 * j] = 3;
	auto solve = [&](double frequency) {
		const FIT fit(grid, grid, std::vector<char>(400, 1), cells, { {}, {}, { true }, { false, 2.25 } }, 1.);
		return PortModeSolver::solve(fit, frequency, 2);
	};
	const auto quasiTEM = solve(2.e9);
	EXPECT_TRUE(quasiTEM.front().lineImpedance);
	for (auto& cell : cells) if (cell == 3) cell = 1;
	const auto high = solve(40.e9);
	ASSERT_EQ(high.size(), 2u);
	EXPECT_GT(high[1].betaSquared, 0.);
	EXPECT_TRUE(high[0].lineImpedance);
	EXPECT_FALSE(high[1].lineImpedance);
	cells[3 + 20 * 10] = 2;
	for (const auto& mode : solve(2.e9))
	{
		EXPECT_EQ(mode.conductorCurrents.size(), 3u);
		EXPECT_FALSE(mode.lineImpedance);
	}
}

TEST(PortModeSolver, PartiallyFilledGuideSatisfiesBothTransverseMaxwellEquations)
{
	// Exercise the nonsymmetric operator, both longitudinal fields and SI scaling.
	const double f = 13.e9, omega = 2. * pi * f;
	Fill cells(12 * 8, 1);
	for (int j = 0; j < 5; ++j)
		for (int i = 0; i < 7; ++i) cells[i + 12 * j] = 2;
	const FIT fit(lines(12, 21.), { 0, 1, 2, 4, 5, 6, 8, 9, 10 }, std::vector<char>(cells.size(), 1),
		cells, { {}, {}, { false, 2.4, 1.2 } }, 0.001);
	const auto mode = PortModeSolver::solve(fit, f, 1).front();
	const auto& d = fit.diagonals();
	const auto& c = fit.curl();
	const auto& g = fit.gradient();
	using Complex = std::complex<double>;
	const Complex j(0., 1.);
	std::vector<Complex> ct(mode.e.size());
	for (size_t r = 0; r < c.rows(); ++r)
		for (size_t i = c.offsets[r]; i < c.offsets[r + 1]; ++i)
			ct[c.column[i]] += double(c.sign[i]) * mode.hw[r];
	double errE = 0., normE = 0., errQ = 0., normQ = 0.;
	for (size_t r = 0; r < g.rows(); ++r)
	{
		Complex grad = 0.;
		for (size_t i = g.offsets[r]; i < g.offsets[r + 1]; ++i)
			grad += double(g.sign[i]) * mode.ew[g.column[i]];
		const Complex e = mode.beta * mode.e[r], q = mode.beta * mode.q[r];
		errE += std::norm(e - j * grad - omega * d.muT[r] * mode.q[r]);
		errQ += std::norm(q - j * ct[r] - omega * d.epsilonT[r] * mode.e[r]);
		normE += std::norm(e);
		normQ += std::norm(q);
	}
	EXPECT_LT(std::sqrt(errE / normE), 1.e-8);
	EXPECT_LT(std::sqrt(errQ / normQ), 1.e-8);
}

TEST(PortModeSolver, InvalidInputsAndCutoff)
{
	const auto fit = rectangle(2, 1, 0.02, 0.01);
	EXPECT_THROW(PortModeSolver::solve(fit, 0., 1), std::invalid_argument);
	EXPECT_THROW(PortModeSolver::solve(fit, 10.e9, 2), std::invalid_argument);
	EXPECT_THROW(PortModeSolver::solve(fit, c0 * std::sqrt(2.) / (0.02 * pi), 1), std::domain_error);
	const FIT lossy({ 0, 1, 2 }, { 0, 1 }, { 1, 1 }, { 1, 1 }, { {}, { false, 1., 1., 1. } }, 1.);
	EXPECT_THROW(PortModeSolver::solve(lossy, 10.e9, 1), std::invalid_argument);
}
