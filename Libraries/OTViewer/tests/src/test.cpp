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
	const auto projection = osg::Matrixd::perspective(15.0, 1.5, 0.1, 1000.0);
	camera.zoomAt(2.0, 0., 0., projection);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 0.5);
	camera.zoomAt(0.5, 0., 0., projection);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 1.0);

	camera.setHandleMouseMovement(false);
	camera.zoomAt(2.0, 0.5, -0.5, projection);
	EXPECT_DOUBLE_EQ(camera.getDistance(), 1.0);
	EXPECT_DOUBLE_EQ(camera.getCenter().length(), 0.0);
}

TEST(Viewer, ZoomKeepsCursorOnModel)
{
	osgGA::ViewManipulator camera;
	camera.setCenter(osg::Vec3d(4., -2., 1.));
	camera.setRotation(osg::Quat(0.7, osg::Vec3d(1., 2., 3.)));
	camera.setDistance(10.);
	camera.setMinimumDistance(4., false);
	const auto projection = osg::Matrixd::perspective(15., 16. / 9., 0.1, 1000.);
	const osg::Vec3d point = osg::Vec3d(1., -0.5, -8.) * camera.getMatrix();
	const auto project = [&]() { return point * camera.getInverseMatrix() * projection; };
	const auto cursor = project();

	// Zoom in, push forward at the distance limit, then zoom out.
	for (double scale : { 2.0, 1.5, 0.5 })
	{
		camera.zoomAt(scale, cursor.x(), cursor.y(), projection);
		const auto result = project();
		EXPECT_NEAR(result.x(), cursor.x(), 1.e-9);
		EXPECT_NEAR(result.y(), cursor.y(), 1.e-9);
	}
	EXPECT_DOUBLE_EQ(camera.getDistance(), 10.);
}
