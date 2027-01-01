// @otlicense
// File: PalaceResultManager.cpp
// 
// License:
// Copyright 2026 by OpenTwin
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

#include "PalaceResultManager.h"
#include "Application.h"

// OpenTwin headers
#include "OTCore/FolderNames.h"
#include "OTCore/Logging/Logger.h"
#include "OTCore/MetadataHandle/MetadataParameter.h"
#include "OTCore/MetadataHandle/MetadataSeries.h"
#include "OTCore/TextEncoding.h"
#include "OTCore/TypeNames.h"
#include "OTGui/Painter/PainterRainbowIterator.h"
#include "OTGui/Plot/Plot1DCfg.h"
#include "OTGui/Plot/Plot1DCurveCfg.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityFileCSV.h"
#include "OTModelEntities/EntityParameter.h"
#include "OTModelEntities/EntityResult1DCurve.h"
#include "OTModelEntities/EntityResult1DPlot.h"
#include "OTModelEntities/EntityResultText.h"
#include "OTModelEntities/Properties/EntityProperties.h"
#include "OTResultDataAccess/CurveFactory.h"
#include "OTResultDataAccess/ResultCollection/ResultCollectionExtender.h"
#include "OTResultDataAccess/SerialisationInterfaces/ParameterDescription.h"
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescription.h"
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"
#include "OTServiceFoundation/ModelComponent.h"

// C++ headers
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace {

std::string sanitizeCsvCell(std::string _text) {
	// Replace commas or newlines inside headers so simple comma-delimited CSV parsing stays unambiguous
	for (char& ch : _text) {
		if (ch == ',' || ch == '\r' || ch == '\n') {
			ch = ' ';
		}
	}
	return _text;
}

std::string serializeTableToCsv(
	const std::vector<std::string>& _headers,
	const std::vector<std::vector<double>>& _rows,
	int _precision = 9
) {
	std::ostringstream oss;
	oss.imbue(std::locale::classic());

	for (std::size_t col = 0; col < _headers.size(); ++col) {
		if (col > 0) {
			oss << ",";
		}
		oss << sanitizeCsvCell(_headers[col]);
	}
	oss << "\n";

	for (const auto& row : _rows) {
		for (std::size_t col = 0; col < row.size(); ++col) {
			if (col > 0) {
				oss << ",";
			}
			oss << std::setprecision(_precision) << row[col];
		}
		oss << "\n";
	}

	return oss.str();
}

std::string stripLeadingSolversPrefix(const std::string& _entityName) {
	constexpr const char* kPrefix = "Solvers/";
	if (_entityName.rfind(kPrefix, 0) == 0) {
		return _entityName.substr(8);
	}
	return _entityName;
}

std::string sanitizeCurveLeafName(std::string _name) {
	for (char& ch : _name) {
		if (ch == '/' || ch == '\\' || ch == '\r' || ch == '\n') {
			ch = '_';
		}
	}
	return _name;
}

std::string inferScalarUnitFromColumnName(const std::string& _colName) {
	if (_colName.find("(dB)") != std::string::npos) {
		return "dB";
	}
	if (_colName.find("(deg") != std::string::npos) {
		return "deg.";
	}
	return "";
}

} // namespace

PalaceResultManager::PalaceResultManager(Application* _application)
	: m_application(_application)
{
}

PalaceTabularDataset PalaceResultManager::buildEigenmodesTable(const std::vector<EigenmodeEntry>& _modes) {
	PalaceTabularDataset ds;
	ds.relativeResultPath = "Results/Eigenmodes";
	ds.fileName = "eig.csv";
	ds.headers = {
		"Mode",
		"Re{f} (GHz)",
		"Im{f} (GHz)",
		"Q",
		"Error (Bkwd.)",
		"Error (Abs.)"
	};

	ds.rows.reserve(_modes.size());
	for (const auto& m : _modes) {
		ds.rows.push_back({
			static_cast<double>(m.modeIndex),
			m.freqReGHz,
			m.freqImGHz,
			m.qFactor,
			m.errorBackward,
			m.errorAbsolute
		});
	}

	ds.normalizedCsvText = serializeTableToCsv(ds.headers, ds.rows, 9);
	return ds;
}

