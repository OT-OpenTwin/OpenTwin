// @otlicense
// File: OpenEMSMeshFill.h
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

#include <array>
#include <iosfwd>
#include <string>
#include <vector>

class EntityMeshCartesianData;
class EntityMeshCartesianItem;

namespace OpenEMSMeshFill
{
	struct Extension
	{
		// Xmin, Xmax, Ymin, Ymax, Zmin, Zmax.
		std::array<size_t, 6> cells{};
		// Shared by all ports on one face, in model units.
		struct Grading
		{
			double length = 0., maxStep = 0.;
			size_t pml = 0;
			std::vector<double> offsets;
		};
		std::array<Grading, 6> grading;
		void requestMicrostrip(int axis, bool positive, double height, double betaPerUnit, size_t pml);
		void prepare(int axis, const std::vector<double>& original);
		void request(int axis, bool positive, size_t count);
		std::vector<double> lines(int axis, const std::vector<double>& original) const;
		void report(const std::array<const std::vector<double>*, 3>& original, const std::string& unit, std::ostream& command) const;
	};

	struct Material
	{
		bool pec = false;
		double epsilon = 1.;
		double mu = 1.;
		double conductivity = 0.;
		double density = 0.;
	};

	// Index zero is unassigned (field free). Item i uses materials[i + 1].
	void writeGeometry(EntityMeshCartesianData& mesh, const std::vector<EntityMeshCartesianItem*>& items,
		const std::vector<Material>& materials, const std::string& directory, std::ostream& command,
		const Extension& extension = {});
}
