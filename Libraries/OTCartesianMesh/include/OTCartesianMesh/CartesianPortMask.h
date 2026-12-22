// @otlicense
// File: CartesianPortMask.h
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

#include "OTModelEntities/Geometry.h"
#include <array>
#include <set>

class EntityFacetData;
class EntityMeshCartesianData;

//! Geometric union of selected faces. No material filtering or extension to PEC.
class __declspec(dllexport) CartesianPortMask
{
public:
	//! Face IDs are local to the complete, unmodified facet data of each body.
	using Selection = std::map<EntityFacetData*, std::set<ot::UID>>;

	//! normal 0/1/2 selects YZ/ZX/XY. gridLine is the snapped port position.
	//! positive selects the cell on the increasing coordinate side of that line.
	CartesianPortMask(EntityMeshCartesianData& mesh, const Selection& faces,
		int normal, size_t gridLine, bool positive);
	//! For outward propagation reflect only the inward offset about the selected plane.
	CartesianPortMask(EntityMeshCartesianData& mesh, const Selection& faces,
		int normal, size_t gridLine, bool positive, bool invert);
	//! Axis-aligned aperture. Include intersected cells, excluding mere edge contact.
	CartesianPortMask(EntityMeshCartesianData& mesh, const std::array<double, 3>& low,
		const std::array<double, 3>& high, int normal, size_t gridLine, bool positive);

	int getNormalDirection() const { return m_normal; }
	size_t getPlaneIndex() const { return m_plane; }
	double getPlanePosition() const { return m_position; }

	//! Half-open cell ranges suitable for CartesianMeshFill::createPlaneFill.
	size_t getUBegin() const { return m_uBegin; }
	size_t getUEnd() const { return m_uEnd; }
	size_t getVBegin() const { return m_vBegin; }
	size_t getVEnd() const { return m_vEnd; }

	//! Packed crop, U fastest. isInside takes global cell indices.
	const std::vector<char>& getMask() const { return m_mask; }
	bool isInside(size_t u, size_t v) const;

private:
	int m_normal;
	size_t m_plane;
	double m_position;
	size_t m_uBegin, m_uEnd, m_vBegin, m_vEnd;
	std::vector<char> m_mask;
};
