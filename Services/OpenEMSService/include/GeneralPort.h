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
#include "OTCartesianMesh/CartesianMeshFill.h"
#include "OpenEMSMeshFill.h"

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

	// Local grid lines and cell data in the same U-fast order as the port mask.
	struct Section
	{
		Plane plane;
		CartesianPortMask mask;
		std::vector<double> u, v;
		std::vector<CartesianMeshFill::ItemIndex> cells;
		std::vector<OpenEMSMeshFill::Material> materials;
		double measurementPosition = 0.;
	};
}
