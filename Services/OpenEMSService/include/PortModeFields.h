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

class EntityVisVtkVectorVolumeComplex;

namespace GeneralPort
{
	void configureView(EntityVisVtkVectorVolumeComplex& view, const Section& section, bool electric);
	CartesianFIT2D makeFit(const Section& section, double metresPerUnit);

	struct FieldData
	{
		std::string magnitude, phase; // VTK XML rectilinear grid, phase in radians
	};

	// Interpolate the staggered field integrals to physical cell centres in XYZ order.
	FieldData makeField(const Section& section, const CartesianFIT2D& fit,
		const PortModeSolver::Mode& mode, bool electric);
}
