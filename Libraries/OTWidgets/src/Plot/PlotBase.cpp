// @otlicense
// File: PlotBase.cpp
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
#include "OTCore/String.h"
#include "OTCore/Symbol.h"
#include "OTCore/MetadataHandle/MetadataSeries.h"
#include "OTCore/MetadataHandle/MetadataQuantity.h"
#include "OTCore/EntityName.h"
#include "OTCore/Logging/Logger.h"
#include "OTWidgets/QtFactory.h"
#include "OTWidgets/Plot/PlotBase.h"
#include "OTWidgets/Plot/PlotLegend.h"
#include "OTWidgets/Plot/PlotDataset.h"
#include "OTWidgets/Plot/Cartesian/CartesianPlot.h"
#include "OTWidgets/Plot/Polar/PolarPlot.h"
#include "OTWidgets/Style/GlobalColorStyle.h"
#include "OTWidgets/Widgets/Label.h"

// Qwt header
#include <qwt_plot_curve.h>
#include <qwt_polar_curve.h>
#include <qwt_polar_canvas.h>
#include <qwt_symbol.h>

// Qt header
#include <QtWidgets/qwidget.h>
#include <QtWidgets/qlayout.h>
#include <QtWidgets/qshortcut.h>
#include <QtWidgets/qapplication.h>

// std header
#include <memory>

ot::PlotBase::PlotBase(QWidget* _parent) :
	m_isError(false), m_currentPlotType(Plot1DCfg::Cartesian)
{
	QHBoxLayout* centralLayout = new QHBoxLayout(this);

	QVBoxLayout* plotContainerLayout = new QVBoxLayout;
	centralLayout->addLayout(plotContainerLayout, 1);
	plotContainerLayout->setContentsMargins(0, 0, 0, 0);

	m_plotLayout = new QVBoxLayout();
	plotContainerLayout->addLayout(m_plotLayout, 1);

	QHBoxLayout* infoLayout = new QHBoxLayout();
	infoLayout->setContentsMargins(2, 2, 2, 2);
	plotContainerLayout->addLayout(infoLayout, 0);

	m_infoLabel = new Label(this);
	infoLayout->addWidget(m_infoLabel);
	infoLayout->addStretch(1);

	m_errorLabel = new Label("Error", this);
	m_errorLabel->setVisible(false);

	// Create plots
	m_cartesianPlot = new CartesianPlot(this, nullptr);
	m_polarPlot = new PolarPlot(this, nullptr);

	m_plotLayout->addWidget(m_cartesianPlot->getQWidget());

	// Layout
	m_legendContainer = new QWidget(this);
	centralLayout->addWidget(m_legendContainer, 0);

	QVBoxLayout* legendContainerLayout = new QVBoxLayout(m_legendContainer);
	legendContainerLayout->setContentsMargins(0, 0, 0, 0);

	legendContainerLayout->addWidget(new Label(" ", m_legendContainer), 0);

	m_legend = new PlotLegend(this, m_legendContainer);
	m_legendContainer->setHidden(true);
	legendContainerLayout->addWidget(m_legend->getQWidget(), 1);

	connect(&GlobalColorStyle::instance(), &GlobalColorStyle::currentStyleChanged, this, &PlotBase::slotColorStyleChanged);

	QShortcut* copyShortcut = new QShortcut(QKeySequence("Ctrl+C"), this);
	copyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	this->connect(copyShortcut, &QShortcut::activated, this, &PlotBase::slotCopy);

	QShortcut* pasteShortcut = new QShortcut(QKeySequence("Ctrl+V"), this);
	pasteShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	this->connect(pasteShortcut, &QShortcut::activated, this, &PlotBase::slotPaste);
}

void ot::PlotBase::slotCopy() {
	ot::CopyInformation info;
	Q_EMIT copyRequested(info);
}

void ot::PlotBase::slotPaste() {
	ot::CopyInformation info;
	Q_EMIT pasteRequested(info);
}

