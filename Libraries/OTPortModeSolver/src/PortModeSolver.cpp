// @otlicense
// File: PortModeSolver.cpp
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

#include <Eigen/Eigenvalues>
#include <Eigen/SparseLU>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>

namespace
{
	using Sparse = Eigen::SparseMatrix<double>;
	using Vector = Eigen::VectorXd;
	using Matrix = Eigen::MatrixXd;
	using Complex = std::complex<double>;
	using FIT = CartesianFIT2D;

	Vector diagonal(const std::vector<double>& values)
	{
		return Eigen::Map<const Vector>(values.data(), values.size());
	}

	Sparse incidence(const FIT::Incidence& matrix)
	{
		std::vector<Eigen::Triplet<double>> entries;
		entries.reserve(matrix.column.size());
		for (size_t row = 0; row < matrix.rows(); ++row)
			for (size_t i = matrix.offsets[row]; i < matrix.offsets[row + 1]; ++i)
				entries.emplace_back(static_cast<int>(row), matrix.column[i], matrix.sign[i]);
		Sparse result(matrix.rows(), matrix.columns);
		result.setFromTriplets(entries.begin(), entries.end());
		return result;
	}

	void calculateCurrents(const FIT& fit, PortModeSolver::Mode& mode, bool fundamental)
	{
		const auto& loops = fit.conductorLoops();
		for (size_t row = 0; row < loops.rows(); ++row)
		{
			Complex current{};
			for (size_t i = loops.offsets[row]; i < loops.offsets[row + 1]; ++i)
				current += static_cast<double>(loops.sign[i]) * mode.q[loops.column[i]];
			mode.conductorCurrents.push_back(current);
		}
		if (!fundamental || loops.rows() != 2 || mode.betaSquared <= 0.) return;

		// Conservative quasi-TEM guards: small net current and small axial
		// fractions of both field energies. These are not exact mode labels.
		const auto outer = mode.conductorCurrents[0], inner = mode.conductorCurrents[1];
		constexpr double maxImbalance = 0.05, maxAxialFraction = 0.05;
		if (!(std::norm(inner) > 0.) ||
			std::abs(inner + outer) > maxImbalance * (std::abs(inner) + std::abs(outer))) return;
		const auto& d = fit.diagonals();
		double et = 0., ht = 0., ew = 0., hw = 0.;
		for (size_t i = 0; i < mode.e.size(); ++i)
		{
			et += d.epsilonT[i] * mode.e[i] * mode.e[i];
			ht += d.muT[i] * std::norm(mode.q[i]);
		}
		for (size_t i = 0; i < mode.ew.size(); ++i) ew += d.epsilonW[i] * std::norm(mode.ew[i]);
		for (size_t i = 0; i < mode.hw.size(); ++i) hw += d.muW[i] * std::norm(mode.hw[i]);
		if (ew > maxAxialFraction * (et + ew) || hw > maxAxialFraction * (ht + hw)) return;

		const double impedance = 2. * mode.power().real() / std::norm(inner);
		if (std::isfinite(impedance) && impedance > 0.) mode.lineImpedance = impedance;
	}

	struct Pair
	{
		double value, residual;
		Vector e;
	};

	// Modified Gram-Schmidt with a second pass. A block start retains independent
	// vectors in repeated eigenspaces (e.g. the two fundamental square-guide modes).
	bool append(Matrix& basis, int& used, Vector v)
	{
		const double norm = v.norm();
		for (int pass = 0; pass < 2; ++pass)
			for (int i = 0; i < used; ++i)
				v -= basis.col(i).dot(v) * basis.col(i);
		if (v.norm() <= 1.e-12 * norm) return false;
		basis.col(used++) = v.normalized();
		return true;
	}

	constexpr double strictTolerance = 1.e-9;
	constexpr double fieldTolerance = 1.e-3;

	// Evaluate (K/k0^2 - lambda I)e without subtracting large assembled
	// stencil entries. Preserve the discrete curl and divergence separately.
	struct FitResidual
	{
		const Sparse& c;
		const Sparse& g;
		const Vector& mass;
		const Vector& et;
		const Vector& ew;
		const Vector& mt;
		const Vector& mw;
		double k02;

		Vector operator()(const Vector& e, double value) const
		{
			const Vector curl = c * e, div = g.transpose() * et.cwiseProduct(e);
			Vector r = (mass.array() - value * k02).matrix().cwiseProduct(e);
			r -= mt.cwiseProduct(c.transpose() * curl.cwiseQuotient(mw));
			if (ew.size()) r -= g * div.cwiseQuotient(ew);
			return r / k02;
		}
	};