PalaceTabularDataset PalaceResultManager::buildCapacitanceTable(const CapacitanceMatrixResult& _cap) {
	PalaceTabularDataset ds;
	ds.relativeResultPath = "Results/Capacitance Matrix";
	ds.fileName = "terminal-C.csv";

	ds.headers.reserve(_cap.columnHeaders.size() + 1U);
	ds.headers.push_back("Terminal");
	for (const auto& col : _cap.columnHeaders) {
		ds.headers.push_back(col);
	}

	ds.rows.reserve(_cap.matrixFarad.size());
	for (std::size_t i = 0; i < _cap.matrixFarad.size(); ++i) {
		std::vector<double> row;
		row.reserve(_cap.matrixFarad[i].size() + 1U);
		const int termIndex = (i < _cap.terminalIndices.size())
			? _cap.terminalIndices[i]
			: static_cast<int>(i + 1U);
		row.push_back(static_cast<double>(termIndex));
		for (double val : _cap.matrixFarad[i]) {
			row.push_back(val);
		}
		ds.rows.push_back(std::move(row));
	}

	ds.normalizedCsvText = serializeTableToCsv(ds.headers, ds.rows, 9);
	return ds;
}

PalaceTabularDataset PalaceResultManager::buildSParametersTable(const SParameterTable& _sparam) {
	PalaceTabularDataset ds;
	ds.relativeResultPath = "Results/S-Parameters (Table)";
	ds.fileName = "port-S.csv";

	ds.headers.reserve(_sparam.series.size() + 1U);
	ds.headers.push_back("f (GHz)");
	for (const auto& s : _sparam.series) {
		ds.headers.push_back(s.columnName);
	}

	const std::size_t numRows = _sparam.frequenciesGHz.size();
	ds.rows.reserve(numRows);
	for (std::size_t r = 0; r < numRows; ++r) {
		std::vector<double> row;
		row.reserve(_sparam.series.size() + 1U);
		row.push_back(_sparam.frequenciesGHz[r]);
		for (const auto& s : _sparam.series) {
			row.push_back(r < s.values.size() ? s.values[r] : 0.0);
		}
		ds.rows.push_back(std::move(row));
	}

	ds.normalizedCsvText = serializeTableToCsv(ds.headers, ds.rows, 9);
	return ds;
}

std::vector<PalaceSParameterCurve> PalaceResultManager::buildSParameterCurves(const SParameterTable& _sparam) {
	std::vector<PalaceSParameterCurve> curves;
	if (_sparam.frequenciesGHz.empty() || _sparam.series.empty()) {
		return curves;
	}

	static const std::regex kMagDbRegex(R"(^\s*\|S\[(\d+)\]\[(\d+)\]\|\s*\(dB\)\s*$)");
	static const std::regex kPhaseDegRegex(R"(^\s*arg\(S\[(\d+)\]\[(\d+)\]\)\s*\(deg\.?\)\s*$)");
	constexpr double kPi = 3.14159265358979323846;

	struct SParamPair {
		int magSeriesIndex = -1;
		int phaseSeriesIndex = -1;
	};

	std::map<std::pair<int, int>, SParamPair> pairMap;
	for (std::size_t idx = 0; idx < _sparam.series.size(); ++idx) {
		const std::string& colName = _sparam.series[idx].columnName;
		std::smatch match;
		if (std::regex_match(colName, match, kMagDbRegex)) {
			const auto key = std::make_pair(std::stoi(match[1].str()), std::stoi(match[2].str()));
			pairMap[key].magSeriesIndex = static_cast<int>(idx);
		} else if (std::regex_match(colName, match, kPhaseDegRegex)) {
			const auto key = std::make_pair(std::stoi(match[1].str()), std::stoi(match[2].str()));
			pairMap[key].phaseSeriesIndex = static_cast<int>(idx);
		}
	}

	std::set<std::size_t> consumedIndices;
	for (const auto& [portPair, indices] : pairMap) {
		if (indices.magSeriesIndex < 0 || indices.phaseSeriesIndex < 0) {
			continue;
		}
		const auto magIdx = static_cast<std::size_t>(indices.magSeriesIndex);
		const auto phaseIdx = static_cast<std::size_t>(indices.phaseSeriesIndex);
		const auto& magValues = _sparam.series[magIdx].values;
		const auto& phaseValues = _sparam.series[phaseIdx].values;
		const std::size_t count = std::min({ _sparam.frequenciesGHz.size(), magValues.size(), phaseValues.size() });
		if (count == 0) {
			continue;
		}

		PalaceSParameterCurve curve;
		curve.curveLabel = "S" + std::to_string(portPair.first) + "," + std::to_string(portPair.second);
		curve.plotCategory = "S-Parameter";
		curve.unit = "";
		curve.isComplex = true;
		curve.frequenciesGHz.assign(_sparam.frequenciesGHz.begin(), _sparam.frequenciesGHz.begin() + count);
		curve.values.reserve(count);
		for (std::size_t k = 0; k < count; ++k) {
			const double magnitude = std::pow(10.0, magValues[k] / 20.0);
			const double phaseRad = phaseValues[k] * (kPi / 180.0);
			curve.values.emplace_back(magnitude * std::cos(phaseRad), magnitude * std::sin(phaseRad));
		}

		curves.push_back(std::move(curve));
		consumedIndices.insert(magIdx);
		consumedIndices.insert(phaseIdx);
	}

	// Fallback for any unpaired columns (e.g. magnitude-only CSV exports)
	for (std::size_t idx = 0; idx < _sparam.series.size(); ++idx) {
		if (consumedIndices.count(idx) != 0) {
			continue;
		}
		const auto& s = _sparam.series[idx];
		const std::size_t count = std::min(_sparam.frequenciesGHz.size(), s.values.size());
		if (count == 0) {
			continue;
		}

		PalaceSParameterCurve curve;
		curve.curveLabel = sanitizeCurveLeafName(s.columnName);
		curve.plotCategory = "S-Parameter";
		curve.unit = inferScalarUnitFromColumnName(s.columnName);
		curve.isComplex = false;
		curve.frequenciesGHz.assign(_sparam.frequenciesGHz.begin(), _sparam.frequenciesGHz.begin() + count);
		curve.values.reserve(count);
		for (std::size_t k = 0; k < count; ++k) {
			curve.values.emplace_back(s.values[k], 0.0);
		}
		curves.push_back(std::move(curve));
	}

	return curves;
}

