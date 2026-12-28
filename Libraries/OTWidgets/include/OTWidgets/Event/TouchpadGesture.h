// @otlicense
// File: TouchpadGesture.h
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

#include <QtGui/qevent.h>
#include <cmath>

namespace ot {
	struct TouchpadGesture {
		enum Type { None, Pan, Zoom };

		Type type = None;
		QPointF movement;
		double scale = 1.0;

		static TouchpadGesture fromWheel(const QWheelEvent& _event, quint64& _lastScrollTime) {
			const QPoint angle = _event.angleDelta();
			const QPoint pixels = _event.pixelDelta();

			// Pinch zoom may arrive as Ctrl + wheel.
			if (_event.modifiers() & Qt::ControlModifier) {
				const int delta = angle.y() != 0 ? angle.y() : pixels.y();
				return { Zoom, {}, std::pow(1.1, delta / 120.0) };
			}

			bool touchpad = _event.deviceType() == QInputDevice::DeviceType::TouchPad || !pixels.isNull();
#ifdef Q_OS_WIN
			// Windows can report precision touchpad scrolling as mouse wheel input.
			// Keep full wheel steps within the same gesture from triggering a zoom.
			const quint64 now = _event.timestamp();
			touchpad = touchpad || angle.x() != 0 || angle.y() % 120 != 0 ||
				(_lastScrollTime != 0 && now - _lastScrollTime < 150);
#else
			Q_UNUSED(_lastScrollTime);
#endif
			if (!touchpad || (angle.isNull() && pixels.isNull())) {
				return {};
			}
#ifdef Q_OS_WIN
			_lastScrollTime = now;
#endif
			// Approximate 60 logical pixels per wheel step when pixel deltas are unavailable.
			return { Pan, pixels.isNull() ? QPointF(angle) * 0.5 : QPointF(pixels) };
		}
	};
}
