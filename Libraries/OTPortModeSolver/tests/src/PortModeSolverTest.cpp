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

static double coaxImpedanceError(int n)
{
	const double inner = 0.001, outer = 0.003, er = 2.25, f = 2.e9;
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
	EXPECT_NEAR(mode.power().real(), 1., 1.e-10);
	double voltage = 0.;
	for (int i = n / 2; i < n; ++i)
	{
		const int edge = fit.indices().eu[i + n * (n / 2)];
		if (edge >= 0) voltage += mode.e[edge];
	}
	const double impedance = squared(voltage) / (2. * mode.power().real());
	const double analytical = std::sqrt(FIT::mu0 / (er * FIT::epsilon0)) * std::log(outer / inner) / (2. * pi);
	std::cout << n << "x" << n << " TEM beta = " << mode.beta.real() << ", analytical = " << beta << ", residual = " << mode.residual
		<< ", Z = " << impedance << ", analytical Z = " << analytical << std::endl;
	EXPECT_NEAR(impedance, analytical, 0.05 * analytical);
	double maxE = 0., maxH = 0.;
	for (auto value : mode.ew) maxE = std::max(maxE, std::abs(value));
	for (auto value : mode.hw) maxH = std::max(maxH, std::abs(value));
	EXPECT_LT(maxE, 1.e-4);
	EXPECT_LT(maxH, 1.e-6);
	return std::abs(impedance / analytical - 1.);
}

TEST(PortModeSolver, DielectricCoaxTEM)
{
	const double coarse = coaxImpedanceError(72);
	const double fine = coaxImpedanceError(144);
	EXPECT_LT(fine, coarse);
	EXPECT_LT(fine, 0.02);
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