std::vector<PalaceSParameterCurve> PalaceResultManager::collectSParameterCurvesFromPostpro(const fs::path& _postproDir) {
	std::vector<PalaceSParameterCurve> allCurves;
	if (_postproDir.empty() || !fs::exists(_postproDir)) {
		return allCurves;
	}

	std::vector<fs::path> portSFiles;
	std::error_code ec;
	for (const auto& entry : fs::recursive_directory_iterator(_postproDir, ec)) {
		if (ec || !entry.is_regular_file()) {
			continue;
		}
		if (entry.path().filename().string() == "port-S.csv") {
			portSFiles.push_back(entry.path());
		}
	}
	std::sort(portSFiles.begin(), portSFiles.end());

	for (std::size_t idx = 0; idx < portSFiles.size(); ++idx) {
		const SParameterTable sparam = PalaceResultParser::parseSParametersCsv(portSFiles[idx]);
		auto curves = buildSParameterCurves(sparam);
		for (auto& curve : curves) {
			if (portSFiles.size() > 1U) {
				curve.plotCategory += " (" + std::to_string(idx + 1U) + ")";
			}
			allCurves.push_back(std::move(curve));
		}
	}

	return allCurves;
}

std::list<DatasetDescription> PalaceResultManager::buildDatasetDescriptionsForCurves(
	const std::vector<PalaceSParameterCurve>& _curves,
	const std::map<std::string, double>& _sweepParameters
) {
	std::list<DatasetDescription> descriptions;

	for (const auto& curve : _curves) {
		if (curve.frequenciesGHz.empty() || curve.values.empty()) {
			continue;
		}

		std::list<std::shared_ptr<ParameterDescription>> parameterDescriptions;

		MetadataParameter freqParam;
		freqParam.parameterName = "Frequency";
		freqParam.unit = "GHz";
		freqParam.typeName = ot::TypeNames::getDoubleTypeName();
		for (double freqGHz : curve.frequenciesGHz) {
			freqParam.values.push_back(ot::Variable(freqGHz));
		}
		parameterDescriptions.push_back(std::make_shared<ParameterDescription>(freqParam, false));

		for (const auto& [paramName, paramValue] : _sweepParameters) {
			MetadataParameter sweepParam;
			sweepParam.parameterName = paramName;
			sweepParam.typeName = ot::TypeNames::getDoubleTypeName();
			sweepParam.values = { ot::Variable(paramValue) };
			parameterDescriptions.push_back(std::make_shared<ParameterDescription>(sweepParam, true));
		}

		auto quantity = std::make_unique<QuantityDescriptionCurve>();
		if (curve.isComplex) {
			quantity->defineQuantityAsComplex(ot::ComplexNumberFormat::Cartesian, ot::TypeNames::getDoubleTypeName(), "", "");
			quantity->reserveDatapointSize(curve.values.size());
			for (const auto& sample : curve.values) {
				ot::Variable entry(sample);
				quantity->addDatapoint(std::move(entry));
			}
		} else {
			quantity->defineQuantityAsSingle(ot::TypeNames::getDoubleTypeName(), curve.unit);
			quantity->reserveDatapointSize(curve.values.size());
			for (const auto& sample : curve.values) {
				quantity->addDatapoint(ot::Variable(sample.real()));
			}
		}
		quantity->setName(curve.plotCategory + "/" + curve.curveLabel);

		DatasetDescription desc;
		desc.addParameterDescriptions(parameterDescriptions);
		desc.setQuantityDescription(quantity.release());
		descriptions.push_back(std::move(desc));
	}

	return descriptions;
}