ot::PlotBase::~PlotBase() {
	disconnect(&GlobalColorStyle::instance(), &GlobalColorStyle::currentStyleChanged, this, &PlotBase::slotColorStyleChanged);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Setter

void ot::PlotBase::setPlotType(Plot1DCfg::PlotType _type) {
	if (_type == m_currentPlotType) {
		return;
	}

	m_currentPlotType = _type;

	// Change the current plot widget if the plot is currently not in an error state
	if (!m_isError) {
		switch (m_currentPlotType)
		{
		case Plot1DCfg::Cartesian:
			m_plotLayout->removeWidget(m_polarPlot->getQWidget());
			m_polarPlot->setParent(nullptr);
			m_polarPlot->hide();

			m_plotLayout->addWidget(m_cartesianPlot->getQWidget());
			m_cartesianPlot->setParent(this);
			m_cartesianPlot->show();
			break;

		case Plot1DCfg::Polar:
			m_plotLayout->removeWidget(m_cartesianPlot->getQWidget());
			m_cartesianPlot->setParent(nullptr);
			m_cartesianPlot->hide();

			m_plotLayout->addWidget(m_polarPlot->getQWidget());
			m_polarPlot->setParent(this);
			m_polarPlot->show();
			break;

		default:
			OT_LOG_E("Unknown plot type (" + std::to_string((int)m_currentPlotType) + ")");
			return;
		}
	}

	for (auto* dataset : getAllDatasets()) {
		dataset->rebuildCurve(true);
		dataset->updateCurveVisualization();
	}

	updateAxisTitles(true);
}

ot::AbstractPlot* ot::PlotBase::getCurrentPlot()
{
	if (m_currentPlotType == Plot1DCfg::PlotType::Cartesian)
	{
		return m_cartesianPlot;
	}
	else
	{
		return m_polarPlot;
	}
}

void ot::PlotBase::resetView() {
	m_cartesianPlot->resetPlotView();
	m_polarPlot->resetPlotView();
}

void ot::PlotBase::renameDataset(const std::string& _oldEntityPath, const std::string& _newEntityPath) {
	for (PlotDataset* dataset : this->getAllDatasets()) {
		if (dataset->getEntityName() == _oldEntityPath) {
			dataset->setEntityName(_newEntityPath);
		}
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Data handling

void ot::PlotBase::setErrorState(bool _isError, const QString & _message) 
{
	// Get the current or new plot widget
	// The widget depends on the current polot type
	QWidget * currentPlot;
	switch (m_currentPlotType)
	{
	case Plot1DCfg::Cartesian:
		currentPlot = m_cartesianPlot->getQWidget();
		break;

	case Plot1DCfg::Polar:
		currentPlot = m_polarPlot->getQWidget();
		break;

	default:
		OT_LOG_E("Unknown plot type (" + std::to_string((int)m_currentPlotType) + ")");
		return;
	}

	if (_isError && !m_isError) 
	{
		m_plotLayout->removeWidget(currentPlot);
		currentPlot->setParent(nullptr);
		m_errorLabel->setText(_message);
		m_plotLayout->addWidget(m_errorLabel);
		m_isError = true;
	}
	else if (!_isError && m_isError) 
	{
		m_plotLayout->removeWidget(m_errorLabel);
		m_errorLabel->setParent(nullptr);
		m_plotLayout->addWidget(currentPlot);
		m_isError = false;
	}
}

void ot::PlotBase::setIncompatibleData() 
{
	clear(false);
	setErrorState(true, "Incompatible data");
}

void ot::PlotBase::applyConfig()
{
	updateDatasetTitles();

	m_cartesianPlot->setTitle(m_config.getTitle().c_str());
	m_polarPlot->setTitle(m_config.getTitle().c_str());
	m_polarPlot->setAzimuthOrigin(Math::degToRad(m_config.getPolarDegreeOrigin()));

	this->setPlotType(m_config.getPlotType());

	// Update quantities and scaling for all datasets
	if (!m_config.getPhaseInDeg())
	{
		m_polarPlot->setScale(QwtPolar::Azimuth, 0.0, 2.0 * M_PI, M_PI / 6.0);  // fixed radian scale
	}
	const Plot1DAxisCfg::AxisQuantityComponent xAxisQuantityComponent = m_config.getXAxisQuantityComponent();
	const Plot1DAxisCfg::AxisQuantityComponent yAxisQuantityComponent = m_config.getYAxisQuantityComponent();
	const Plot1DAxisCfg::ValueScaling xValueScaling = m_config.getXAxis().getValueScaling();
	const Plot1DAxisCfg::ValueScaling yValueScaling = m_config.getYAxis().getValueScaling();

	// Apply changes (triggers calculation if needed)
	for (PlotDataset* dataset : getAllDatasets())
	{
		dataset->setAxisQuantitiesAndScaling(xAxisQuantityComponent, xValueScaling, yAxisQuantityComponent, yValueScaling);
		dataset->updateCurveVisualization();
	}

	// Legend
	m_legendContainer->setHidden(!m_config.getLegendVisible());

	// Setup cartesian axes
	m_cartesianPlot->setPlotAxisAutoScale(AbstractPlotAxis::xBottom, m_config.getXAxisIsAutoScale());
	m_cartesianPlot->setPlotAxisAutoScale(AbstractPlotAxis::yLeft, m_config.getYAxisIsAutoScale());

	m_cartesianPlot->setPlotAxisLogScale(AbstractPlotAxis::xBottom, m_config.getXAxisIsLogScale());
	m_cartesianPlot->setPlotAxisLogScale(AbstractPlotAxis::yLeft, m_config.getYAxisIsLogScale());

	m_cartesianPlot->setPlotAxisMax(AbstractPlotAxis::xBottom, m_config.getXAxisMax());
	m_cartesianPlot->setPlotAxisMin(AbstractPlotAxis::xBottom, m_config.getXAxisMin());

	m_cartesianPlot->setPlotAxisMax(AbstractPlotAxis::yLeft, m_config.getYAxisMax());
	m_cartesianPlot->setPlotAxisMin(AbstractPlotAxis::yLeft, m_config.getYAxisMin());

	// Setup polar axes
	m_polarPlot->setPlotAxisAutoScale(AbstractPlotAxis::xBottom, m_config.getXAxisIsAutoScale());
	m_polarPlot->setPlotAxisAutoScale(AbstractPlotAxis::yLeft, m_config.getYAxisIsAutoScale());

	m_polarPlot->setPlotAxisLogScale(AbstractPlotAxis::xBottom, m_config.getXAxisIsLogScale());
	m_polarPlot->setPlotAxisLogScale(AbstractPlotAxis::yLeft, m_config.getYAxisIsLogScale());

	m_polarPlot->setPlotAxisMax(AbstractPlotAxis::xBottom, m_config.getXAxisMax());
	m_polarPlot->setPlotAxisMin(AbstractPlotAxis::xBottom, m_config.getXAxisMin());

	m_polarPlot->setPlotAxisMax(AbstractPlotAxis::yLeft, m_config.getYAxisMax());
	m_polarPlot->setPlotAxisMin(AbstractPlotAxis::yLeft, m_config.getYAxisMin());

	// Update
	updateAxisTitles(false);

	m_cartesianPlot->updateGrid();
	m_cartesianPlot->updateLegend();
	m_cartesianPlot->updateWholePlot();
	m_cartesianPlot->update();

	m_polarPlot->updateGrid();
	m_polarPlot->updateLegend();
	m_polarPlot->updateWholePlot();
	m_polarPlot->update();

	resetView();
}

void ot::PlotBase::replot()
{
	m_polarPlot->replot();
	m_cartesianPlot->replot();
}

void ot::PlotBase::clear(bool _clearCache) 
{
	if (_clearCache) 
	{
		this->clearCache();
	}
	else 
	{
		this->detachAllCached();
	}

	m_cartesianPlot->setTitle("");
	m_cartesianPlot->setPlotAxisTitle(AbstractPlotAxis::xBottom, "");
	m_cartesianPlot->setPlotAxisTitle(AbstractPlotAxis::yLeft, "");

	m_cartesianPlot->setPlotAxisAutoScale(AbstractPlotAxis::xBottom, false);
	m_cartesianPlot->setPlotAxisAutoScale(AbstractPlotAxis::yLeft, false);

	m_cartesianPlot->setPlotAxisLogScale(AbstractPlotAxis::xBottom, false);
	m_cartesianPlot->setPlotAxisLogScale(AbstractPlotAxis::yLeft, false);

	m_cartesianPlot->setPlotAxisMax(AbstractPlotAxis::xBottom, 1.0);
	m_cartesianPlot->setPlotAxisMin(AbstractPlotAxis::xBottom, 0.0);

	m_cartesianPlot->setPlotAxisMax(AbstractPlotAxis::yLeft, 1.0);
	m_cartesianPlot->setPlotAxisMin(AbstractPlotAxis::yLeft, 0.0);

	m_cartesianPlot->updateWholePlot();

	m_polarPlot->setTitle("");
	m_polarPlot->setPlotAxisTitle(AbstractPlotAxis::xBottom, "");
	m_polarPlot->setPlotAxisTitle(AbstractPlotAxis::yLeft, "");

	m_polarPlot->setPlotAxisAutoScale(AbstractPlotAxis::xBottom, false);
	m_polarPlot->setPlotAxisAutoScale(AbstractPlotAxis::yLeft, false);

	m_polarPlot->setPlotAxisLogScale(AbstractPlotAxis::xBottom, false);
	m_polarPlot->setPlotAxisLogScale(AbstractPlotAxis::yLeft, false);

	m_polarPlot->setPlotAxisMax(AbstractPlotAxis::xBottom, 1.0);
	m_polarPlot->setPlotAxisMin(AbstractPlotAxis::xBottom, 0.0);

	m_polarPlot->setPlotAxisMax(AbstractPlotAxis::yLeft, 1.0);
	m_polarPlot->setPlotAxisMin(AbstractPlotAxis::yLeft, 0.0);

	m_polarPlot->updateWholePlot();

	return;
}

void ot::PlotBase::setSelectedCurves(const UIDList& _selectedCurves) 
{
	const auto datasets = this->getAllDatasets();
	for (PlotDataset* dataset : datasets) 
	{
		if (std::find(_selectedCurves.begin(), _selectedCurves.end(), dataset->getEntityID()) != _selectedCurves.end()) 
		{
			dataset->setSelected(true);
		}
		else 
		{
			dataset->setSelected(false);
		}
	}

	for (PlotDataset* dataset : datasets)
	{
		if (dataset->isSelected())
		{
			dataset->updateCurveVisualization();
		}
	}
}

void ot::PlotBase::requestResetItemSelection() 
{
	Q_EMIT resetItemSelectionRequest();
}

void ot::PlotBase::requestCurveDoubleClicked(PlotDataset* _dataset, bool _hasControlModifier)
{
	OTAssertNullptr(_dataset);
	Q_EMIT curveDoubleClicked(_dataset, _hasControlModifier);
}

void ot::PlotBase::setInfoText(const QString& _text) 
{
	m_infoText = _text;
	m_infoLabel->setText(m_infoText);
}

void ot::PlotBase::clearPositionInfoText()
{
	//m_infoLabel->setText(m_infoText);
}

void ot::PlotBase::setInfoTextFromPosition(const QPoint& _pos)
{
	m_infoLabel->setText(toPositionInfoText(_pos, false));
}

void ot::PlotBase::setInfoTextFromPosition(const QPointF& _pos)
{
	m_infoLabel->setText(toPositionInfoText(_pos, false));
}

void ot::PlotBase::setInfoTextFromPosition(const QwtPointPolar& _pos)
{
	m_infoLabel->setText(toPositionInfoText(_pos, false));
}

QString ot::PlotBase::toPositionInfoText(const QPoint& _pos, bool _multiline) const
{
	return toPositionInfoText(_pos.toPointF(), false);
}

QString ot::PlotBase::toPositionInfoText(const QPointF& _pos, bool _multiline) const
{
	const std::string sep = _multiline ? "\n" : "     ";
	std::string txt = "X = " + m_config.getXAxis().getValueDisplayString(_pos.x(), m_config, false);
	txt.append(sep + "Y = " + m_config.getYAxis().getValueDisplayString(_pos.y(), m_config, false));
	return QString::fromStdString(txt);
}

QString ot::PlotBase::toPositionInfoText(const QwtPointPolar& _pos, bool _multiline) const
{
	const std::string sep = _multiline ? "\n" : "     ";
	std::string txt = "r = " + m_config.getXAxis().getValueDisplayString(_pos.radius(), m_config, false);
	txt.append(sep + std::string(Symbol::phi()) + " = " + m_config.getYAxis().getValueDisplayString(_pos.azimuth(), m_config, "deg ", false));
	txt.append(sep + std::string(Symbol::phi()) + " = " + m_config.getYAxis().getValueDisplayString(Math::degToRad(_pos.azimuth()), m_config, "rad ", false));
	return QString::fromStdString(txt);
}

void ot::PlotBase::updateDatasetTitles()
{
	auto datasets = this->getAllDatasets();
	
	if (datasets.empty())
	{
		return;
	}

	// Axis titles
	std::string xAxisData;
	std::string yAxisData;

	// Find non matching dependencies for all datasets
	auto it = datasets.begin();
	DatasetDependencyInfos nonMatchingDependencies = (*it)->getDependencyInfos();
	it++;

	while (it != datasets.end())
	{
		nonMatchingDependencies = nonMatchingDependencies.findNonMatchingDependencies((*it)->getDependencyInfos(), true);
		it++;
	}

	// If all dependencies are equal we create simple names for the datasets
	if (!nonMatchingDependencies.hasDependencies())
	{
		updateDatasetTitleSimple(datasets);
		return;
	}

	// If there is only one non-matching dependency, we can use this for the dataset titles
	if (nonMatchingDependencies.getDependencyCount() == 1)
	{
		updateDatasetTitleFromDependency(datasets, nonMatchingDependencies.getFirstDependency());
		return;
	}
	
	std::list<std::pair<ot::DatasetDependencyInfo, ot::Plot1DCfg::DependencyLabelInfo>> nonMatchingFixedDependencies;
	std::list<ot::DatasetDependencyInfo> nonMatchingParameterDependencies;

	for (const auto& dep : nonMatchingDependencies.getDependencies())
	{
		bool found = false;
		for (const auto& fixedDep : m_config.getFixedDatasetLabelInfos())
		{
			if (dep.getLabel() == fixedDep.label)
			{
				nonMatchingFixedDependencies.push_back({ dep, fixedDep });
				found = true;
				break;
			}
		}
		
		if (!found)
		{
			nonMatchingParameterDependencies.push_back(dep);
		}
	}

	if (!nonMatchingFixedDependencies.empty())
	{
		updateDatasetTitleFromDependency(datasets, nonMatchingFixedDependencies.front().first);
	}
	else if (!nonMatchingParameterDependencies.empty())
	{
		updateDatasetTitleFromDependency(datasets, nonMatchingParameterDependencies.front());
	}
	else
	{
		OT_LOG_W("Unexpeced naming case, fallback to simple");
		updateDatasetTitleSimple(datasets);
	}

	// Here we know: Dependency count > 1
	/*
	MatchingDependencies nonMatchingParameterDependencies;
	bool hasSeriesDiff = false;
	bool hasQuantityDiff = false;

	for (const auto& dep : nonMatchingDependencies)
	{
		if (dep.type == DependencyType::Parameter)
		{
			nonMatchingParameterDependencies.push_back(dep);
		}
		else if (dep.type == DependencyType::Quantity)
		{
			hasQuantityDiff = true;
		}
		else if (dep.type == DependencyType::Series)
		{
			hasSeriesDiff = true;
		}
	}

	


	std::vector<MatchingDependency> result;

	if (!_datasetsByDependencies.empty())
	{
		// Create a vector that holds all dependencies and whether they are the same for all curves.
		const DependencyList& firstDependencyList = _datasetsByDependencies.begin()->first;

		result.reserve(firstDependencyList.size());

		size_t numberOfCurves = 0;
		for (const auto& entry : _datasetsByDependencies)
		{
			numberOfCurves += entry.second.size();
		}

		for (const AdditionalDependency& dependency : firstDependencyList)
		{
			MatchingDependency newMatchInfo(dependency);
			newMatchInfo.isMatching = (numberOfCurves > 1);
			result.push_back(std::move(newMatchInfo));
		}

		// Check for matching dependencies for all curves
		for (const auto& entry : _datasetsByDependencies)
		{
			auto resultIt = result.begin();
			while (resultIt != result.end())
			{
				bool found = false;
				for (const auto& dependency : entry.first)
				{
					// Dependency is the same
					if (resultIt->dependency.m_label == dependency.m_label)
					{
						found = true;

						// Chekc equal value
						if (resultIt->dependency.m_value != dependency.m_value)
						{
							resultIt->isMatching = false;
						}
					}

					// Dependency not found
					if (found)
					{
						++resultIt;
					}
					else
					{
						resultIt = result.erase(resultIt);
						if (resultIt == result.end())
						{
							break;
						}
					}
				}
			}
		}
	}

	return result;
	*/
}

void ot::PlotBase::setInfoLabelVisible(bool _visible)
{
	m_infoLabel->setVisible(_visible);
}

bool ot::PlotBase::getInfoLabelVisible() const
{
	return m_infoLabel->isVisible();
}

void ot::PlotBase::updateAxisTitles(bool _replot)
{
	// Update data info
	std::string dataY;
	std::string unitY;
	std::string unitX;
	bool isComplexData = false;
	
	bool unitYSet = false;
	bool titleYSet = false;
	bool unitXSet = false;

	for (const PlotDataset* dataset : getAllDatasets())
	{
		if (dataset->dataIsComplex()) {
			isComplexData = true;
		}

		auto quantity = dataset->getDependencyInfos().getDependency(MetadataQuantity::getFieldName());
		if (quantity.has_value())
		{
			if (dataY.empty())
			{
				dataY = quantity->getValue();
				titleYSet = true;
			}
			else if (titleYSet && dataY != quantity->getValue())
			{
				dataY = "";
			}

			if (unitY.empty())
			{
				unitY = quantity->getUnit();
				unitYSet = true;
			}
			else if (unitYSet && unitY != quantity->getUnit())
			{
				unitY = "";
			}
		}

		if (unitX.empty())
		{
			unitX = dataset->getXAxisUnit();
			unitXSet = true;
		}
		else if (unitXSet && unitX != dataset->getXAxisUnit())
		{
			unitX = "";
		}
	}

	if (!dataY.empty())
	{
		m_config.setDataLabelY(dataY);
	}

	if (!unitY.empty())
	{
		m_config.setUnitLabelY(unitY);
	}

	if (!unitX.empty())
	{
		m_config.setUnitLabelX(unitX);
	}

	// Create title based on axis config and data info
	const QString axisTitleX = QString::fromStdString(m_config.getXAxisDisplayLabel(isComplexData));
	const QString axisTitleY = QString::fromStdString(m_config.getYAxisDisplayLabel(isComplexData));

	m_cartesianPlot->setPlotAxisTitle(AbstractPlotAxis::xBottom, axisTitleX);
	m_cartesianPlot->setPlotAxisTitle(AbstractPlotAxis::yLeft, axisTitleY);

	m_polarPlot->setPlotAxisTitle(AbstractPlotAxis::xBottom, axisTitleX);
	m_polarPlot->setPlotAxisTitle(AbstractPlotAxis::yLeft, axisTitleY);

	if (_replot) 
	{
		m_cartesianPlot->updateWholePlot();
		m_cartesianPlot->update();

		m_polarPlot->updateWholePlot();
		m_polarPlot->update();
	}
}

void ot::PlotBase::showEvent(QShowEvent* _event)
{
	QWidget::showEvent(_event);
}

void ot::PlotBase::slotColorStyleChanged()
{
	for (PlotDataset* dataset : getAllDatasets())
	{
		dataset->updateCurveVisualization();
	}

	if (m_cartesianPlot)
	{
		m_cartesianPlot->updateGrid();
		m_cartesianPlot->updateLegend();
		m_cartesianPlot->updateWholePlot();
		m_cartesianPlot->update();
	}

	if (m_polarPlot)
	{
		m_polarPlot->updateGrid();
		m_polarPlot->updateLegend();
		m_polarPlot->updateWholePlot();
		m_polarPlot->update();
	}
}

void ot::PlotBase::updateDatasetTitleSimple(const std::list<PlotDataset*>& _datasets)
{
	PreferredDatasetNameInfoList list;

	for (PlotDataset* dataset : _datasets)
	{
		const Plot1DCurveCfg& config = dataset->getConfig();

		PreferredDatasetNameInfo nameInfo;
		nameInfo.dataset = dataset;

		if (config.getNamingBehavior() == Plot1DCurveCfg::CurveNamingBehavior::Custom)
		{
			nameInfo.title = config.getTitle();
		}
		else
		{
			nameInfo.title = EntityName::getSubName(dataset->getEntityName()).value();
		}

		list.push_back(nameInfo);
	}

	updateDatasetTitles(list);
}

void ot::PlotBase::updateDatasetTitleFromDependency(const std::list<PlotDataset*>& _datasets, const DatasetDependencyInfo& _dependencyInfo)
{
	PreferredDatasetNameInfoList list;
	
	for (PlotDataset* dataset : _datasets)
	{
		const Plot1DCurveCfg& config = dataset->getConfig();

		PreferredDatasetNameInfo nameInfo;
		nameInfo.dataset = dataset;

		auto dependency = dataset->getDependencyInfos().getDependency(_dependencyInfo.getLabel());
		std::string dependencyLabel;
		if (dependency.has_value())
		{
			dependencyLabel = dependency->getLabel();
		}

		if (config.getNamingBehavior() == Plot1DCurveCfg::CurveNamingBehavior::Custom)
		{
			nameInfo.title = config.getTitle();
		}
		else
		{
			nameInfo.title = EntityName::getSubName(dataset->getEntityName()).value();

			if ((!config.getDisplayDependencyDifference() || dependencyLabel != MetadataSeries::getFieldName()) && (config.getNamingBehavior() == Plot1DCurveCfg::NameSeries ||
				config.getNamingBehavior() == Plot1DCurveCfg::NameSeriesQuantity))
			{
				auto seriesDependency = dataset->getDependencyInfos().getDependency(MetadataSeries::getFieldName());
				if (seriesDependency.has_value())
				{
					nameInfo.title.append(", " + seriesDependency->getValue());
				}
			}

			if ((!config.getDisplayDependencyDifference() || dependencyLabel != MetadataQuantity::getFieldName()) && (config.getNamingBehavior() == Plot1DCurveCfg::NameQuantity ||
				config.getNamingBehavior() == Plot1DCurveCfg::NameSeriesQuantity))
			{
				auto quantityDependency = dataset->getDependencyInfos().getDependency(MetadataQuantity::getFieldName());
				if (quantityDependency.has_value())
				{
					nameInfo.title.append(", " + quantityDependency->getValue());
				}
			}
		}

		if (dependency.has_value() && config.getDisplayDependencyDifference())
		{
			if (dependency->getLabel() == MetadataQuantity::getFieldName())
			{
				nameInfo.title.append(" (" + dependency->getValue() + ")");
			}
			else
			{
				nameInfo.title.append(" (" + dependency->getLabel() + " = " + dependency->getValue() + ")");
			}
		}

		list.push_back(nameInfo);
	}

	updateDatasetTitles(list);
}

void ot::PlotBase::updateDatasetTitles(const PreferredDatasetNameInfoList& _preferredTitlesList)
{
	std::map<std::string, std::list<PlotDataset*>> titleToDatasetsMap;

	for (const auto& nameInfo : _preferredTitlesList)
	{
		auto it = titleToDatasetsMap.find(nameInfo.title);
		if (it == titleToDatasetsMap.end())
		{
			titleToDatasetsMap.insert_or_assign(nameInfo.title, std::list<PlotDataset*>({ nameInfo.dataset }));
		}
		else
		{
			it->second.push_back(nameInfo.dataset);
		}
	}

	for (const auto& entry : titleToDatasetsMap)
	{
		const std::string& title = entry.first;
		const std::list<PlotDataset*>& datasets = entry.second;

		if (datasets.empty())
		{
			continue;
		}

		if (datasets.size() > 1)
		{
			int counter = 1;
			for (PlotDataset* dataset : datasets)
			{
				dataset->setDisplayTitle(QString::fromStdString(title + " (curve " + std::to_string(counter) + ")"));
				counter++;
			}
		}
		else
		{
			datasets.front()->setDisplayTitle(QString::fromStdString(title));
		}
	}
}
