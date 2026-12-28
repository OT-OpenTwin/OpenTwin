// @otlicense
// File: test.cpp
// 
// License:
// Copyright 2025 by OpenTwin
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

#include "OTViewer/ViewManipulator.h"
#include "gtest/gtest.h"

namespace {
	class ViewerActions : public osgGA::GUIActionAdapter
	{
	public:
		void requestRedraw() override { redraw = true; }
		void requestContinuousUpdate(bool) override {}
		void requestWarpPointer(float, float) override {}
		bool redraw = false;
	};
}

TEST(Viewer, TwoFingerPan)
{
	osgGA::ViewManipulator camera;
	ViewerActions actions;
	osg::ref_ptr<osgGA::GUIEventAdapter> event = new osgGA::GUIEventAdapter;
	event->setEventType(osgGA::GUIEventAdapter::SCROLL);
	event->setScrollingMotionDelta(0.1f, -0.2f);

	ASSERT_TRUE(camera.handle(*event, actions));
	EXPECT_TRUE(actions.redraw);
	EXPECT_LT(camera.getCenter().x(), 0.0);
	EXPECT_GT(camera.getCenter().y(), 0.0);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 1.0);
}

TEST(Viewer, PinchZoom)
{
	osgGA::ViewManipulator camera;
	camera.pinchZoom(2.0);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 0.5);
	camera.pinchZoom(0.5);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 1.0);

	camera.setHandleMouseMovement(false);
	camera.pinchZoom(2.0);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 1.0);
}
