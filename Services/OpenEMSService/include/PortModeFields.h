// @otlicense
// File: PortModeFields.h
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

#include "GeneralPort.h"
#include "OTCartesianMesh/CartesianFIT2D.h"
#include "OTPortModeSolver/PortModeSolver.h"
#include <ostream>

class EntityVisVtkVectorVolumeComplex;

namespace GeneralPort
{
	std::string fieldPath(const std::string& parent, const std::string& port, size_t mode,
		bool electric, double frequency, const std::string& unit);
	void configureView(EntityVisVtkVectorVolumeComplex& view, const Section& section, bool electric);
	CartesianFIT2D makeFit(const Section& section, double metresPerUnit);
	// Physical transverse E or Q=(H_v,-H_u) on the paired FIT edges.
	std::complex<double> edgeField(const CartesianFIT2D& fit, const PortModeSolver::Mode& mode, int edge, bool electric);
	void writePowerWaves(std::ostream& command);
	std::vector<PortModeSolver::Mode> solveModes(EntityBase& port, const CartesianFIT2D& fit, double frequencyHz);
	void writePort(const Section& section, const CartesianFIT2D& fit, const PortModeSolver::Mode& mode, double frequencyHz,
		int number, const std::string& directory, std::ostream& command, double lowHz = 0., double highHz = 0.,
		bool automaticExcitation = false);

	struct FieldData
	{
		std::string magnitude, phase; // VTK XML rectilinear grid, phase in radians
	};

	struct ResultField
	{
		std::string path;
		bool electric;
		FieldData data;
	};

	std::vector<ResultField> resultFields(const std::string& parent, const std::string& port,
		double frequency, const std::string& unit, const Section& section, const CartesianFIT2D& fit,
		const std::vector<PortModeSolver::Mode>& modes);

	// Interpolate the staggered field integrals to physical cell centres in XYZ order.
	FieldData makeField(const Section& section, const CartesianFIT2D& fit,
		const PortModeSolver::Mode& mode, bool electric);
}
