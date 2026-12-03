// @otlicense
// File: GraphicsLayoutItemWrapper.h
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

// OpenTwin header
#include "OTWidgets/Graphics/GraphicsItem.h"

// Qt header
#include <QtWidgets/qgraphicswidget.h>

namespace ot {

	class GraphicsLayoutItem;

	class OT_WIDGETS_API_EXPORT GraphicsLayoutItemWrapper : public QGraphicsWidget, public ot::GraphicsItem {
		OT_DECL_NODEFAULT(GraphicsLayoutItemWrapper)
		OT_DECL_NOCOPY(GraphicsLayoutItemWrapper)
		OT_DECL_NOMOVE(GraphicsLayoutItemWrapper)
	public:
		GraphicsLayoutItemWrapper(GraphicsLayoutItem* _owner);
		virtual ~GraphicsLayoutItemWrapper();

		virtual void prepareGraphicsItemGeometryChange(void) override;

		virtual void mousePressEvent(QGraphicsSceneMouseEvent* _event) override;
		virtual void mouseMoveEvent(QGraphicsSceneMouseEvent* _event) override;
		virtual void mouseReleaseEvent(QGraphicsSceneMouseEvent* _event) override;
		virtual void hoverEnterEvent(QGraphicsSceneHoverEvent* _event) override;
		virtual void hoverLeaveEvent(QGraphicsSceneHoverEvent* _event) override;

		virtual QRectF boundingRect(void) const override;

		virtual QVariant itemChange(QGraphicsItem::GraphicsItemChange _change, const QVariant& _value) override;

		virtual void callPaint(QPainter* _painter, const QStyleOptionGraphicsItem* _opt, QWidget* _widget) override;

		virtual void paint(QPainter* _painter, const QStyleOptionGraphicsItem* _opt, QWidget* _widget) override;

		virtual QGraphicsLayoutItem* getQGraphicsLayoutItem(void) override { return this; };
		virtual QGraphicsItem* getQGraphicsItem(void) override { return this; };
		virtual const QGraphicsItem* getQGraphicsItem(void) const override { return this; };

		virtual QSizeF graphicsItemSizeHint(Qt::SizeHint _hint, const QSizeF& _constrains) const override;

		virtual void removeAllConnections(void) override;

		virtual void finalizeGraphicsItem(void) override;

		virtual void setGraphicsItemRequestedSize(const QSizeF& _size) override;

		//! @brief Returns the maximum trigger distance in any direction of this item and its childs.
		virtual double getMaxAdditionalTriggerDistance(void) const override;

		virtual std::list<GraphicsConnectionItem*> getAllConnections() const override;

		virtual std::list<GraphicsElement*> getAllGraphicsElements(void) override;

		virtual std::list<GraphicsElement*> getAllDirectChildElements(void) override;
	
	protected:
		virtual void graphicsElementStateChanged(const GraphicsElementStateFlags& _state) override;
		virtual void notifyChildsAboutTransformChange(const QTransform& _newTransform) override;

	private:
		GraphicsLayoutItem* m_owner;
	};

}