	// Restarted block Arnoldi on (shift I - K/k0^2)^-1. Only the small
	// projected operator is dense. K need not be symmetric at material interfaces.
	std::vector<Pair> eigenpairs(const Sparse& k, double shift, int count, const FitResidual& evaluate)
	{
		const int n = static_cast<int>(k.rows());
		const int block = std::max(2, count);
		const int size = std::min(n, std::max(28, 4 * block + 8));
		Sparse shifted = -k;
		for (int i = 0; i < n; ++i) shifted.coeffRef(i, i) += shift;
		shifted.makeCompressed();
		Eigen::SparseLU<Sparse> lu;
		lu.compute(shifted);
		if (lu.info() != Eigen::Success) throw std::runtime_error("Port shift-invert factorization failed");

		std::mt19937 rng(1729);
		std::normal_distribution<double> random;
		Matrix basis(n, size), images(n, size);
		int used = 0;
		auto seed = [&]() {
			if (!append(basis, used, Vector::NullaryExpr(n, [&]() { return random(rng); })))
				throw std::runtime_error("Unable to extend the port mode basis");
		};
		int stalled = 0;
		for (int restart = 0; restart < 40; ++restart)
		{
			while (used < std::min(block, size)) seed();
			for (int i = 0; i < size; ++i)
			{
				images.col(i) = lu.solve(basis.col(i));
				if (!images.col(i).allFinite()) throw std::runtime_error("Non-finite shift-invert solution");
				if (used < size && !append(basis, used, images.col(i))) seed();
			}
			Eigen::EigenSolver<Matrix> projected(basis.transpose() * images);
			if (projected.info() != Eigen::Success) throw std::runtime_error("Port Ritz decomposition failed");
			std::vector<int> order(size);
			std::iota(order.begin(), order.end(), 0);
			const auto values = projected.eigenvalues();
			std::sort(order.begin(), order.end(), [&](int a, int b) {
				return std::abs(values[a]) > std::abs(values[b]);
			});

			const auto vectors = projected.eigenvectors();
			std::vector<Pair> result;
			bool converged = true;
			bool stationary = true;
			for (int i = 0; i < count; ++i)
			{
				const int j = order[i];
				if (std::abs(values[j].imag()) > 1.e-9 * std::abs(values[j]))
				{
					converged = false;
					continue;
				}
				double value = shift - 1. / values[j].real();
				Vector e = basis * vectors.col(j).real();
				// For a repeated real root, choose an independent basis in the eigenspace.
				for (const auto& other : result)
					if (std::abs(other.value - value) < 1.e-11 * std::max(1., std::abs(value)))
						e -= other.e.dot(e) * other.e;
				if (e.norm() < 1.e-12)
				{
					converged = false;
					continue;
				}
				e.normalize();
				Vector r = evaluate(e, value);
				double residual = r.norm() / std::max(1., std::abs(value));
				bool stable = false, vectorStalled = false;
				for (int step = 0; step < 3 && residual >= strictTolerance; ++step)
				{
					// Shift-invert correction: the parallel part updates lambda,
					// the orthogonal part updates the unit eigenvector.
					Vector delta = lu.solve(r);
					if (!delta.allFinite()) throw std::runtime_error("Non-finite port mode correction");
					const double parallel = e.dot(delta);
					delta -= parallel * e;
					const double change = parallel * (shift - value);
					const double correction = delta.norm();
					// Leave large updates to Arnoldi, especially for clustered roots.
					if (correction > 0.01 || std::abs(change) > 0.01 * std::abs(value))
					{
						stable = vectorStalled = false;
						break;
					}
					vectorStalled = correction < 1.e-10;
					stable = vectorStalled && std::abs(change) < 1.e-10 * std::abs(value);
					value += change;
					e = (e + delta).normalized();
					r = evaluate(e, value);
					residual = r.norm() / std::max(1., std::abs(value));
				}
				if (!(residual < strictTolerance))
				{
					// Permit only roundoff-sized backward errors for stationary
					// propagating modes. Recheck both Maxwell equations below.
					const double scale = (k.cwiseAbs() * e.cwiseAbs()).norm() + std::abs(value);
					const double backward = r.norm() / scale;
					const bool roundoff = backward < 32. * std::numeric_limits<double>::epsilon();
					if (!(stable && value > 0. && roundoff && r.norm() < fieldTolerance * value))
					{
						converged = false;
						// A stationary vector with a drifting eigenvalue is a
						// reason to stop retrying, never a reason to accept it.
						stationary = stationary && vectorStalled;
					}
				}
				result.push_back({ value, residual, std::move(e) });
			}
			if (converged)
			{
				std::sort(result.begin(), result.end(), [](const Pair& a, const Pair& b) { return a.value > b.value; });
				return result;
			}
			stalled = stationary && result.size() == static_cast<size_t>(count) ? stalled + 1 : 0;
			if (stalled >= 3)
				throw std::runtime_error("Port mode refinement stagnated above field accuracy limits");
			used = 0;
			for (const auto& pair : result) append(basis, used, pair.e);
		}
		throw std::runtime_error("Port modes did not converge to real beta squared");
	}
}

