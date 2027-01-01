// @otlicense
// File: TestTouchpadNavigation.cpp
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

#include "gtest/gtest.h"
#include "OTWidgets/Graphics/GraphicsView.h"
#include "OTWidgets/Version/VersionGraph.h"
#include "OTWidgets/Plot/Plot.h"
#include "OTWidgets/Plot/Cartesian/CartesianPlot.h"
#include "OTWidgets/Plot/Polar/PolarPlot.h"

#include <qwt_polar_canvas.h>
#include <qwt_scale_map.h>
#include <QtGui/qevent.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qgraphicsscene.h>

namespace {
	class TouchpadNavigationTest : public ::testing::Test {
	protected:
		static void SetUpTestSuite() {
			if (!QApplication::instance()) {
				if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
					qputenv("QT_QPA_PLATFORM", "offscreen");
				}
				static int argc = 1;
				static char name[] = "OTWidgets_tests";
				static char* argv[] = { name, nullptr };
				static QApplication app(argc, argv);
			}
		}

		void pinch(QWidget* _canvas, double _value) {
			const QPointF pos(100, 80);
			QNativeGestureEvent event(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(),
				2, pos, pos, pos, _value, {});
			QApplication::sendEvent(_canvas, &event);
		}

		void checkGraphicsNavigation(ot::GraphicsView& _view) {
			_view.scene()->addRect(-1000, -1000, 2000, 2000);
			_view.resize(640, 480);
			_view.setAttribute(Qt::WA_DontShowOnScreen);
			_view.show();
			_view.ensureViewInBounds();
			_view.centerOn(0, 0);

			QWidget* canvas = _view.viewport();
			const QPoint cursor(100, 80);
			const QPointF point = _view.mapToScene(cursor);
			pinch(canvas, 0.25);
			EXPECT_NEAR(_view.transform().m11(), 1.25, 1.e-6);
			EXPECT_EQ(_view.mapFromScene(point), cursor);

			const QPoint offset(12, -8);
			wheel(canvas, offset, 0);
			EXPECT_EQ(_view.mapFromScene(point), cursor + offset);
			EXPECT_NEAR(_view.transform().m11(), 1.25, 1.e-6);

			const QPointF afterPan = _view.mapToScene(cursor);
			wheel(canvas, {}, -120, Qt::ControlModifier);
			EXPECT_NEAR(_view.transform().m11(), 1.25 / 1.1, 1.e-6);
			EXPECT_EQ(_view.mapFromScene(afterPan), cursor);

			_view.setMouseWheelEnabled(false);
			const QTransform before = _view.viewportTransform();
			pinch(canvas, 0.2);
			wheel(canvas, offset, 0);
			EXPECT_TRUE(_view.viewportTransform() == before);
		}

		void wheel(QWidget* _canvas, QPoint _pixels, int _angle, Qt::KeyboardModifiers _modifiers = Qt::NoModifier) {
			const QPointF pos(100, 80);
			QWheelEvent event(pos, pos, _pixels, QPoint(0, _angle), Qt::NoButton, _modifiers, Qt::NoScrollPhase, false);
			QApplication::sendEvent(_canvas, &event);
		}
	};
}

TEST_F(TouchpadNavigationTest, BlockEditorPanAndZoom) {
	ot::GraphicsView editor(nullptr);
	editor.setGraphicsViewFlag(ot::GraphicsView::ViewManagesSceneRect);
	editor.setSceneMargins(QMarginsF(200, 200, 200, 200));
	checkGraphicsNavigation(editor);
}

TEST_F(TouchpadNavigationTest, VersionGraphPanAndZoom) {
	ot::VersionGraph graph(nullptr);
	checkGraphicsNavigation(graph);
}