std::vector<PalaceTabularDataset> PalaceResultManager::collectTabularResultsFromPostpro(const fs::path& _postproDir) {
	std::vector<PalaceTabularDataset> datasets;
	if (_postproDir.empty() || !fs::exists(_postproDir)) {
		return datasets;
	}

	std::vector<fs::path> eigFiles;
	std::vector<fs::path> capFiles;
	std::vector<fs::path> portSFiles;

	std::error_code ec;
	for (const auto& entry : fs::recursive_directory_iterator(_postproDir, ec)) {
		if (ec || !entry.is_regular_file()) {
			continue;
		}
		const std::string fname = entry.path().filename().string();
		if (fname == "eig.csv") {
			eigFiles.push_back(entry.path());
		} else if (fname == "terminal-C.csv") {
			capFiles.push_back(entry.path());
		} else if (fname == "port-S.csv") {
			portSFiles.push_back(entry.path());
		}
	}

	std::sort(eigFiles.begin(), eigFiles.end());
	std::sort(capFiles.begin(), capFiles.end());
	std::sort(portSFiles.begin(), portSFiles.end());

	for (std::size_t idx = 0; idx < eigFiles.size(); ++idx) {
		const auto modes = PalaceResultParser::parseEigenmodesCsv(eigFiles[idx]);
		if (!modes.empty()) {
			PalaceTabularDataset ds = buildEigenmodesTable(modes);
			if (eigFiles.size() > 1U) {
				ds.relativeResultPath += " (" + std::to_string(idx + 1U) + ")";
			}
			datasets.push_back(std::move(ds));
		}
	}

	for (std::size_t idx = 0; idx < capFiles.size(); ++idx) {
		const auto cap = PalaceResultParser::parseCapacitanceMatrixCsv(capFiles[idx]);
		if (!cap.matrixFarad.empty()) {
			PalaceTabularDataset ds = buildCapacitanceTable(cap);
			if (capFiles.size() > 1U) {
				ds.relativeResultPath += " (" + std::to_string(idx + 1U) + ")";
			}
			datasets.push_back(std::move(ds));
		}
	}

	for (std::size_t idx = 0; idx < portSFiles.size(); ++idx) {
		const auto sparam = PalaceResultParser::parseSParametersCsv(portSFiles[idx]);
		if (!sparam.frequenciesGHz.empty()) {
			PalaceTabularDataset ds = buildSParametersTable(sparam);
			if (portSFiles.size() > 1U) {
				ds.relativeResultPath += " (" + std::to_string(idx + 1U) + ")";
			}
			datasets.push_back(std::move(ds));
		}
	}

	return datasets;
}

