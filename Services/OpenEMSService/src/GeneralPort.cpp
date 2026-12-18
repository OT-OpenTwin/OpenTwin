// @otlicense
// File: GeneralPort.cpp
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

#include "GeneralPort.h"
#include "OTModelEntities/EntityFacetData.h"

#include <cmath>
#include <stdexcept>

double GeneralPort::modeFrequency(EntityBase& port, EntityBase& solver)
{
	auto frequency = dynamic_cast<EntityPropertiesDouble*>(port.getProperties().getProperty("Mode frequency"));
	double f = frequency ? frequency->getValue() : 0.;
	if (f == 0.)
	{
		auto minF = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Fmin"));
		auto maxF = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Fmax"));
		if (minF && maxF) f = 0.5 * (minF->getValue() + maxF->getValue());
	}
	if (!(f > 0.) || !std::isfinite(f)) throw std::runtime_error("Set a positive mode frequency or solver frequency range.");
	return f;
}

GeneralPort::Plane GeneralPort::determinePlane(const CartesianPortMask::Selection& selection, double step, bool invert)
{
	Plane plane{ -1, 0., false };
	for (const auto& body : selection)
	{
		auto& nodes = body.first->getNodeVector();
		for (auto& triangle : body.first->getTriangleList())
		{
			if (!body.second.count(triangle.getFaceId())) continue;
			auto& p = nodes.at(triangle.getNode(0));
			auto& q = nodes.at(triangle.getNode(1));
			auto& r = nodes.at(triangle.getNode(2));
			double a[3], b[3], n[3];
			for (int d = 0; d < 3; ++d)
			{
				a[d] = q.getCoord(d) - p.getCoord(d);
				b[d] = r.getCoord(d) - p.getCoord(d);
			}
			int axis = 0;
			for (int d = 0; d < 3; ++d)
			{
				const int u = (d + 1) % 3, v = (d + 2) % 3;
				n[d] = a[u] * b[v] - a[v] * b[u];
				if (std::abs(n[d]) > std::abs(n[axis])) axis = d;
			}
			if (n[axis] == 0.) continue;
			// CAD normals point outwards. Excite into the body by default.
			const bool positive = (n[axis] < 0.) != invert;
			if (plane.normal < 0) plane = { axis, p.getCoord(axis), positive };
			if (axis != plane.normal || std::abs(p.getCoord(axis) - plane.position) > step * 1.e-4 ||
				std::abs(a[axis]) > step * 1.e-4 || std::abs(b[axis]) > step * 1.e-4)
				throw std::runtime_error("Select coplanar faces perpendicular to X, Y or Z.");
			if (positive != plane.positive)
				throw std::runtime_error("The selected faces point in opposite directions. Select faces on the same side.");
		}
	}
	if (plane.normal < 0) throw std::runtime_error("No usable port triangles found.");
	return plane;
}
