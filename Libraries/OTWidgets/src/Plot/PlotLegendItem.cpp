// @otlicense
// File: PlotLegendItem.cpp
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
#include "OTWidgets/Plot/PlotBase.h"
#include "OTWidgets/Plot/PlotLegend.h"
#include "OTWidgets/Plot/PlotDataset.h"
#include "OTWidgets/Plot/PlotLegendItem.h"
#include "OTWidgets/Plot/PlotLegendItemWidget.h"

// Qt header
#include <QtWidgets/qwidget.h>
#include <QtWidgets/qlayout.h>

ot::PlotLegendItem::PlotLegendItem(PlotDataset* _dataset)
	: m_legend(nullptr), m_dataset(_dataset)
{
	m_selectedWidget = new PlotLegendItemWidget;
	m_dimmedWidget = new PlotLegendItemWidget;
	m_dimmedWidget->getQWidget()->setVisible(false);

	connect(m_selectedWidget, &PlotLegendItemWidget::hovered, this, &PlotLegendItem::slotHovered);
	connect(m_selectedWidget, &PlotLegendItemWidget::unhovered, this, &PlotLegendItem::slotUnhovered);
	connect(m_selectedWidget, &PlotLegendItemWidget::clicked, this, &PlotLegendItem::slotClicked);

	connect(m_dimmedWidget, &PlotLegendItemWidget::hovered, this, &PlotLegendItem::slotHovered);
	connect(m_dimmedWidget, &PlotLegendItemWidget::unhovered, this, &PlotLegendItem::slotUnhovered);
	connect(m_dimmedWidget, &PlotLegendItemWidget::clicked, this, &PlotLegendItem::slotClicked);
}

ot::PlotLegendItem::~PlotLegendItem()
{
	if (m_legend)
	{
		m_legend->removeItem(this);
	}

	delete m_selectedWidget;
	m_selectedWidget = nullptr;

	delete m_dimmedWidget;
	m_dimmedWidget = nullptr;
}

QWidget* ot::PlotLegendItem::getSelectedWidget() const
{
	OTAssertNullptr(m_selectedWidget);
	return m_selectedWidget->getQWidget();
}

QWidget* ot::PlotLegendItem::getDimmedWidget() const
{
	OTAssertNullptr(m_dimmedWidget);
	return m_dimmedWidget->getQWidget();
}

void ot::PlotLegendItem::updateVisibility()
{
	OTAssertNullptr(m_legend);
	PlotBase* plot = m_legend->getPlot();
	OTAssertNullptr(plot);

	OTAssertNullptr(m_dataset);
	bool selected = m_dataset->isSelected();

	bool curveVisible = m_dataset->getCurveIsVisible();

	OTAssertNullptr(m_selectedWidget);
	bool isVis = m_selectedWidget->getQWidget()->isVisible();
	
	if (selected && !plot->getQWidget()->isVisible()) {
		return;
	}
	
	m_selectedWidget->getQWidget()->setVisible(selected && curveVisible);

	OTAssertNullptr(m_dimmedWidget);
	m_dimmedWidget->getQWidget()->setVisible(!selected && curveVisible);
}

void ot::PlotLegendItem::setLabel(const QString& _text)
{
	OTAssertNullptr(m_selectedWidget);
	m_selectedWidget->setLabel(_text);

	OTAssertNullptr(m_dimmedWidget);
	m_dimmedWidget->setLabel(_text);
}

void ot::PlotLegendItem::setSelectedPainter(const ot::Painter2D* _painter)
{
	OTAssertNullptr(m_selectedWidget);
	m_selectedWidget->setPainter(_painter);
}

void ot::PlotLegendItem::setDimmedPainter(const ot::Painter2D* _painter)
{
	OTAssertNullptr(m_dimmedWidget);
	m_dimmedWidget->setPainter(_painter);
}

void ot::PlotLegendItem::setToolTip(const QString& _toolTip)
{
	OTAssertNullptr(m_selectedWidget);
	m_selectedWidget->setToolTip(_toolTip);

	OTAssertNullptr(m_dimmedWidget);
	m_dimmedWidget->setToolTip(_toolTip);
}

void ot::PlotLegendItem::attach()
{
	if (m_legend)
	{
		m_legend->addItem(this);
	}
}

void ot::PlotLegendItem::detach()
{
	if (m_legend)
	{
		m_legend->removeItem(this);
	}
}

void ot::PlotLegendItem::slotHovered()
{
	OTAssertNullptr(m_legend);
	OTAssertNullptr(m_dataset);

	auto plot = m_legend->getPlot();
	OTAssertNullptr(plot);

	m_dataset->setOtherHasHighlight(false);
	m_dataset->setHighlighted(true);

	for (auto dataset : plot->getAllDatasets())
	{
		if (dataset != m_dataset)
		{
			dataset->setHighlighted(false);
			dataset->setOtherHasHighlight(true);
		}
	}

	plot->replot();
}

void ot::PlotLegendItem::slotUnhovered()
{
	OTAssertNullptr(m_legend);
	OTAssertNullptr(m_dataset);

	if (!m_dataset->isHighlighted())
	{
		return;
	}

	auto plot = m_legend->getPlot();
	OTAssertNullptr(plot);

	m_dataset->setHighlighted(false);

	for (auto dataset : plot->getAllDatasets())
	{
		if (dataset != m_dataset)
		{
			dataset->setOtherHasHighlight(false);
		}
	}

	plot->replot();
}

void ot::PlotLegendItem::slotClicked(Qt::KeyboardModifiers _modifiers)
{
	OTAssertNullptr(m_legend);
	OTAssertNullptr(m_dataset);

	PlotBase* plot = m_legend->getPlot();
	OTAssertNullptr(plot);

	plot->requestCurveDoubleClicked(m_dataset, _modifiers.testFlag(Qt::ControlModifier));
}