void PalaceResultManager::configureCsvEntity(
	EntityFileCSV& _csvEntity,
	const std::string& _fullEntityName,
	const PalaceTabularDataset& _dataset
) {
	_csvEntity.setName(_fullEntityName);
	_csvEntity.setTreeItemEditable(false);
	_csvEntity.setFileProperties(_fullEntityName, _dataset.fileName, "csv");
	_csvEntity.setTextEncoding(ot::TextEncoding::EncodingStandard::UTF8);
	_csvEntity.setRowDelimiter("\\n");
	_csvEntity.setColumnDelimiter(",");

	// EntityFileCSV initializes the decimal point from std::locale(""), which is ',' on German Windows hosts.
	// Force C-locale '.' to match the normalized AWS Palace CSV payload.
	if (auto* decProp = dynamic_cast<EntityPropertiesSelection*>(_csvEntity.getProperties().getProperty("Decimal point character"))) {
		decProp->setValue(".");
	}
	_csvEntity.getProperties().forceResetUpdateForAllProperties();
}

std::string PalaceResultManager::buildSolverOutputLogDocument(
	const PalaceExecutionResult& _runResult,
	const PalaceStoredResultsSummary& _storedSummary
) {
	std::ostringstream oss;
	oss.imbue(std::locale::classic());
	oss << _runResult.rawConsoleLog;

	if (_runResult.success) {
		oss << "\nAWS Palace solver completed successfully.\n";
	} else {
		oss << "\nERROR: AWS Palace solver failed (" << _runResult.errorMessage << ")\n";
	}

	if (!_storedSummary.createdEntityNames.empty()) {
		oss << "\nPersisted OpenTwin result entities (" << _storedSummary.createdEntityNames.size() << "):\n";
		for (const auto& name : _storedSummary.createdEntityNames) {
			oss << "  - " << name << "\n";
		}
	}

	for (const auto& warn : _storedSummary.warnings) {
		oss << "WARNING: " << warn << "\n";
	}

	return oss.str();
}

void PalaceResultManager::storeSingleCsvTableEntity(
	const std::string& _fullEntityName,
	const PalaceTabularDataset& _dataset,
	PalaceStoredResultsSummary& _summary
) {
	if (m_application == nullptr || m_application->getModelComponent() == nullptr) {
		throw std::runtime_error("PalaceResultManager::storeSingleCsvTableEntity: Model component is not connected.");
	}

	auto* modelComp = m_application->getModelComponent();
	const ot::UID dataUid = modelComp->createEntityUID();
	const ot::UID topoUid = modelComp->createEntityUID();

	EntityBinaryData dataEntity(dataUid, nullptr, nullptr, nullptr);
	dataEntity.setData(_dataset.normalizedCsvText.data(), _dataset.normalizedCsvText.size());
	dataEntity.storeToDataBase();

	EntityFileCSV csvEntity(topoUid, nullptr, nullptr, nullptr);
	configureCsvEntity(csvEntity, _fullEntityName, _dataset);
	csvEntity.setDataEntity(dataEntity);
	csvEntity.storeToDataBase();

	modelComp->addNewTopologyEntity(csvEntity.getEntityID(), csvEntity.getEntityStorageVersion(), false);
	modelComp->addNewDataEntity(dataEntity.getEntityID(), dataEntity.getEntityStorageVersion(), csvEntity.getEntityID());

	++_summary.tablesStored;
	_summary.createdEntityNames.push_back(_fullEntityName);
}

void PalaceResultManager::storeTabularResults(
	const std::string& _solverEntityName,
	const fs::path& _postproDir,
	PalaceStoredResultsSummary& _summary
) {
	std::vector<PalaceTabularDataset> datasets;
	try {
		datasets = collectTabularResultsFromPostpro(_postproDir);
	} catch (const std::exception& _e) {
		const std::string msg = std::string("Failed to collect CSV result tables: ") + _e.what();
		OT_LOG_W(msg);
		_summary.warnings.push_back(msg);
		return;
	}

	for (const auto& ds : datasets) {
		const std::string fullName = _solverEntityName + "/" + ds.relativeResultPath;
		try {
			storeSingleCsvTableEntity(fullName, ds, _summary);
		} catch (const std::exception& _e) {
			const std::string msg = "Failed to store result table '" + fullName + "': " + _e.what();
			OT_LOG_E(msg);
			_summary.warnings.push_back(msg);
		}
	}
}