TEST_F(TouchpadNavigationTest, CartesianPanAndZoom) {
	ot::Plot owner(nullptr);
	auto* plot = dynamic_cast<ot::CartesianPlot*>(owner.getCurrentPlot());
	ASSERT_NE(plot, nullptr);
	// Keep the canvas geometry fixed when tick labels change during zoom.
	plot->setAxisVisible(QwtPlot::xBottom, false);
	plot->setAxisVisible(QwtPlot::yLeft, false);
	owner.resize(640, 480);
	owner.setAttribute(Qt::WA_DontShowOnScreen);
	owner.show();
	plot->setAxisScale(QwtPlot::xBottom, 0, 100);
	plot->setAxisScale(QwtPlot::yLeft, 0, 100);
	plot->replot();

	const double x = plot->invTransform(QwtPlot::xBottom, 100);
	const double y = plot->invTransform(QwtPlot::yLeft, 80);
	pinch(plot->canvas(), 1.0);
	EXPECT_NEAR(plot->canvasMap(QwtPlot::xBottom).sDist(), 50, 1.e-6);
	EXPECT_NEAR(plot->invTransform(QwtPlot::xBottom, 100), x, 1.e-6);
	EXPECT_NEAR(plot->invTransform(QwtPlot::yLeft, 80), y, 1.e-6);

	wheel(plot->canvas(), QPoint(12, -8), 0);
	EXPECT_NEAR(plot->canvasMap(QwtPlot::xBottom).sDist(), 50, 1.e-6);
	EXPECT_NEAR(plot->invTransform(QwtPlot::xBottom, 112), x, 1.e-6);
	EXPECT_NEAR(plot->invTransform(QwtPlot::yLeft, 72), y, 1.e-6);
	wheel(plot->canvas(), {}, -120, Qt::ControlModifier);
	EXPECT_NEAR(plot->canvasMap(QwtPlot::xBottom).sDist(), 55, 1.e-6);
	wheel(plot->canvas(), {}, 120);
	EXPECT_LT(plot->canvasMap(QwtPlot::xBottom).sDist(), 55);
}

TEST_F(TouchpadNavigationTest, PolarPanAndZoom) {
	ot::Plot owner(nullptr);
	owner.setPlotType(ot::Plot1DCfg::Polar);
	auto* plot = dynamic_cast<ot::PolarPlot*>(owner.getCurrentPlot());
	ASSERT_NE(plot, nullptr);
	owner.resize(640, 480);
	owner.setAttribute(Qt::WA_DontShowOnScreen);
	owner.show();
	plot->setScale(QwtPolar::Radius, 0, 100);
	plot->replot();

	// Compare the cursor's coordinates relative to the pole and the plot radius.
	const QPointF anchor = plot->canvas()->pos() + QPointF(100, 80);
	const auto cursorPoint = [plot](const QPointF& _position) {
		const QRectF rect = plot->plotRect();
		return (_position - rect.center()) / (rect.width() * 0.5);
	};
	const QPointF cursor(100, 80);
	const QPointF initial = cursorPoint(cursor);
	ASSERT_FALSE(initial.isNull());
	wheel(plot->canvas(), QPoint(12, -8), 0);
	EXPECT_DOUBLE_EQ(plot->zoomPos().radius(), 0.0);
	wheel(plot->canvas(), {}, 120, Qt::ControlModifier);
	EXPECT_NEAR(plot->zoomFactor(), 1.0 / 1.1, 1.e-6);
	EXPECT_NEAR((cursorPoint(anchor - plot->canvas()->pos()) - initial).manhattanLength(), 0.0, 1.e-6);
	const QPointF beforePan = cursorPoint(cursor);
	wheel(plot->canvas(), QPoint(12, -8), 0);
	const QPointF panned = cursorPoint(cursor);
	EXPECT_GT((panned - beforePan).manhattanLength(), 0.0);
	EXPECT_NEAR(plot->zoomFactor(), 1.0 / 1.1, 1.e-6);
	pinch(plot->canvas(), 0.25);
	EXPECT_NEAR((cursorPoint(cursor) - panned).manhattanLength(), 0.0, 1.e-6);
	wheel(plot->canvas(), {}, -120);
	EXPECT_NEAR((cursorPoint(cursor) - panned).manhattanLength(), 0.0, 1.e-6);
	pinch(plot->canvas(), -0.5);
	EXPECT_DOUBLE_EQ(plot->zoomFactor(), 1.0);
	EXPECT_DOUBLE_EQ(plot->zoomPos().radius(), 0.0);
}
