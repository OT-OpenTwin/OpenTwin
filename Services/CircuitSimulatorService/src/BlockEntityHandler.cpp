// @otlicense
// File: BlockEntityHandler.cpp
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

// Service header
#include "BlockEntityHandler.h"

// Open twin header
#include "Connection.h"
#include "Application.h"
#include "CircuitElement.h"
#include "SimulationResults.h"

#include "OTCore/EntityName.h"
#include "OTGui/Painter/StyleRefPainter2D.h"
#include "OTGui/Painter/PainterRainbowIterator.h"
#include "OTCommunication/ActionTypes.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelAPI/ModelServiceAPI.h"

#include "OTResultDataAccess/PlotBuilder.h"
#include "OTResultDataAccess/ResultCollection/ResultCollectionExtender.h"
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"
#include "OTCore/MetadataHandle/MetadataQuantity.h"
#include "OTResultDataAccess/CurveFactory.h"
#include "OTModelEntities/EntityResult1DPlot.h"
#include "OTModelEntities/EntityResult1DCurve.h"
#include "OTCore/FolderNames.h"
#include "OTBlockEntities/EntityBlockConnection.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitVoltageSource.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitResistor.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitDiode.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitVoltageMeter.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitCurrentMeter.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitCapacitor.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitInductor.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitElement.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitGND.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitTransmissionLine.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitBehavioralSource.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitLabel.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitSubcircuit.h"
#include "OTBlockEntities/Circuit/EntityBlockCircuitTerminal.h"

// Third Party Header

//C++
#include <algorithm>
#include <queue>

void BlockEntityHandler::createBlockPicker() {
	ot::JsonDocument doc;
	
	auto pckg = buildUpBlockPicker();
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_GRAPHICSEDITOR_FillItemPicker, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_GRAPHICSEDITOR_Package, ot::JsonObject(pckg, doc.GetAllocator()), doc.GetAllocator());
	
	Application::instance()->getBasicServiceInformation().addToJsonObject(doc, doc.GetAllocator());

	// Message is queued, no response here
	std::string tmp;
	_uiComponent->sendMessage(true, doc, tmp);
}

std::map<ot::UID, std::shared_ptr<ot::EntityBlock>> BlockEntityHandler::findAllBlockEntitiesByBlockID(const std::string& _folderName) {
	std::list<std::string> blockItemNames = ot::ModelServiceAPI::getListOfFolderItems(_folderName, true);
	std::list<ot::EntityInformation> entityInfos;
	ot::ModelServiceAPI::getEntityInformation(blockItemNames, entityInfos);
	Application::instance()->prefetchDocumentsFromStorage(entityInfos);
	
	std::map<ot::UID, std::shared_ptr<ot::EntityBlock>> blockEntitiesByBlockID;
	for (auto& entityInfo : entityInfos) {
		auto baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(entityInfo.getEntityID(), entityInfo.getEntityVersion());
		if (baseEntity != nullptr && baseEntity->getClassName() != "EntityBlockConnection") { //Otherwise not a BlockEntity, since ClassFactoryBlock does not handle others 
			std::shared_ptr<ot::EntityBlock> blockEntity(dynamic_cast<ot::EntityBlock*>(baseEntity));
			if (blockEntity != nullptr) {
				blockEntitiesByBlockID[blockEntity->getEntityID()] = blockEntity;
			}
		}

	}
	return blockEntitiesByBlockID;
}