std::vector<PortModeSolver::Mode> PortModeSolver::solve(const FIT& fit, double frequencyHz, size_t count)
{
	const auto& d = fit.diagonals();
	const double omega = 2. * std::acos(-1.) * frequencyHz;
	const double k02 = omega * omega * FIT::epsilon0 * FIT::mu0;
	if (!(frequencyHz > 0.) || !std::isfinite(k02) || k02 == 0. || !count || count > d.length.size())
		throw std::invalid_argument("Invalid frequency or number of port modes");
	for (const auto& sigma : { &d.sigmaT, &d.sigmaW })
		for (double s : *sigma)
			if (s != 0.) throw std::invalid_argument("Port mode solver requires lossless materials");
	const Vector et = diagonal(d.epsilonT), ew = diagonal(d.epsilonW);
	const Vector mt = diagonal(d.muT), mw = diagonal(d.muW);
	if ((et.array() <= 0.).any() || (ew.array() <= 0.).any())
		throw std::invalid_argument("Port permittivity must be positive");

	const Sparse c = incidence(fit.curl()), g = incidence(fit.gradient());
	const Sparse curlTerm = c.transpose() * (mw.cwiseInverse().asDiagonal() * c);
	// C G = 0 eliminates the fourth-order cross term in A B.
	const Vector mass = (omega * omega) * et.cwiseProduct(mt);
	Sparse k = -(mt.asDiagonal() * curlTerm);
	if (ew.size())
	{
		const Sparse gradTerm = g * (ew.cwiseInverse().asDiagonal() * g.transpose());
		k -= gradTerm * et.asDiagonal();
	}
	for (int i = 0; i < mass.size(); ++i) k.coeffRef(i, i) += mass[i];
	k *= 1. / k02;
	const double shift = 1.05 * mass.maxCoeff() / k02;

	std::vector<Mode> modes;
	const FitResidual evaluate{ c, g, mass, et, ew, mt, mw, k02 };
	for (const auto& pair : eigenpairs(k, shift, static_cast<int>(count), evaluate))
	{
		if (std::abs(pair.value) < 1.e-10) throw std::domain_error("Cannot power-normalize a mode at cutoff");
		Mode mode;
		mode.betaSquared = pair.value * k02;
		mode.beta = pair.value > 0. ? Complex(std::sqrt(mode.betaSquared), 0.) : Complex(0., -std::sqrt(-mode.betaSquared));
		mode.residual = pair.residual;
		const Vector& e = pair.e;
		// Form the circulation first. On fine TEM grids the assembled curl-curl
		// product subtracts large neighbouring entries before recovering Q.
		const Vector ce = c * e;
		const Vector displacement = et.cwiseProduct(e);
		const Vector be = omega * displacement - (c.transpose() * ce.cwiseQuotient(mw)) / omega;
		const Eigen::VectorXcd q = be.cast<Complex>() / mode.beta;
		const double power = 0.5 * std::abs(e.cast<Complex>().dot(q));
		if (!(power > 0.) || !std::isfinite(power)) throw std::runtime_error("Invalid modal power");
		Eigen::Index peak;
		e.cwiseAbs().maxCoeff(&peak);
		const double scale = std::copysign(1. / std::sqrt(power), e[peak]);
		for (int i = 0; i < e.size(); ++i)
		{
			mode.e.push_back(scale * e[i]);
			mode.q.push_back(scale * q[i]);
		}
		// G^T C^T = 0. Avoid differentiating the numerical curl a second time.
		const Vector divergence = g.transpose() * displacement;
		if (mode.residual >= strictTolerance)
		{
			const double beta = mode.beta.real();
			const Vector betaE = beta * e, betaQ = beta * q.real();
			const Vector errE = betaE + g * divergence.cwiseQuotient(ew) / beta - omega * mt.cwiseProduct(q.real());
			const Vector errQ = betaQ + c.transpose() * ce.cwiseQuotient(mw) / omega - omega * displacement;
			if (!(errE.norm() < fieldTolerance * betaE.norm() && errQ.norm() < fieldTolerance * betaQ.norm()))
				throw std::runtime_error("Port mode failed transverse Maxwell consistency check");
		}
		const Complex factor(0., scale / omega);
		for (int i = 0; i < ew.size(); ++i)
			mode.ew.push_back(Complex(0., scale * divergence[i]) / (mode.beta * ew[i]));
		for (int i = 0; i < mw.size(); ++i) mode.hw.push_back(factor * ce[i] / mw[i]);
		calculateCurrents(fit, mode, modes.empty());
		modes.push_back(std::move(mode));
	}
	return modes;
}
