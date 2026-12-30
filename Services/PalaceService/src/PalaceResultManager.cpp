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
#include "OTCore/Logging/Logger.h"
#include "OTCore/TextEncoding.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityFileCSV.h"
#include "OTModelEntities/EntityResultText.h"
#include "OTModelEntities/Properties/EntityProperties.h"
#include "OTServiceFoundation/ModelComponent.h"

// C++ headers
#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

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