std::map<ot::UID, std::shared_ptr<ot::EntityBlockConnection>> BlockEntityHandler::findAllEntityBlockConnections(const std::string& _folderName) {
	const std::string fullFolderName = _folderName + "/" + m_connectionsFolder;
	std::list<std::string> connectionItemNames = ot::ModelServiceAPI::getListOfFolderItems(fullFolderName);
	std::list<ot::EntityInformation> entityInfos;
	ot::ModelServiceAPI::getEntityInformation(connectionItemNames, entityInfos);
	Application::instance()->prefetchDocumentsFromStorage(entityInfos);

	std::map<ot::UID, std::shared_ptr<ot::EntityBlockConnection>> entityBlockConnectionsByBlockID;
	ot::EntityBlockConnection temp;
	for (auto& entityInfo : entityInfos) {
		auto baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(entityInfo.getEntityID(), entityInfo.getEntityVersion());
		if (baseEntity != nullptr && baseEntity->getClassName() == temp.getClassName()) {
			std::shared_ptr<ot::EntityBlockConnection> blockEntityConnection(dynamic_cast<ot::EntityBlockConnection*>(baseEntity));
			if (blockEntityConnection != nullptr) {
				entityBlockConnectionsByBlockID[blockEntityConnection->getEntityID()] = blockEntityConnection;
			}
		}
	}

	return entityBlockConnectionsByBlockID;	
}

std::shared_ptr<EntityFileText> BlockEntityHandler::getCircuitModel(const std::string& _folderName,std::string _modelName) {
	ot::EntityInformation circuitModelInfo;
	ot::ModelServiceAPI::getEntityInformation("Circuit Models/" + _folderName + "/" + _modelName, circuitModelInfo);

	auto baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(circuitModelInfo.getEntityID(), circuitModelInfo.getEntityVersion());
	if (baseEntity != nullptr) {
		std::shared_ptr<EntityFileText> circuitModelEntity(dynamic_cast<EntityFileText*>(baseEntity));
		assert(circuitModelEntity != nullptr);
		return circuitModelEntity;
	}
	else {
		OT_LOG_E("No CircuitModelEntity found: " + _modelName);
		return nullptr;
	}

}

ot::GraphicsPickerCollectionPackage BlockEntityHandler::buildUpBlockPicker() {
	ot::GraphicsPickerCollectionPackage graphicsPicker;
	ot::GraphicsPickerCollectionCfg a("CircuitElements", "Circuit Elements");
	ot::GraphicsPickerCollectionCfg a1("PassiveElements", "Passive Elements");
	ot::GraphicsPickerCollectionCfg a2("Meter Elements", "Meter Elements");
	ot::GraphicsPickerCollectionCfg a3("Sources", "Sources");
	ot::GraphicsPickerCollectionCfg a4("ActiveElements", "Active Elements");
	ot::GraphicsPickerCollectionCfg a5("SubcircuitElements", "Subcircuit Elements");
	ot::GraphicsPickerCollectionCfg a6("Labels", "Labels");

	a1.addItem(EntityBlockCircuitResistor::className(), "Resistor", "CircuitElementImages/ResistorBG.png");
	a1.addItem(EntityBlockCircuitCapacitor::className(),"Capacitor", "CircuitElementImages/Capacitor.png");
	a1.addItem(EntityBlockCircuitInductor::className(), "Inductor", "CircuitElementImages/Inductor.png");
	a1.addItem(EntityBlockCircuitGND::className(), "GND", "CircuitElementImages/GND.png");
	a1.addItem(EntityBlockCircuitTransmissionLine::className(), "Transmission Line", "CircuitElementImages/TranLine.png");

	a2.addItem(EntityBlockCircuitVoltageMeter::className(), "Voltage Meter", "CircuitElementImages/VoltMeter.png");
	a2.addItem(EntityBlockCircuitCurrentMeter::className(), "Current Meter", "CircuitElementImages/CurrentMeter.png");

	a3.addItem(EntityBlockCircuitVoltageSource::className(), "Voltage Source", "CircuitElementImages/VoltageSource.png");
	a3.addItem(EntityBlockCircuitBehavioralSource::className(), "Behavioral Source (ASRC)", "CircuitElementImages/BehavioralSource.png");
	

	a4.addItem(EntityBlockCircuitDiode::className(), "Diode", "CircuitElementImages/Diod2.png");
	
	a5.addItem(EntityBlockCircuitSubcircuit::className(), "Subcircuit", "CircuitElementImages/Subcircuit.png");
	a5.addItem(EntityBlockCircuitTerminal::className(), "Subcircuit Terminal", "CircuitElementImages/Terminal.png");

	a6.addItem(EntityBlockCircuitLabel::className(), "Net Label", "CircuitElementImages/Label.png");

	a.addChildCollection(std::move(a1));
	a.addChildCollection(std::move(a2));
	a.addChildCollection(std::move(a3));
	a.addChildCollection(std::move(a4));
	a.addChildCollection(std::move(a5));
	a.addChildCollection(std::move(a6));

	graphicsPicker.addCollection(std::move(a));
	graphicsPicker.setPickerKey(OT_INFO_SERVICE_TYPE_CircuitSimulatorService);
	return graphicsPicker;
}