std::map<std::string, double> PalaceResultManager::loadProjectNumericParameters() const {
	std::map<std::string, double> numericParams;
	const ot::UIDList paramIds = ot::ModelServiceAPI::getIDsOfFolderItemsOfType("Parameters", "EntityParameter", true);
	if (paramIds.empty()) {
		return numericParams;
	}

	std::list<ot::EntityInformation> paramInfos;
	ot::ModelServiceAPI::getEntityInformation(paramIds, paramInfos);
	DataBase::instance().prefetchDocumentsFromStorage(paramInfos);

	for (const auto& info : paramInfos) {
		std::unique_ptr<EntityBase> rawEntity(ot::EntityAPI::readEntityFromEntityIDandVersion(info.getEntityID(), info.getEntityVersion()));
		auto* paramEntity = dynamic_cast<EntityParameter*>(rawEntity.get());
		if (paramEntity == nullptr) {
			continue;
		}
		const std::string& fullName = paramEntity->getName();
		const std::string shortName = (fullName.rfind("Parameters/", 0) == 0)
			? fullName.substr(std::string("Parameters/").size())
			: fullName;
		numericParams[shortName] = paramEntity->getNumericValue();
	}

	return numericParams;
}

std::string PalaceResultManager::createUniqueSeriesName(const std::string& _baseSeriesName) const {
	const std::list<std::string> existing = ot::ModelServiceAPI::getListOfFolderItems(ot::FolderNames::DatasetFolder);
	std::string candidate = ot::FolderNames::DatasetFolder + "/" + _baseSeriesName;
	if (std::find(existing.begin(), existing.end(), candidate) == existing.end()) {
		return candidate;
	}

	int suffix = 1;
	do {
		candidate = ot::FolderNames::DatasetFolder + "/" + _baseSeriesName + " (" + std::to_string(suffix++) + ")";
	} while (std::find(existing.begin(), existing.end(), candidate) != existing.end());
	return candidate;
}

