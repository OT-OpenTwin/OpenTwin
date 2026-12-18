// @otlicense
// File: CartesianFIT2DTest.cpp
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

#include "CartesianMeshCreation.h"
#include "CartesianMeshMaterial.h"
#include "OTCADEntities/EntityGeometry.h"
#include "OTCartesianMesh/CartesianFIT2D.h"

#include <gtest/gtest.h>
#include <cmath>

class CartesianFIT2DTest : public testing::TestWithParam<int>
{
protected:
	struct Reference
	{
		std::vector<double> ds, da, epsilon, sigma, mu;
	};

	// Call the original 3D kernels directly, without a model service or storage.
	void calculate(Reference& ref, int axis, std::vector<double> xyz[3], const size_t stride[3],
		std::vector<EntityGeometry*>& volume)
	{
		const int a = (axis + 1) % 3, b = (axis + 2) % 3;
		const size_t na = xyz[a].size(), nb = xyz[b].size(), nw = xyz[axis].size();
		const size_t ma = stride[a], mb = stride[b], mw = stride[axis];
		ref.ds.assign(volume.size(), 1.);
		ref.da.assign(volume.size(), 1.);
		ref.epsilon.resize(volume.size());
		ref.sigma.resize(volume.size());
		ref.mu.resize(volume.size());
		mesher.calcDsW(ref.ds.data(), na, nb, nw, ma, mb, mw, volume.data());
		mesher.calcDaW(ref.da.data(), na, nb, nw, ma, mb, mw, volume.data());
		mesher.calcDepsW(ref.epsilon.data(), na, nb, nw, ma, mb, mw, xyz[a].data(), xyz[b].data(), volume.data());
		mesher.calcDsigmaW(ref.sigma.data(), na, nb, nw, ma, mb, mw, xyz[a].data(), xyz[b].data(), volume.data());
		mesher.calcDmuW(ref.mu.data(), na, nb, nw, ma, mb, mw, xyz[axis].data(), volume.data());
	}

	CartesianMeshCreation mesher;
};

TEST_P(CartesianFIT2DTest, MatchesExtruded3DMaterialAndPecMatrices)
{
	using FIT = CartesianFIT2D;
	const std::vector<double> u{ -3, -1, 0, 0.5, 2, 6, 9 };
	const std::vector<double> v{ -5, -2, 1, 2, 7, 9 };
	const size_t nu = u.size() - 1, nv = v.size() - 1;
	const std::vector<FIT::Material> materials{
		{}, { false, 1., 1., 0. }, { false, 2.4, 3., 0.2 }, { false, 5., 1.5, 4. },
		{ false, 9.7, 0.8, 1.1 }, { true }
	};
	CartesianMeshMaterial properties[6];
	EntityGeometry bodies[6];
	for (size_t i = 1; i < materials.size(); ++i)
	{
		properties[i].setIsPEC(materials[i].pec);
		properties[i].setEpsilon(materials[i].epsilonR);
		properties[i].setMu(materials[i].muR);
		properties[i].setSigma(materials[i].sigma);
		bodies[i].setData(&properties[i]);
	}

	std::vector<char> mask(nu * nv, 1);
	mask[0] = mask[nu] = 0;
	std::vector<CartesianMeshFill::ItemIndex> fill{
		1, 2, 3, 4, 1, 2,
		2, 4, 1, 2, 3, 4,
		3, 1, 2, 5, 4, 1,
		4, 2, 3, 1, 2, 3,
		1, 0, 4, 2, 3, 1
	};
	FIT fit(u, v, mask, fill, materials, 1.e-3);

	// A field-free collar implements the port's PEC boundary in the 3D reference.
	const int W = GetParam(), U = (W + 1) % 3, V = (W + 2) % 3;
	std::vector<double> xyz[3];
	xyz[U] = u;
	xyz[V] = v;
	for (int axis : { U, V })
	{
		auto& lines = xyz[axis];
		lines.insert(lines.begin(), lines.front() - 1.);
		lines.push_back(lines.back() + 1.);
	}
	xyz[W] = { -4., 0., 0.25, 2. };
	const size_t stride[] = { 1, xyz[0].size(), xyz[0].size() * xyz[1].size() };
	std::vector<EntityGeometry*> volume(stride[2] * xyz[2].size(), nullptr);
	for (size_t k = 0; k < 3; ++k)
		for (size_t j = 0; j < nv; ++j)
			for (size_t i = 0; i < nu; ++i)
			{
				const size_t cell = i + j * nu;
				if (mask[cell] && fill[cell])
					volume[(i + 1) * stride[U] + (j + 1) * stride[V] + k * stride[W]] = &bodies[fill[cell]];
			}

	Reference ref[3];
	for (int axis = 0; axis < 3; ++axis) calculate(ref[axis], axis, xyz, stride, volume);
	const auto& id = fit.indices();
	const auto& d = fit.diagonals();
	ASSERT_GT(d.dualArea.size(), 0u);
	ASSERT_GT(d.length.size(), 0u);
	auto compare = [](double actual, double expected) {
		EXPECT_NEAR(actual, expected, 1.e-12 * std::abs(expected));
	};
	for (size_t j = 0; j <= nv; ++j)
	{
		for (size_t i = 0; i <= nu; ++i)
		{
			SCOPED_TRACE(testing::Message() << "u=" << i << " v=" << j);
			const size_t p = (i + 1) * stride[U] + (j + 1) * stride[V] + stride[W];
			const size_t node = i + j * (nu + 1);
			auto edge = [&](int e, int electric, int magnetic) {
				EXPECT_EQ(e >= 0, ref[electric].ds[p] != 0.);
				EXPECT_EQ(e >= 0, ref[magnetic].da[p] != 0.);
				if (e < 0) return;
				const double ratio = d.length[e] / d.dualLength[e];
				compare(d.epsilonT[e] * ratio / FIT::epsilon0, ref[electric].epsilon[p]);
				compare(d.sigmaT[e] * ratio, ref[electric].sigma[p]);
				compare(d.muT[e] / (ratio * FIT::mu0), ref[magnetic].mu[p]);
			};
			if (i < nu) edge(id.eu[i + j * nu], U, V);
			if (j < nv) edge(id.ev[node], V, U);
			const int e = id.ew[node];
			EXPECT_EQ(e >= 0, ref[W].ds[p] != 0.);
			if (e >= 0)
			{
				compare(d.epsilonW[e] / (FIT::epsilon0 * d.dualArea[e]), ref[W].epsilon[p]);
				compare(d.sigmaW[e] / d.dualArea[e], ref[W].sigma[p]);
			}
			if (i < nu && j < nv)
			{
				const int h = id.hw[i + j * nu];
				EXPECT_EQ(h >= 0, ref[W].da[p] != 0.);
				if (h >= 0) compare(d.muW[h] / (FIT::mu0 * d.area[h]), ref[W].mu[p]);
			}
		}
	}
}

INSTANTIATE_TEST_SUITE_P(PortNormal, CartesianFIT2DTest, testing::Values(0, 1, 2));