void BlockEntityHandler::createResultCurves(std::string solverName, std::string simulationType, std::string circuitName, bool outputTimesteps)
{
	OT_LOG_D("=== createResultCurves START === solverName=" + solverName + ", simulationType=" + simulationType);

	std::map<std::string, std::vector<double>>& resultVectors = SimulationResults::getInstance()->getResultMap();

	if (resultVectors.empty()) {
		OT_LOG_E("No result vectors available");
		return;
	}

	OT_LOG_D("ResultVectors size: " + std::to_string(resultVectors.size()));

	// Normalize simulation type to uppercase for comparison
	std::transform(simulationType.begin(), simulationType.end(), simulationType.begin(), ::tolower);

	std::vector<double> xValues;
	std::string normalizedSimType;

	if (simulationType == ".dc") {
		auto it = resultVectors.find("v-sweep");
		if (it != resultVectors.end()) {
			xValues = std::move(it->second);
			resultVectors.erase(it);
		}
		else {
			OT_LOG_E("No v-sweep vector found");
			return;
		}
		normalizedSimType = "DC";
	}
	else if (simulationType == ".tran") {
		auto it = resultVectors.find("time");
		if (it != resultVectors.end()) {
			xValues = std::move(it->second);
			resultVectors.erase(it);
		}
		else {
			OT_LOG_E("No time vector found");
			return;
		}
		normalizedSimType = "TRAN";
	}
	else if (simulationType == ".ac") {
		auto it = resultVectors.find("frequency");
		if (it != resultVectors.end()) {
			xValues = std::move(it->second);
			resultVectors.erase(it);
		}
		else {
			OT_LOG_E("No frequency vector found");
			return;
		}
		normalizedSimType = "AC";
	}
	else {
		OT_LOG_E("Unknown simulation type: " + simulationType);
		return;
	}

	if (xValues.empty()) {
		OT_LOG_E("X-values are empty for simulation type: " + normalizedSimType);
		return;
	}

	std::string solverNameShort = solverName;
	size_t posSlash = solverName.find_last_of('/');
	if (posSlash != std::string::npos) {
		solverNameShort = solverName.substr(posSlash + 1);
	}

	MetadataParameter baseParameter;
	baseParameter.typeName = ot::TypeNames::getDoubleTypeName();
	baseParameter.parameterName = (normalizedSimType == "DC" ? "sweep" : 
									normalizedSimType == "TRAN" ? "time" : "frequency");
	baseParameter.parameterLabel = baseParameter.parameterName; 
	baseParameter.unit = normalizedSimType == "DC" ? "V" : 
						  normalizedSimType == "TRAN" ? "s" : "hz";
	for (const double& value : xValues) {
		baseParameter.values.push_back(ot::Variable(value));
	}

	if (baseParameter.values.empty()) {
		OT_LOG_E("Failed to populate parameter values for curves");
		return;
	}

	OT_LOG_D("BaseParameter created: name=" + baseParameter.parameterName + ", label=" + baseParameter.parameterLabel 
		+ ", unit=" + baseParameter.unit + ", #values=" + std::to_string(baseParameter.values.size()));

	if (resultVectors.empty()) {
		OT_LOG_E("No result vectors remaining after extracting sweep/time/frequency axis");
		return;
	}

	const std::string seriesEntityPath = ot::FolderNames::DatasetFolder + "/" + solverNameShort;
	const std::string plotFolderPath = solverName + "/" + "Results";
	const std::string plotNameVoltage = "/" + normalizedSimType + "-Voltage";
	const std::string plotNameCurrent = "/" + normalizedSimType + "-Current";
	const std::string plotNameTimestep = "/" + normalizedSimType + "-Timestep";
	const std::string fullPlotNameVoltage = plotFolderPath + plotNameVoltage;
	const std::string fullPlotNameCurrent = plotFolderPath + plotNameCurrent;
	const std::string fullPlotNameTimestep = plotFolderPath + plotNameTimestep;

	std::list<std::string> entitiesToDelete = { seriesEntityPath, fullPlotNameVoltage, fullPlotNameCurrent };
	if (normalizedSimType == "TRAN") {
		entitiesToDelete.push_back(fullPlotNameTimestep);
	}
	ot::ModelServiceAPI::deleteEntitiesFromModel(entitiesToDelete, false);

	ResultCollectionExtender extender(Application::instance());

	ot::PainterRainbowIterator rainbowPainterIt;
	auto& nameMap = Application::instance()->getNGSpice().getElementNamingRegistry().getNetlistToCustomMap();


	OT_LOG_D("Starting to create curves. Total result vectors: " + std::to_string(resultVectors.size()));

	std::shared_ptr<ParameterDescription> sharedParameterDescr(new ParameterDescription(baseParameter, false));
	
	// Collect all dataset descriptions
	std::list<DatasetDescription> allCurveDescriptions;
	std::vector<std::string> curveTargetPlots;
	size_t voltageCurveCount = 0;
	size_t currentCurveCount = 0;
	auto isCurrentVector = [](const std::string& _vecName) {
		const std::string lower = ElementNamingRegistry::toLowercase(_vecName);
		return lower.find("#branch") != std::string::npos ||
			(lower.rfind("i(", 0) == 0 && lower.back() == ')') ||
			(lower.size() >= 3 && (lower.substr(lower.size() - 3) == "#i1" || lower.substr(lower.size() - 3) == "#i2"));
	};
	
	// Process Voltage Curves
	for (auto& resultPair : resultVectors) {
		if (resultPair.second.empty()) continue;

		bool isVoltage = !isCurrentVector(resultPair.first);
		if (!isVoltage) continue;

		std::unique_ptr<QuantityDescriptionCurve> quantity(new QuantityDescriptionCurve());
		quantity->reserveDatapointSize(resultPair.second.size());
		for (const double& value : resultPair.second) {
			quantity->addDatapoint(ot::Variable(value));
		}
		resultPair.second.clear();
		resultPair.second.shrink_to_fit();

		DatasetDescription dataset;
		dataset.addParameterDescription(sharedParameterDescr);

		std::string key = ElementNamingRegistry::toLowercase(resultPair.first);
		std::size_t branchPos = key.find("#branch");
		if (branchPos != std::string::npos) {
			key = key.substr(0, branchPos);
		}
		else if (key.rfind("i(", 0) == 0 && key.back() == ')') {
			key = key.substr(2, key.size() - 3);
		}
		std::string displayName = (nameMap.find(key) != nameMap.end()) ? nameMap.at(key) : resultPair.first;
		std::replace(displayName.begin(), displayName.end(), '/', '.');
		std::string curveName = displayName + "-" + normalizedSimType;


		quantity->setName(curveName);
		quantity->defineQuantityAsSingle(ot::TypeNames::getDoubleTypeName(), "V");
		++voltageCurveCount;

		// Set the quantity label for Y-axis display (curve name with unit)
		quantity->getMetadataQuantity().quantityLabel = curveName + " [V]";

		QuantityDescriptionCurve* quantityPtr = quantity.release();
		dataset.setQuantityDescription(quantityPtr);

		allCurveDescriptions.push_back(std::move(dataset));
		curveTargetPlots.push_back(fullPlotNameVoltage);
	}
	
	// Process Current Curves
	for (auto& resultPair : resultVectors) {
		if (resultPair.second.empty()) continue;

		bool isVoltage = !isCurrentVector(resultPair.first);
		if (isVoltage) continue;

		std::unique_ptr<QuantityDescriptionCurve> quantity(new QuantityDescriptionCurve());
		quantity->reserveDatapointSize(resultPair.second.size());
		for (const double& value : resultPair.second) {
			quantity->addDatapoint(ot::Variable(value));
		}
	
		resultPair.second.clear();
		resultPair.second.shrink_to_fit();

		DatasetDescription dataset;
		dataset.addParameterDescription(sharedParameterDescr);
		std::string key = ElementNamingRegistry::toLowercase(resultPair.first);
		std::size_t branchPos = key.find("#branch");
		if (branchPos != std::string::npos) {
			key = key.substr(0, branchPos);
		}
		else if (key.rfind("i(", 0) == 0 && key.back() == ')') {
			key = key.substr(2, key.size() - 3);
		}
		std::string displayName = (nameMap.find(key) != nameMap.end()) ? nameMap.at(key) : resultPair.first;
		std::replace(displayName.begin(), displayName.end(), '/', '.');
		std::string curveName = displayName + "-" + normalizedSimType;

		quantity->setName(curveName);
		quantity->defineQuantityAsSingle(ot::TypeNames::getDoubleTypeName(), "A");
		++currentCurveCount;

		// Set the quantity label for Y-axis display (curve name with unit)
		quantity->getMetadataQuantity().quantityLabel = curveName + " [I]";

		QuantityDescriptionCurve* quantityPtr = quantity.release();
		dataset.setQuantityDescription(quantityPtr);

		allCurveDescriptions.push_back(std::move(dataset));
		curveTargetPlots.push_back(fullPlotNameCurrent);
	}

	// Process Timestep Curve (optional, TRAN only)
	bool hasTimestep = false;
	if (normalizedSimType == "TRAN" && outputTimesteps && xValues.size() >= 2) {
		std::unique_ptr<QuantityDescriptionCurve> quantity(new QuantityDescriptionCurve());
		quantity->reserveDatapointSize(xValues.size());
		quantity->addDatapoint(ot::Variable(xValues[1] - xValues[0]));
		for (size_t i = 1; i < xValues.size(); ++i) {
			quantity->addDatapoint(ot::Variable(xValues[i] - xValues[i - 1]));
		}

		DatasetDescription dataset;
		dataset.addParameterDescription(sharedParameterDescr);

		const std::string curveName = "Timestep";
		quantity->setName(curveName);
		quantity->defineQuantityAsSingle(ot::TypeNames::getDoubleTypeName(), "s");
		quantity->getMetadataQuantity().quantityLabel = curveName + " [s]";

		dataset.setQuantityDescription(quantity.release());
		allCurveDescriptions.push_back(std::move(dataset));
		curveTargetPlots.push_back(fullPlotNameTimestep);
		hasTimestep = true;
	}
	xValues.clear();

	if (allCurveDescriptions.empty()) {
		OT_LOG_E("No curves generated.");
		return;
	}

	//extender.registerCallbacks(
	//	ot::EntityCallbackBase::Callback::Properties |
	//	ot::EntityCallbackBase::Callback::Selection |
	//	ot::EntityCallbackBase::Callback::DataNotify,
	//	Application::instance()->getServiceName()
	//);
	extender.setSaveModel(false);

	std::string seriesName = createNewUniqueTopologyName(ot::FolderNames::DatasetFolder, solverNameShort);
	uint64_t seriesMetadataIndex = extender.buildSeriesMetadata(allCurveDescriptions, seriesName);
	extender.storeCampaignChanges();

	const MetadataSeries* series = extender.findMetadataSeries(seriesMetadataIndex);

	const bool hasVoltages = (voltageCurveCount > 0);
	const bool hasCurrents = (currentCurveCount > 0);

	auto modelComponent = Application::instance()->getModelComponent();

	if (hasVoltages) {
		EntityResult1DPlot newPlotVoltages(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
		newPlotVoltages.setName(fullPlotNameVoltage);
		newPlotVoltages.createProperties();

		ot::Plot1DCfg plotCfg;
		plotCfg.setTitle("Voltages");
		plotCfg.setXAxisParameter(sharedParameterDescr->getMetadataParameter().parameterLabel);
		plotCfg.setYAxisLabel("Voltage [V]");
		plotCfg.setYAxisLabelAutoDetermine(false);
		newPlotVoltages.setStaticCurveQueryOptions(plotCfg);
		newPlotVoltages.storeToDataBase();
		modelComponent->addNewTopologyEntity(newPlotVoltages.getEntityID(), newPlotVoltages.getEntityStorageVersion(), false);
	}
	
	if (hasCurrents) {
		EntityResult1DPlot newPlotCurrents(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
		newPlotCurrents.setName(fullPlotNameCurrent);
		newPlotCurrents.createProperties();

		ot::Plot1DCfg plotCfg;
		plotCfg.setTitle("Currents");
		plotCfg.setXAxisParameter(sharedParameterDescr->getMetadataParameter().parameterLabel);
		plotCfg.setYAxisLabel("Current [A]");
		plotCfg.setYAxisLabelAutoDetermine(false);
		newPlotCurrents.setStaticCurveQueryOptions(plotCfg);
		newPlotCurrents.storeToDataBase();
		modelComponent->addNewTopologyEntity(newPlotCurrents.getEntityID(), newPlotCurrents.getEntityStorageVersion(), false);
	}

	if (hasTimestep) {
		EntityResult1DPlot newPlotTimestep(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
		newPlotTimestep.setName(fullPlotNameTimestep);
		newPlotTimestep.createProperties();

		ot::Plot1DCfg plotCfg;
		plotCfg.setTitle("Timestep");
		plotCfg.setXAxisParameter(sharedParameterDescr->getMetadataParameter().parameterLabel);
		plotCfg.setYAxisLabel("Timestep [s]");
		plotCfg.setYAxisLabelAutoDetermine(false);
		newPlotTimestep.setStaticCurveQueryOptions(plotCfg);
		newPlotTimestep.storeToDataBase();
		modelComponent->addNewTopologyEntity(newPlotTimestep.getEntityID(), newPlotTimestep.getEntityStorageVersion(), false);
	}

	const size_t totalCurves = allCurveDescriptions.size();
	if (_uiComponent != nullptr)
	{
		_uiComponent->setProgressInformation("Saving result curves", false);
		_uiComponent->setProgress(0);
	}

	// Create and push curves
	size_t curveIdx = 0;
	for (DatasetDescription& dataDescription : allCurveDescriptions)
	{
		extender.processDataPoints(&dataDescription, seriesMetadataIndex);

		std::string fullName = dataDescription.getQuantityDescription()->getName();
		const std::string& targetPlot = curveTargetPlots[curveIdx++];

		ot::Plot1DCurveCfg curveConfig;
		curveConfig.setTitle(fullName);
		curveConfig.setLinePenPainter(rainbowPainterIt.getNextPainter().release());
		curveConfig.setEntityName(targetPlot + "/" + fullName);

		CurveFactory::addToConfig(*series, dataDescription.getQuantityDescription()->getMetadataQuantity(), curveConfig, Application::instance(), &extender);

		EntityResult1DCurve newCurve(modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
		newCurve.setName(curveConfig.getEntityName());
		newCurve.createProperties();
		newCurve.setStaticCurveQueryOptions(curveConfig);
		newCurve.storeToDataBase();

		modelComponent->addNewTopologyEntity(newCurve.getEntityID(), newCurve.getEntityStorageVersion(), false);

		if (_uiComponent != nullptr && totalCurves > 0)
		{
			_uiComponent->setProgress(static_cast<int>((curveIdx * 100) / totalCurves));
		}
	}

	modelComponent->storeNewEntities("Created new plots", false);

	OT_LOG_D("=== createResultCurves END ===");
}

const std::string BlockEntityHandler::getInitialCircuitName() const {
	return this->m_initialCircuitName;
}