void PalaceResultManager::store1DResults(
	const std::string& _solverEntityName,
	const fs::path& _postproDir,
	PalaceStoredResultsSummary& _summary
) {
	std::vector<PalaceSParameterCurve> curves;
	try {
		curves = collectSParameterCurvesFromPostpro(_postproDir);
	} catch (const std::exception& _e) {
		const std::string msg = std::string("Failed to collect 1D S-parameter curves: ") + _e.what();
		OT_LOG_W(msg);
		_summary.warnings.push_back(msg);
		return;
	}

	if (curves.empty()) {
		return;
	}

	if (m_application == nullptr || m_application->getModelComponent() == nullptr) {
		const std::string msg = "PalaceResultManager::store1DResults: Model component is not connected.";
		OT_LOG_E(msg);
		_summary.warnings.push_back(msg);
		return;
	}

	auto* modelComp = m_application->getModelComponent();
	std::list<DatasetDescription> datasetDescriptions = buildDatasetDescriptionsForCurves(curves, loadProjectNumericParameters());
	if (datasetDescriptions.empty()) {
		return;
	}

	try {
		const std::string collectionName = DataBase::instance().getCollectionName();
		ResultCollectionExtender resultCollectionExtender(collectionName, *modelComp);
		resultCollectionExtender.registerCallbacks(
			ot::EntityCallbackBase::Callback::Properties |
			ot::EntityCallbackBase::Callback::Selection |
			ot::EntityCallbackBase::Callback::DataNotify,
			m_application->getServiceName()
		);
		resultCollectionExtender.setSaveModel(false);

		const std::string shortSolverName = stripLeadingSolversPrefix(_solverEntityName);
		const std::string seriesName = createUniqueSeriesName(shortSolverName);
		const uint64_t seriesMetadataIndex = resultCollectionExtender.buildSeriesMetadata(datasetDescriptions, seriesName);
		resultCollectionExtender.storeCampaignChanges();

		const MetadataSeries* series = resultCollectionExtender.findMetadataSeries(seriesMetadataIndex);
		if (series == nullptr) {
			const std::string msg = "Failed to locate newly created metadata series '" + seriesName + "'.";
			OT_LOG_W(msg);
			_summary.warnings.push_back(msg);
			return;
		}

		// Create one EntityResult1DPlot container per unique plot category
		std::map<std::string, ot::PainterRainbowIterator> rainbowIterators;
		for (const auto& curve : curves) {
			if (rainbowIterators.find(curve.plotCategory) != rainbowIterators.end()) {
				continue;
			}

			const std::string plotEntityName = _solverEntityName + "/1D Results/" + curve.plotCategory;
			EntityResult1DPlot newPlot(modelComp->createEntityUID(), nullptr, nullptr, nullptr);
			newPlot.setName(plotEntityName);
			newPlot.createProperties();

			ot::Plot1DCfg plotCfg;
			plotCfg.setTitle(curve.plotCategory);
			plotCfg.setXAxisParameter("Frequency");
			newPlot.setStaticCurveQueryOptions(plotCfg);
			newPlot.storeToDataBase();
			modelComp->addNewTopologyEntity(newPlot.getEntityID(), newPlot.getEntityStorageVersion(), false);

			rainbowIterators.emplace(curve.plotCategory, ot::PainterRainbowIterator{});
			_summary.createdEntityNames.push_back(plotEntityName);
		}

		// Store data points and create corresponding EntityResult1DCurve items
		for (DatasetDescription& desc : datasetDescriptions) {
			if (desc.getQuantityDescription() == nullptr) {
				continue;
			}
			const std::string fullName = desc.getQuantityDescription()->getName();
			try {
				resultCollectionExtender.processDataPoints(&desc, seriesMetadataIndex);

				const std::size_t slashPos = fullName.find_last_of('/');
				const std::string plotCategory = (slashPos != std::string::npos) ? fullName.substr(0, slashPos) : "S-Parameter";
				auto painterIt = rainbowIterators.find(plotCategory);
				if (painterIt == rainbowIterators.end()) {
					continue;
				}

				ot::Plot1DCurveCfg curveCfg;
				auto painter = painterIt->second.getNextPainter();
				curveCfg.setLinePenPainter(painter.release());
				curveCfg.setLinePenWidth(2.0);

				CurveFactory::addToConfig(*series, desc.getQuantityDescription()->getMetadataQuantity(), curveCfg, m_application, &resultCollectionExtender);

				const std::string curveEntityName = _solverEntityName + "/1D Results/" + fullName;
				EntityResult1DCurve newCurve(modelComp->createEntityUID(), nullptr, nullptr, nullptr);
				newCurve.setName(curveEntityName);
				newCurve.createProperties();
				newCurve.setStaticCurveQueryOptions(curveCfg);
				newCurve.storeToDataBase();

				modelComp->addNewTopologyEntity(newCurve.getEntityID(), newCurve.getEntityStorageVersion(), false);
				++_summary.curvesStored;
				_summary.createdEntityNames.push_back(curveEntityName);
			} catch (const std::exception& _e) {
				const std::string msg = "Failed to store 1D curve '" + fullName + "': " + _e.what();
				OT_LOG_E(msg);
				_summary.warnings.push_back(msg);
			}
		}
	} catch (const std::exception& _e) {
		const std::string msg = std::string("Failed to persist 1D S-parameter results: ") + _e.what();
		OT_LOG_E(msg);
		_summary.warnings.push_back(msg);
	}
}

void PalaceResultManager::storeSolverOutputLog(
	const std::string& _solverEntityName,
	const PalaceExecutionResult& _runResult,
	PalaceStoredResultsSummary& _summary
) {
	if (m_application == nullptr || m_application->getModelComponent() == nullptr) {
		OT_LOG_E("PalaceResultManager::storeSolverOutputLog: Model component is not connected.");
		return;
	}

	const std::string fullLogText = buildSolverOutputLogDocument(_runResult, _summary);
	const std::string outputEntityName = _solverEntityName + "/Output";
	auto* modelComp = m_application->getModelComponent();

	EntityResultText* logEntity = modelComp->addResultTextEntity(outputEntityName, fullLogText);
	if (logEntity != nullptr) {
		modelComp->addNewTopologyEntity(logEntity->getEntityID(), logEntity->getEntityStorageVersion(), false);
		modelComp->addNewDataEntity(logEntity->getTextDataStorageId(), logEntity->getTextDataStorageVersion(), logEntity->getEntityID());
		_summary.outputLogStored = true;
		_summary.createdEntityNames.push_back(outputEntityName);
	}
}

void PalaceResultManager::finalizeStoredEntities(const std::string& _changeComment) {
	if (m_application == nullptr || m_application->getModelComponent() == nullptr) {
		return;
	}
	m_application->getModelComponent()->storeNewEntities(_changeComment);
}
