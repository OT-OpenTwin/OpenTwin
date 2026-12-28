// @otlicense
// File: PlotTouchpadFilter.h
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

#pragma once

#include "OTWidgets/Event/TouchpadGesture.h"

#include <QtWidgets/qwidget.h>
#include <functional>

namespace ot {
	class PlotTouchpadFilter : public QObject {
	public:
		using Pan = std::function<void(const QPoint&)>;
		using Zoom = std::function<void(const QPointF&, double)>;

		PlotTouchpadFilter(QWidget* _canvas, Pan _pan, Zoom _zoom)
			: QObject(_canvas), m_pan(std::move(_pan)), m_zoom(std::move(_zoom))
		{
			_canvas->installEventFilter(this);
		}

	protected:
		bool eventFilter(QObject*, QEvent* _event) override {
			if (_event->type() == QEvent::NativeGesture) {
				const auto* gesture = static_cast<QNativeGestureEvent*>(_event);
				if (gesture->gestureType() != Qt::ZoomNativeGesture) {
					return false;
				}
				zoom(gesture->position(), 1.0 + gesture->value());
			}
			else if (_event->type() == QEvent::Wheel) {
				const auto* wheel = static_cast<QWheelEvent*>(_event);
				const auto gesture = TouchpadGesture::fromWheel(*wheel, m_lastScrollTime);
				if (gesture.type == TouchpadGesture::Zoom) {
					zoom(wheel->position(), gesture.scale);
				}
				else if (gesture.type == TouchpadGesture::Pan) {
					// Qwt panners take whole pixels. Preserve fractional scroll steps.
					m_remainder += gesture.movement;
					const QPoint offset(static_cast<int>(m_remainder.x()), static_cast<int>(m_remainder.y()));
					m_remainder -= offset;
					if (!offset.isNull()) {
						m_pan(offset);
					}
				}
				else {
					return false;
				}
			}
			else {
				return false;
			}

			_event->accept();
			return true;
		}

	private:
		void zoom(const QPointF& _position, double _scale) {
			if (_scale > 0.0 && _scale != 1.0) {
				// Qwt rescales the visible range, so zooming in reduces the factor.
				m_zoom(_position, 1.0 / _scale);
			}
		}

		Pan m_pan;
		Zoom m_zoom;
		quint64 m_lastScrollTime = 0;
		QPointF m_remainder;
	};
}
