// @otlicense
// File: PolarPlotMagnifier.cpp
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

// OpenTwin header
#include "OTCore/Symbol.h"
#include "OTWidgets/Plot/PlotBase.h"
#include "OTWidgets/Plot/PlotDataset.h"
#include "OTWidgets/Plot/Polar/PolarPlot.h"
#include "OTWidgets/Plot/Polar/PolarPlotMarker.h"
#include "OTWidgets/Plot/Polar/PolarPlotMagnifier.h"
#include "OTWidgets/Style/GlobalColorStyle.h"

// Qwt header
#include <qwt_polar_canvas.h>
#include <qwt_scale_map.h>

// Qt header
#include <QtGui/qevent.h>

ot::PolarPlotMagnifier::PolarPlotMagnifier(PolarPlot* _plot)
	: QwtPolarMagnifier(_plot->canvas()), m_state(State::None), m_plot(_plot) 
{
	this->setMouseButton(Qt::MouseButton::NoButton);
	this->setEnabled(true);
	m_marker = new PolarPlotMarker(m_plot);
	m_marker->setVisible(false);

	slotColorStyleChanged();
	connect(&GlobalColorStyle::instance(), &GlobalColorStyle::currentStyleChanged, this, &PolarPlotMagnifier::slotColorStyleChanged);
}

ot::PolarPlotMagnifier::~PolarPlotMagnifier() {
	disconnect(&GlobalColorStyle::instance(), &GlobalColorStyle::currentStyleChanged, this, &PolarPlotMagnifier::slotColorStyleChanged);
}

void ot::PolarPlotMagnifier::widgetMousePressEvent(QMouseEvent* _event) {
	if (_event->button() == Qt::MouseButton::RightButton) {
		m_state.set(State::RightMousePressed);
		updateMarker(_event->pos());
	}
	QwtPolarMagnifier::widgetMousePressEvent(_event);
}

void ot::PolarPlotMagnifier::widgetMouseMoveEvent(QMouseEvent* _event) {
	if (m_state.has(State::MarkerShown)) {
		updateMarker(_event->pos());
	}
	QwtPolarMagnifier::widgetMouseMoveEvent(_event);
}

void ot::PolarPlotMagnifier::widgetMouseReleaseEvent(QMouseEvent* _event) {
	if (m_state.has(State::MarkerShown)) {
		if (_event->button() == Qt::MouseButton::RightButton) {
			m_state.remove(State::RightMousePressed);
			hideMarker();
		}
	}
	QwtPolarMagnifier::widgetMouseReleaseEvent(_event);
}

void ot::PolarPlotMagnifier::widgetWheelEvent(QWheelEvent* _wheelEvent) {
	if (_wheelEvent->modifiers() != wheelModifiers()) { return; }

	if (this->wheelFactor() != 0.0) {
		int delta = _wheelEvent->angleDelta().y() * (-1);
		double f = qPow(wheelFactor(), qAbs(delta / 120.0));
		if (delta > 0) {
			f = 1 / f;
		}

		this->rescaleAt(_wheelEvent->position(), f);
	}
}

void ot::PolarPlotMagnifier::rescale(double _factor) {
	QwtPolarMagnifier::rescale(_factor);
}

void ot::PolarPlotMagnifier::rescaleAt(const QPointF& _position, double _factor) {
	if (_factor <= 0.0 || _factor == 1.0) {
		return;
	}

	const double newFactor = m_plot->zoomFactor() * _factor;
	if (newFactor >= 1.0) {
		// Restore the centered full view.
		rescale(_factor);
		return;
	}

	const QRectF rect = m_plot->plotRect();
	if (rect.isEmpty()) {
		return;
	}

	// Qwt expands the square canvas on the first zoom. Keep the anchor in plot coordinates.
	const QPointF anchor = _position + m_plot->canvas()->pos();
	const QPointF relative = (_position - rect.center()) / rect.width();
	const bool autoReplot = m_plot->autoReplot();
	m_plot->setAutoReplot(false);
	m_plot->zoom(QwtPointPolar(), newFactor);

	const QRectF zoomed = m_plot->plotRect();
	const QPointF offset = m_plot->canvas()->pos() + zoomed.center() + relative * zoomed.width() - anchor;
	// Qwt's polar coordinates use an upward Y axis and radial scale units.
	QwtPointPolar pos(QPointF(offset.x(), -offset.y()));
	const QwtScaleMap map = m_plot->scaleMap(QwtPolar::Radius, zoomed.width() * 0.5);
	pos.setRadius(qAbs(map.invTransform(pos.radius()) - map.s1()));
	m_plot->zoom(pos, newFactor);
	m_plot->setAutoReplot(autoReplot);
	m_plot->replot();
}

void ot::PolarPlotMagnifier::slotColorStyleChanged() {
	const auto& style = GlobalColorStyle::instance().getCurrentStyle();
	m_markerText.setColor(style.getValue(ColorStyleValueEntry::PlotMarkerText).toColor());
}

void ot::PolarPlotMagnifier::updateMarker(const QPoint& _pos)
{
	try
	{
		const QwtPolarCanvas* canvas = m_plot->canvas();
		QwtPointPolar polar = canvas->invTransform(_pos);

		PlotBase* ownerPlot = m_plot->getOwner();
		OTAssertNullptr(ownerPlot);

		size_t ix = 0;
		QwtPolarCurve* curve = m_plot->findNearestCurve(polar, ix);

		if (!curve)
		{
			return;
		}

		PlotDataset* dataset = m_plot->getOwner()->findDataset(curve);
		if (!dataset)
		{
			OTAssert(0, "Dataset for curve not found.");
			OT_LOG_E("[FATAL] Dataset for curve not found.");
			return;
		}

		polar = curve->data()->sample(ix);

		double radius = polar.radius();
		double azimuthRad = polar.azimuth();
		double azimuthDeg = qRadiansToDegrees(azimuthRad);

		QString infoText = ownerPlot->toPositionInfoText(polar, true);
		infoText.append("\n" + dataset->getSecondaryDependencyInfoString(ix));

		m_markerText.setText(infoText, QwtText::PlainText);

		m_state.set(State::MarkerShown);

		m_marker->setPosition(polar);
		m_marker->setLabel(m_markerText);
		m_marker->setVisible(true);

		m_plot->replot();
	}
	catch (const std::exception& ex)
	{
		OT_LOG_E(ex.what());
	}
}

void ot::PolarPlotMagnifier::hideMarker() {
	m_state.remove(State::MarkerShown);
	m_marker->setVisible(false);
	m_plot->replot();
}
