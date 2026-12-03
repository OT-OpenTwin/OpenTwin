// @otlicense
// File: GraphicsLayoutItemWrapper.cpp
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
#include "OTCore/Logging/Logger.h"
#include "OTWidgets/Graphics/GraphicsLayoutItem.h"
#include "OTWidgets/Graphics/GraphicsLayoutItemWrapper.h"

ot::GraphicsLayoutItemWrapper::GraphicsLayoutItemWrapper(GraphicsLayoutItem* _owner) 
	: ot::GraphicsItem(_owner->getConfiguration()->createCopy()), m_owner(_owner)
{
	OTAssertNullptr(m_owner);
	this->setSizePolicy(QSizePolicy(QSizePolicy::Policy::Preferred, QSizePolicy::Policy::Preferred));
	this->setFlags(this->flags() | QGraphicsItem::ItemSendsScenePositionChanges);
	this->setForwardSizeChanges(true);
}

ot::GraphicsLayoutItemWrapper::~GraphicsLayoutItemWrapper() {}

void ot::GraphicsLayoutItemWrapper::prepareGraphicsItemGeometryChange(void) {
	this->prepareGeometryChange();
}

void ot::GraphicsLayoutItemWrapper::mousePressEvent(QGraphicsSceneMouseEvent* _event) {
	OTAssertNullptr(m_owner);
	m_owner->handleMousePressEvent(_event);
	QGraphicsWidget::mousePressEvent(_event);
}

void ot::GraphicsLayoutItemWrapper::mouseMoveEvent(QGraphicsSceneMouseEvent* _event) {
	if (this->handleMouseMoveEvent(_event)) {
		QGraphicsItem::mouseMoveEvent(_event);
	}
}

void ot::GraphicsLayoutItemWrapper::mouseReleaseEvent(QGraphicsSceneMouseEvent* _event) {
	OTAssertNullptr(m_owner);
	m_owner->handleMouseReleaseEvent(_event);
	QGraphicsWidget::mouseReleaseEvent(_event);
}

void ot::GraphicsLayoutItemWrapper::hoverEnterEvent(QGraphicsSceneHoverEvent* _event) {
	OTAssertNullptr(m_owner);
	m_owner->handleHoverEnterEvent(_event);
}

void ot::GraphicsLayoutItemWrapper::hoverLeaveEvent(QGraphicsSceneHoverEvent* _event) {
	OTAssertNullptr(m_owner);
	m_owner->handleHoverLeaveEvent(_event);
}

QRectF ot::GraphicsLayoutItemWrapper::boundingRect(void) const {
	OTAssertNullptr(m_owner);
	return m_owner->handleGetGraphicsItemBoundingRect(QGraphicsWidget::boundingRect());
}

QVariant ot::GraphicsLayoutItemWrapper::itemChange(QGraphicsItem::GraphicsItemChange _change, const QVariant& _value) {
	OTAssertNullptr(m_owner);
	m_owner->handleItemChange(_change, _value);
	return QGraphicsWidget::itemChange(_change, _value);
}

void ot::GraphicsLayoutItemWrapper::callPaint(QPainter* _painter, const QStyleOptionGraphicsItem* _opt, QWidget* _widget) {
	this->paint(_painter, _opt, _widget);
}

void ot::GraphicsLayoutItemWrapper::paint(QPainter* _painter, const QStyleOptionGraphicsItem* _opt, QWidget* _widget) {
	if (!this->considerItemForPaint())
	{
		return;
	}
	QGraphicsWidget::paint(_painter, _opt, _widget);
}

void ot::GraphicsLayoutItemWrapper::removeAllConnections(void) {
	ot::GraphicsItem::removeAllConnections();

	OTAssertNullptr(m_owner);
	m_owner->removeAllConnections();
}

QSizeF ot::GraphicsLayoutItemWrapper::graphicsItemSizeHint(Qt::SizeHint _hint, const QSizeF& _constrains) const {
	return this->sizeHint(_hint, _constrains);
}

void ot::GraphicsLayoutItemWrapper::finalizeGraphicsItem(void) {
	OTAssertNullptr(m_owner);
	m_owner->finalizeGraphicsItem();
}

double ot::GraphicsLayoutItemWrapper::getMaxAdditionalTriggerDistance(void) const {
	double maxDist = ot::GraphicsItem::getMaxAdditionalTriggerDistance();
	if (m_owner) {
		maxDist = std::max(maxDist, m_owner->getMaxAdditionalTriggerDistance());
	}
	return maxDist;
}

std::list<ot::GraphicsConnectionItem*> ot::GraphicsLayoutItemWrapper::getAllConnections() const {
	std::list<GraphicsConnectionItem*> lst = GraphicsItem::getAllConnections();
	if (m_owner) {
		lst.splice(lst.end(), m_owner->getAllConnections());
	}
	return lst;
}

std::list<ot::GraphicsElement*> ot::GraphicsLayoutItemWrapper::getAllGraphicsElements(void) {
	std::list<GraphicsElement*> result = GraphicsItem::getAllGraphicsElements();
	if (m_owner) {
		result.splice(result.end(), m_owner->getAllGraphicsElements());
	}
	return result;
}

std::list<ot::GraphicsElement*> ot::GraphicsLayoutItemWrapper::getAllDirectChildElements(void) {
	std::list<GraphicsElement*> result = GraphicsItem::getAllDirectChildElements();
	if (m_owner) {
		result.splice(result.end(), m_owner->getAllDirectChildElements());
	}
	return result;
}

void ot::GraphicsLayoutItemWrapper::graphicsElementStateChanged(const GraphicsElementStateFlags& _state)
{
	GraphicsItem::graphicsElementStateChanged(_state);
	if (m_owner) {
		m_owner->setGraphicsElementStateFlags(_state);
	}
}

void ot::GraphicsLayoutItemWrapper::notifyChildsAboutTransformChange(const QTransform& _newTransform)
{
	for (QGraphicsItem* child : this->childItems()) {
		ot::GraphicsItem* itm = dynamic_cast<ot::GraphicsItem*>(child);
		if (itm) {
			itm->parentItemTransformChanged(_newTransform);
		}
	}
}

void ot::GraphicsLayoutItemWrapper::setGraphicsItemRequestedSize(const QSizeF& _size) {
	ot::GraphicsItem::setGraphicsItemRequestedSize(_size);
	this->setMinimumSize(_size);
	this->setMaximumSize(_size);
	this->setPreferredSize(_size);
}