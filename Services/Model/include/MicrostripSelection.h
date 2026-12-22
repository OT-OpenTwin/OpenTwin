// @otlicense
// File: MicrostripSelection.h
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

#include "OTCADEntities/EntityFaceAnnotation.h"
#include "OTCADEntities/MicrostripRegion.h"

namespace MicrostripSelection
{
	// Selection options travel with the viewer request. Cancelling either
	// pick drops the entire operation without changing the model.
	using Options = std::map<std::string, std::string>;
	using Picks = std::list<EntityFaceAnnotationData>;

	template<class Resolve>
	double accept(Options& options, Picks& picks, Resolve resolve)
	{
		if (picks.size() != 1) throw std::invalid_argument("Select exactly one face.");
		auto& picked = picks.front();
		const auto face = resolve(picked);
		if (options.at("MicrostripStep") == "Signal")
		{
			options["SignalId"] = std::to_string(picked.getModelID());
			options["SignalFace"] = picked.getFaceName();
			options["MicrostripStep"] = "Ground";
			return 0.;
		}

		// Re-resolve the signal against the current model. If it disappeared,
		// restart at the first pick. A bad ground must retain the first pick.
		options["MicrostripStep"] = "Signal";
		EntityFaceAnnotationData first;
		first.setData("", std::stoull(options.at("SignalId")), options.at("SignalFace"));
		const auto end = resolve(first);
		options["MicrostripStep"] = "Ground";
		const double h = MicrostripRegion::height(end, face);
		picks.push_front(first);
		return h;
	}
}
