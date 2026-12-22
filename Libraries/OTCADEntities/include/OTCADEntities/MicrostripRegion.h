// @otlicense
// File: MicrostripRegion.h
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

#include "OTModelEntities/EntityFacetData.h"
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

// Shared geometry for the model annotation and the solver's mesh snapshot.
// The ordered face references are (1) signal end and (2) ground/substrate.
namespace MicrostripRegion
{
	using Point = std::array<double, 3>;
	inline constexpr const char* automatic = "Automatic microstrip size";
	inline constexpr const char* extensions[] = { "Left extension", "Right extension", "Top extension" };

	struct Face
	{
		Point low{}, high{};
		int axis = -1;
		bool positive = false; // outward CAD normal
	};

	inline Face readFace(EntityFacetData& data, const std::string& name)
	{
		Face face;
		const double limit = (std::numeric_limits<double>::max)();
		face.low.fill(limit);
		face.high.fill(-limit);
		auto& names = data.getFaceNameMap();
		for (auto& triangle : data.getTriangleList())
		{
			const auto entry = names.find(triangle.getFaceId());
			if (entry == names.end() || entry->second != name) continue;
			Point p[3];
			for (int i = 0; i < 3; ++i)
			{
				auto& node = data.getNodeVector().at(triangle.getNode(i));
				for (int d = 0; d < 3; ++d)
				{
					const double x = p[i][d] = node.getCoord(d);
					if (x < face.low[d]) face.low[d] = x;
					if (x > face.high[d]) face.high[d] = x;
				}
			}
			if (face.axis >= 0) continue;
			double largest = 0.;
			for (int d = 0; d < 3; ++d)
			{
				const int u = (d + 1) % 3, v = (d + 2) % 3;
				const double n = (p[1][u] - p[0][u]) * (p[2][v] - p[0][v])
					- (p[1][v] - p[0][v]) * (p[2][u] - p[0][u]);
				if (std::abs(n) > largest)
				{
					largest = std::abs(n);
					face.axis = d;
					face.positive = n > 0.;
				}
			}
		}
		if (face.axis < 0) throw std::invalid_argument("Missing or degenerate microstrip face.");
		const int w = face.axis;
		const double du = face.high[(w + 1) % 3] - face.low[(w + 1) % 3];
		const double dv = face.high[(w + 2) % 3] - face.low[(w + 2) % 3];
		if (face.high[w] - face.low[w] > 1.e-8 * (du + dv))
			throw std::invalid_argument("Select a planar face perpendicular to X, Y or Z.");
		return face;
	}

	inline double height(const Face& signal, const Face& ground)
	{
		const int a = ground.axis, w = signal.axis;
		if (a == w) throw std::invalid_argument("Ground plane must be perpendicular to the signal end face.");
		const int b = 3 - w - a;
		const double h = (std::max)(signal.low[a] - ground.low[a], ground.low[a] - signal.high[a]);
		if (!(h > 0.)) throw std::invalid_argument("Ground plane must be separated from the signal conductor.");
		if (ground.low[w] > signal.low[w] + h * 1.e-6 || ground.high[w] < signal.low[w] - h * 1.e-6 ||
			ground.low[b] > signal.low[b] + h * 1.e-6 || ground.high[b] < signal.high[b] - h * 1.e-6)
			throw std::invalid_argument("Ground plane must extend under the signal conductor at the port.");
		return h;
	}

	inline Face rectangle(const Face& signal, const Face& ground, EntityProperties& properties)
	{
		const double h = height(signal, ground);
		Point margin{ 10. * h, 10. * h, 10. * h };
		auto* autoSize = dynamic_cast<EntityPropertiesBoolean*>(properties.getProperty(automatic));
		if (autoSize && !autoSize->getValue())
		{
			for (int i = 0; i < 3; ++i)
			{
				auto* value = dynamic_cast<EntityPropertiesDouble*>(properties.getProperty(extensions[i]));
				if (!value || !std::isfinite(value->getValue()) || value->getValue() <= 0.)
					throw std::invalid_argument("Microstrip extensions must be positive.");
				margin[i] = value->getValue();
			}
		}
		Face result = signal;
		const int a = ground.axis, b = 3 - signal.axis - a;
		const bool up = ground.low[a] < signal.low[a];
		// Looking into the port, with the ground at the bottom.
		const bool right = ((signal.axis + 1) % 3 == b) == (signal.positive == up);
		result.low[b] -= margin[right ? 0 : 1];
		result.high[b] += margin[right ? 1 : 0];
		result.low[a] = up ? ground.low[a] : signal.low[a] - margin[2];
		result.high[a] = up ? signal.high[a] + margin[2] : ground.low[a];
		return result;
	}

	inline void facets(const Face& region, EntityFacetData& data)
	{
		const int w = region.axis, u = (w + 1) % 3, v = (w + 2) % 3;
		Point normal{};
		normal[w] = region.positive ? 1. : -1.;
		auto& edge = data.getEdgeList().emplace_back();
		edge.setFaceId(1);
		edge.setNpoints(5);
		int index = 0;
		for (int corner : { 0, 1, 3, 2 })
		{
			Point p = region.low;
			if (corner & 1) p[u] = region.high[u];
			if (corner & 2) p[v] = region.high[v];
			auto& node = data.getNodeVector().emplace_back();
			node.setCoords(p[0], p[1], p[2]);
			node.setNormals(normal[0], normal[1], normal[2]);
			edge.setPoint(index++, p[0], p[1], p[2]);
		}
		edge.setPoint(4, region.low[0], region.low[1], region.low[2]);
		data.getTriangleList().emplace_back(0, region.positive ? 1 : 3, 2, 1);
		data.getTriangleList().emplace_back(0, 2, region.positive ? 3 : 1, 1);
		data.getFaceNameMap()[1] = "Microstrip";
	}
}
