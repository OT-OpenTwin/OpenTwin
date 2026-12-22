// @otlicense
// File: MicrostripSelectionTest.cpp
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

#include "MicrostripSelection.h"
#include <gtest/gtest.h>

TEST(MicrostripSelection, RetryKeepsTheSignalAndPreservesPickOrder)
{
	MicrostripSelection::Options options{ { "MicrostripStep", "Signal" } };
	MicrostripSelection::Picks picks;
	std::string end = "End", bottom = "Bottom";
	auto resolve = [&](EntityFaceAnnotationData& pick) {
		if (pick.getModelID() == 1 && pick.getFaceName() == end)
			return MicrostripRegion::Face{ { 0., -1., 1. }, { 0., 1., 1.035 }, 0, false };
		if (pick.getModelID() == 2 && pick.getFaceName() == bottom)
			return MicrostripRegion::Face{ { 0., -12., 0. }, { 5., 12., 0. }, 2, false };
		throw std::invalid_argument("Unknown face");
	};
	picks.emplace_back().setData("Strip", 1, bottom);
	EXPECT_THROW(MicrostripSelection::accept(options, picks, resolve), std::invalid_argument);
	EXPECT_EQ(options.at("MicrostripStep"), "Signal");
	picks.front().setData("Strip", 1, end);
	EXPECT_EQ(MicrostripSelection::accept(options, picks, resolve), 0.);
	EXPECT_EQ(options.at("MicrostripStep"), "Ground");
	EXPECT_THROW(MicrostripSelection::accept(options, picks, resolve), std::invalid_argument);
	EXPECT_EQ(options.at("MicrostripStep"), "Ground");
	picks.front().setData("Substrate", 2, bottom);
	EXPECT_DOUBLE_EQ(MicrostripSelection::accept(options, picks, resolve), 1.);
	ASSERT_EQ(picks.size(), 2u);
	EXPECT_EQ(picks.front().getFaceName(), end);
	EXPECT_EQ(picks.back().getFaceName(), bottom);
}

TEST(MicrostripSelection, LostSignalRequiresNewFirstPick)
{
	MicrostripSelection::Options options{ { "MicrostripStep", "Ground" }, { "SignalId", "7" }, { "SignalFace", "End" } };
	MicrostripSelection::Picks picks;
	std::string name = "Ground";
	picks.emplace_back().setData("Ground", 8, name);
	auto resolve = [](EntityFaceAnnotationData& pick) {
		if (pick.getModelID() == 7) throw std::invalid_argument("Deleted");
		return MicrostripRegion::Face{ { 0., -12., 0. }, { 5., 12., 0. }, 2, true };
	};
	EXPECT_THROW(MicrostripSelection::accept(options, picks, resolve), std::invalid_argument);
	EXPECT_EQ(options.at("MicrostripStep"), "Signal");
	EXPECT_EQ(picks.size(), 1u);
}
