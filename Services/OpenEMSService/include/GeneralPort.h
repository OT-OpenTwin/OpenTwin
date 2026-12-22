// @otlicense
// File: GeneralPort.h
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

#include "OTCartesianMesh/CartesianPortMask.h"
#include "OTCartesianMesh/CartesianFIT2D.h"
#include "OTCartesianMesh/CartesianMeshFill.h"
#include "OpenEMSMeshFill.h"
#include <functional>
#include <optional>

class EntityBase;

namespace GeneralPort
{
	// In project frequency units, shared by preview and FDTD.
	double modeFrequency(EntityBase& port, EntityBase& solver);

	struct Plane
	{
		int normal;
		double position;
		bool positive;
	};

	Plane determinePlane(const CartesianPortMask::Selection& selection, double step, bool invert);
	size_t pmlLayers(const std::string& boundary);
	void validateBoundary(const std::string& port, const Plane& plane, const std::vector<double>& lines,
		const std::string& boundary, double minimumStep);

	using Cells = std::vector<CartesianMeshFill::ItemIndex>;
	inline constexpr size_t excitationOffset = 10;
	inline constexpr size_t probeDistance = 5;
	// The measurement plane is the original boundary. The first original
	// cell supplies the inward H sample for node interpolation.
	inline constexpr size_t extensionCells = excitationOffset + probeDistance;
	using ReadLayer = std::function<void(size_t, Cells&)>;
	void validateHomogeneity(const std::string& port, const Plane& plane, const std::vector<double>& lines,
		size_t excitation, size_t measurement, const std::vector<char>& mask, const Cells& reference,
		const std::vector<OpenEMSMeshFill::Material>& materials, const std::function<void(size_t, Cells&)>& readLayer);

	// Local grid lines and cell data in the same U-fast order as the port mask.
	struct Microstrip
	{
		int heightAxis;
		double ground, strip, low, high;
	};

	struct Section
	{
		Plane plane;
		CartesianPortMask mask;
		std::vector<double> u, v;
		std::vector<CartesianMeshFill::ItemIndex> cells;
		std::vector<OpenEMSMeshFill::Material> materials;
		double measurementPosition = 0.;
		std::optional<double> excitationPosition;
		CartesianFIT2D::MagneticWalls pmc;
		std::optional<Microstrip> microstrip;
	};
	CartesianFIT2D::MagneticWalls magneticWalls(const CartesianPortMask& mask, size_t uCells, size_t vCells,
		const std::function<std::string(int, const std::string&)>& boundary);
	void positionPort(Section& section, const std::vector<double>& extendedLines, size_t depth = extensionCells, size_t offset = excitationOffset);
}
