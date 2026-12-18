// @otlicense
// File: CSVSchemaImporter.cpp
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

#include "CSVSchemaImporter.h"
#include "Application.h"

#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTCore/FolderNames.h"

#include "OTCore/String.h"
#include "OTCore/DataFilter/RegexHelper.h"
#include "OTCore/EntityName.h"

#include "CategorisationFolderNames.h"
#include "OTResultDataAccess/SerialisationInterfaces/QuantityDescriptionCurve.h"
#include "TabledataToResultdataHandler.h"
#include "OTServiceFoundation/ProgressUpdater.h"
#include "OTCore/TimeFormatter.h"

#include "Documentation.h"
#include "OTModelEntities/EntityResultText.h"

void CSVSchemaImporter::execute()
{
	Documentation::INSTANCE()->ClearDocumentation();
	try
	{
		auto startPreprocessing = std::chrono::high_resolution_clock::now();
		// First we check the settings for the importer
		auto csvDatasetImporter = loadSelectedCSVImporter();
		if (csvDatasetImporter == nullptr)
		{
			OT_USER_LOG_E("Running the csv dataset import requires the selection of a single importer.");
			return;
		}

		std::string importerRunSettings = "Performing a data refinement of csv files. Selected settings:\n"
			"Metadata files added to the datasets by the chosen format of: " + csvDatasetImporter->getMetadataSelectionFormatString() + "\n"
			"CSV files are selected by the criteria: " + csvDatasetImporter->getCSVSelectionFormatString() + "\n"
			"New datasets are named by the format of: " + csvDatasetImporter->getNamingFormatString();
		OT_USER_LOG_I(importerRunSettings);

		std::list<std::unique_ptr<EntityFileCSV>> csvFiles;
		loadCSVFiles(csvFiles, *csvDatasetImporter.get());
		if (csvFiles.size() == 0)
		{
			OT_USER_LOG_E("No csv files found that are considered for refinement and match the selected format.");
			return;
		}
		OT_USER_LOG_I("Number of considered csv files: " + std::to_string(csvFiles.size()));

		std::string seriesClassificationName = csvDatasetImporter->getSelectedSeriesClassification();
		if (seriesClassificationName.empty())
		{
			OT_USER_LOG_E("No series classification selected.");
			return;
		}
		OT_USER_LOG_I("Using classification: " + seriesClassificationName);

		std::map<std::string, std::unique_ptr<EntityFileText>> metadataFiles;
		loadJsonFiles(metadataFiles, csvFiles, *csvDatasetImporter.get());
		bool interruptAtWarnings = csvDatasetImporter->interruptAtWarnings();
		if (csvDatasetImporter->getMetadataSelectionFormat() == EntityDatasetImporterCSV::MetadataSelectionFormat::SameName && metadataFiles.size() != csvFiles.size())
		{
			OT_USER_LOG_W("Failed to find a metadata file for every csv file.");
			if (interruptAtWarnings)
			{
				return;
			}
		}

		// Now we load and check the table selection ranges
		MetadataAssemblyData seriesMetadataAssemblyData(extractMetadataAssembly(seriesClassificationName));
		MetadataAssemblyData* parameter = seriesMetadataAssemblyData.m_next;
		MetadataAssemblyData* quantity = parameter->m_next;
		
		// Check of parameter and quantity selection ranges is moved down to ensure that we consider the json overrides first


		std::set<std::string> referencedTableNames;
		std::set<std::string> referencesWithoutEntireColumnOrRow;
		for (auto& selectionRange : parameter->m_allSelectionRanges)
		{
			referencedTableNames.insert(selectionRange->getTableName());
			if (!selectionRange->getSelectEntireColumn() && !selectionRange->getSelectEntireRow())
			{
				referencesWithoutEntireColumnOrRow.insert(selectionRange->getName());
			}
		}
		for (auto& selectionRange : quantity->m_allSelectionRanges)
		{
			referencedTableNames.insert(selectionRange->getTableName());
			if (!selectionRange->getSelectEntireColumn() && !selectionRange->getSelectEntireRow())
			{
				referencesWithoutEntireColumnOrRow.insert(selectionRange->getName());
			}
		}

		if (referencedTableNames.size() > 1)
		{
			std::string allReferencedTableNames;
			for (const std::string& referencedTableName : referencedTableNames)
			{
				allReferencedTableNames += referencedTableName + ", ";
			}
			OT_USER_LOG_E("Table ranges reference different tables: " + allReferencedTableNames.substr(0, allReferencedTableNames.size() - 2));
			return;
		}

		if (referencesWithoutEntireColumnOrRow.size() != 0)
		{
			std::string allReferencedTableNames;
			for (const std::string& referencedTableName : referencesWithoutEntireColumnOrRow)
			{
				allReferencedTableNames += referencedTableName + ", ";
			}
			OT_USER_LOG_W("Range(s) detected that does not select an entire column/row. If a explicit range is applied to a table that does not fit the range, it may lead to unexpected behaviour. Detected ranges: " + allReferencedTableNames.substr(0, allReferencedTableNames.size() - 2));
		}

		auto endPreprocessing = std::chrono::high_resolution_clock::now();
		auto durationPreprocessing = std::chrono::duration_cast<std::chrono::nanoseconds>(endPreprocessing - startPreprocessing);
		const std::string durationPreprocessingFormatted = TimeFormatter::formatDuration(durationPreprocessing);
		OT_USER_LOG_I("Preprocessing took: " + durationPreprocessingFormatted);
		// Now we start the creation of the datasets
		std::list<std::string> existingDatasetNames = ot::ModelServiceAPI::getListOfFolderItems(ot::FolderNames::DatasetFolder);
		ResultCollectionExtender resultCollectionExtender(Application::instance());

		ProgressUpdater updater(Application::instance()->getUiComponent(), "Importing data from csv files");
		uint32_t counter(1);
		updater.setTotalNumberOfSteps(static_cast<uint32_t>(csvFiles.size()));

		OT_USER_LOG_I("Refining data from csv file(s)");
		auto startProcessing = std::chrono::high_resolution_clock::now();
		ot::NewModelStateInfo newEntityInfos;

		size_t modelBatchSizes = 20;
		std::string modelStateMessageBase = "";
		if (csvFiles.size() > modelBatchSizes)
		{
			modelStateMessageBase = "Files: ";
		}

		auto createReportOnFailure = [&csvDatasetImporter]()
			{
				std::string fullReport = Documentation::INSTANCE()->GetFullDocumentation();
				EntityResultText report;
				report.setEntityID(Application::instance()->getModelComponent()->createEntityUID());
				const std::string reportName = ot::EntityName::getParentPath(csvDatasetImporter->getName()) + "/Refinement report";
				report.setName(reportName);
				report.setText(fullReport);
				report.createProperties();
				report.storeToDataBase();

				ot::NewModelStateInfo newEntityInfos;
				newEntityInfos.addTopologyEntity(report);
				newEntityInfos.addDataEntity(report.getEntityID(), report.getTextDataStorageId(), report.getTextDataStorageVersion());
				ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, "Added run report");
			};

		for (auto csvFile = csvFiles.begin(); csvFile != csvFiles.end();)
		{
			// First we assemble the information for the newly created series
			std::list<DatasetDescription> datasetDescriptions;
			std::string seriesName = createSeriesName((*csvFile)->getName(), existingDatasetNames, *csvDatasetImporter.get());
			std::optional<ot::JsonDocument> extractedMetadata = createSeriesMetadata(*csvDatasetImporter.get(), metadataFiles, *(*csvFile).get());
			
			TableOverrides overrides;
			if (extractedMetadata.has_value()) {
				parseOverrides(extractedMetadata.value(), overrides);
				std::vector<std::string> membersToRemove;
				for (auto it = extractedMetadata.value().MemberBegin(); it != extractedMetadata.value().MemberEnd(); ++it) 
				{
					std::string memberName = ot::String::toLower(it->name.GetString());
					if (memberName == "$columndefinitions$" || memberName == "$rowdefinitions$") 
					{
						membersToRemove.push_back(it->name.GetString());
					}
				}
				for (const auto& memberName : membersToRemove) 
				{
					extractedMetadata.value().RemoveMember(memberName.c_str());
				}
			}
			
			if (overrides.m_hasColumnDefintions || overrides.m_hasRowDefintions) {
				bool usesHorizontal = false;
				bool usesVertical = false;
				
				checkRanges(&seriesMetadataAssemblyData, usesHorizontal, usesVertical);
				checkRanges(parameter, usesHorizontal, usesVertical);
				checkRanges(quantity, usesHorizontal, usesVertical);
				
				if (overrides.m_hasColumnDefintions && usesVertical) {
					OT_USER_LOG_W("JSON metadata contains $ColumnDefinitions$ but table selection uses Row orientation (Vertical).");
					if (interruptAtWarnings) return;
				}
				if (overrides.m_hasRowDefintions && usesHorizontal) {
					OT_USER_LOG_W("JSON metadata contains $RowDefinitions$ but table selection uses Column orientation (Horizontal).");
					if (interruptAtWarnings) return;
				}
			}

			bool paramHasJSON = jsonHasClassification(overrides, "parameter", true) || jsonHasClassification(overrides, "parameter", false);
			bool quantHasJSON = jsonHasClassification(overrides, "quantity", true) || jsonHasClassification(overrides, "quantity", false);

			bool quantMissing = quantity->m_allSelectionRanges.size() == 0 && !quantHasJSON;
			bool paramMissing = parameter->m_allSelectionRanges.size() == 0 && !paramHasJSON;

			if (quantMissing || paramMissing)
			{
				std::string missingComponent = paramMissing && quantMissing ? "Parameter and quantity" : paramMissing ? "Parameter" : "Quantity";
				OT_USER_LOG_E(missingComponent + " classification(s) without table ranges or JSON classification.");
				csvFile = csvFiles.erase(csvFile);
				updater.triggerUpdate(counter);
				counter++;
				if (interruptAtWarnings) {
					createReportOnFailure();
					return;
				} 
				else 
				{
					continue;
				}
			}

			MetadataAssemblyData localSeriesMetadataAssemblyData;
			localSeriesMetadataAssemblyData.m_allSelectionRanges = seriesMetadataAssemblyData.m_allSelectionRanges;
			localSeriesMetadataAssemblyData.m_dataCategory = seriesMetadataAssemblyData.m_dataCategory;
			
			localSeriesMetadataAssemblyData.m_next = new MetadataAssemblyData();
			localSeriesMetadataAssemblyData.m_next->m_allSelectionRanges = parameter->m_allSelectionRanges;
			localSeriesMetadataAssemblyData.m_next->m_dataCategory = parameter->m_dataCategory;
			
			localSeriesMetadataAssemblyData.m_next->m_next = new MetadataAssemblyData();
			localSeriesMetadataAssemblyData.m_next->m_next->m_allSelectionRanges = quantity->m_allSelectionRanges;
			localSeriesMetadataAssemblyData.m_next->m_next->m_dataCategory = quantity->m_dataCategory;

			if (paramHasJSON) {
				localSeriesMetadataAssemblyData.m_next->m_allSelectionRanges.clear();
			}
			if (quantHasJSON) {
				localSeriesMetadataAssemblyData.m_next->m_next->m_allSelectionRanges.clear();
			}
			
			ot::IVisualisationTable* tableView = dynamic_cast<ot::IVisualisationTable*>((*csvFile).get());
			ot::GenericDataStructMatrix tableContent = tableView->getTable();
			uint32_t maxRows = tableContent.getNumberOfRows();
			uint32_t maxCols = tableContent.getNumberOfColumns();

			if (overrides.m_hasColumnDefintions) {
				generateRangesOutOfJSON(overrides.m_columns, true, (*csvFile).get(), maxRows, maxCols, *localSeriesMetadataAssemblyData.m_next, *localSeriesMetadataAssemblyData.m_next->m_next);
			}
			if (overrides.m_hasRowDefintions) {
				generateRangesOutOfJSON(overrides.m_rows, false, (*csvFile).get(), maxRows, maxCols, *localSeriesMetadataAssemblyData.m_next, *localSeriesMetadataAssemblyData.m_next->m_next);
			}

			ot::UID seriesUID;
			try
			{
				datasetDescriptions = createDatasetDescription(localSeriesMetadataAssemblyData, (*csvFile).get(), overrides);
				seriesName = createSeriesName((*csvFile)->getName(), existingDatasetNames, *csvDatasetImporter.get());
				
				if (!extractedMetadata.has_value())
				{
					if (interruptAtWarnings)
					{
						return;
					}
					else
					{
						seriesUID = resultCollectionExtender.buildSeriesMetadata(datasetDescriptions, seriesName, ot::JsonDocument());
					}
				}
				else
				{
					seriesUID = resultCollectionExtender.buildSeriesMetadata(datasetDescriptions, seriesName, extractedMetadata.value());
				}
			}
			catch (std::exception& _e)
			{
				std::string exceptionMessage = "Failed to create series metadata, because of following error: " + std::string(_e.what()) + "\n"
					"Creation of series for csv file \"" + (*csvFile)->getName() + "\" failed.";
				OT_USER_LOG_E(exceptionMessage);
				
				csvFile = csvFiles.erase(csvFile);

				updater.triggerUpdate(counter);
				counter++;

				if (interruptAtWarnings)
				{

					createReportOnFailure();
					return;
				}
				else
				{
					continue;
				}
			}
			// Then we store the data points
			try
			{
				for (DatasetDescription& dataset : datasetDescriptions)
				{
					resultCollectionExtender.processDataPoints(&dataset, seriesUID);
				}
				// Since the import was successfull, we need to set the flag in the csv file, so it is not being imported again
				(*csvFile)->setConsiderForRefinement(false);
				(*csvFile)->storeToDataBase();
				newEntityInfos.addTopologyEntity(*(*csvFile).get());
			}
			catch (std::exception& e)
			{
				std::string exceptionMessage = "Failed to store data points, because of following error: " + std::string(e.what()) + "\n"
					"Creation of series \"" + seriesName + "\" failed.";
				OT_USER_LOG_E(exceptionMessage);
				bool seriesRemoved = resultCollectionExtender.removeSeries(seriesUID);
				assert(seriesRemoved); //Otherwise panic!
				
				createReportOnFailure();
				return;
			}

			if (counter % modelBatchSizes == 0)
			{
				resultCollectionExtender.setSaveModel(false);
				resultCollectionExtender.storeCampaignChanges();
				if (csvFiles.size() > modelBatchSizes)
				{
					std::string message = "Refined csv data. Files: " + std::to_string(counter - modelBatchSizes) + "-" + std::to_string(counter);
					ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, message);
				}
				else
				{
					ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, "Refined csv data.");
				}
				newEntityInfos = ot::NewModelStateInfo();
			}
			/*double extenderMB = double(resultCollectionExtender.getMemSize()) / (1024 * 1024);
			double campaignMB = double(resultCollectionExtender.getMetadataCampaign().getMemSize()) / (1024 * 1024);

			OT_USER_LOG_I("Extender mem MB: " + std::to_string(extenderMB));
			OT_USER_LOG_I("Campaign mem MB: " + std::to_string(campaignMB));*/
			csvFile = csvFiles.erase(csvFile);

			updater.triggerUpdate(counter);
			counter++;
		}

		// Now we store the changes on the campaign and the model state
		std::string modelStateMessage = "Added run report";
		if (newEntityInfos.hasEntities())
		{
			resultCollectionExtender.setSaveModel(false);
			resultCollectionExtender.storeCampaignChanges();
			if (csvFiles.size() > modelBatchSizes)
			{
				modelStateMessage = "Refined csv data. Files: " + std::to_string((csvFiles.size() / modelBatchSizes) * modelBatchSizes) + "-" + std::to_string(csvFiles.size());
				ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, modelStateMessage);
			}
			else
			{
				modelStateMessage = "Refined csv data.";
				ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, modelStateMessage,false,false);
			}
			newEntityInfos = ot::NewModelStateInfo();
		}

		std::string fullReport = Documentation::INSTANCE()->GetFullDocumentation();
		EntityResultText report;
		report.setEntityID(Application::instance()->getModelComponent()->createEntityUID());
		const std::string reportName = ot::EntityName::getParentPath(csvDatasetImporter->getName()) + "/Refinement report";
		report.setName(reportName);
		report.setText(fullReport);
		report.createProperties();
		report.storeToDataBase();
		
		newEntityInfos.addDataEntity(report.getEntityID(), report.getTextDataStorageId(), report.getTextDataStorageVersion());
		newEntityInfos.addTopologyEntity(report);
		ot::ModelServiceAPI::addEntitiesToModel(newEntityInfos, modelStateMessage);

		OT_USER_LOG_I("Refinement finished.");
		auto endProcessing = std::chrono::high_resolution_clock::now();
		auto durationProcessing = std::chrono::duration_cast<std::chrono::nanoseconds>(endProcessing - startProcessing);
		const std::string durationProcessingFormatted = TimeFormatter::formatDuration(durationProcessing);
		OT_USER_LOG_I("Processing took: " + durationProcessingFormatted);
	}
	catch (const std::exception& _e)
	{
		OT_USER_LOG_E("Execution failed due to error: " + std::string(_e.what()));
	}
}

void CSVSchemaImporter::loadCSVFiles(std::list<std::unique_ptr<EntityFileCSV>>& _csvFiles, EntityDatasetImporterCSV& _csvImporter)
{
	
	if (_csvImporter.getCSVSelectionFormat() == EntityDatasetImporterCSV::CSVSelectionFormat::All)
	{
		ot::UIDList csvFileUIDs = ot::ModelServiceAPI::getIDsOfFolderItemsOfType(ot::FolderNames::FilesFolder, EntityFileCSV::className(), false);
		Application::instance()->prefetchDocumentsFromStorage(csvFileUIDs);
		for (auto& uid: csvFileUIDs)
		{
			ot::UID version = Application::instance()->getPrefetchedEntityVersion(uid);
			EntityBase* baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(uid, version);
			std::unique_ptr<EntityFileCSV>csvEntity(dynamic_cast<EntityFileCSV*>(baseEntity));
			bool considerForRefinement = csvEntity->getConsiderForRefinement();
			if (considerForRefinement)
			{
				_csvFiles.push_back(std::move(csvEntity));
			}
		}
	}
	else if (_csvImporter.getCSVSelectionFormat() == EntityDatasetImporterCSV::CSVSelectionFormat::Regex)
	{
		std::list<std::string> allFiles = ot::ModelServiceAPI::getListOfFolderItems(ot::FolderNames::FilesFolder);
		
		std::list<ot::EntityInformation> entityInfos;
		ot::ModelServiceAPI::getEntityInformation(allFiles,entityInfos);

		std::list<std::string> csvEntityNames;
		std::map<std::string, ot::EntityInformation> entityInfoByShortName;
		for (ot::EntityInformation& info : entityInfos)
		{
			if (info.getEntityType() == EntityFileCSV::className())
			{
				csvEntityNames.push_back(ot::EntityName::getSubName(info.getEntityName()).value());
				entityInfoByShortName[csvEntityNames.back()] = info;
			}
		}
		
		const std::string csvSelectionRegex = _csvImporter.getCSVSelectionRegex();
		RegexHelper::applyRegexFilter(csvEntityNames, csvSelectionRegex);
		std::list<ot::EntityInformation> filteredCSVFiles;
		for (std::string& csvEntityName : csvEntityNames)
		{
			auto entry = entityInfoByShortName.find(csvEntityName);
			assert(entry != entityInfoByShortName.end());
			filteredCSVFiles.push_back(entry->second);
		}
		Application::instance()->prefetchDocumentsFromStorage(filteredCSVFiles);
		for (ot::EntityInformation& filteredCSVFile : filteredCSVFiles)
		{
			EntityBase* baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(filteredCSVFile);
			_csvFiles.push_back(std::unique_ptr<EntityFileCSV>(dynamic_cast<EntityFileCSV*>(baseEntity)));
		}
	}
	else
	{
		assert(false);
	}
}

void CSVSchemaImporter::loadJsonFiles(std::map<std::string, std::unique_ptr<EntityFileText>>& _jsonFiles, std::list<std::unique_ptr<EntityFileCSV>>& _csvFiles, EntityDatasetImporterCSV& _csvImporter)
{
	if (_csvImporter.getMetadataSelectionFormat() == EntityDatasetImporterCSV::MetadataSelectionFormat::SameName)
	{
		std::list<std::string> metadataFileNames;
		for (auto& csvFile : _csvFiles)
		{
			const std::string fullEntityName = csvFile->getName();
			size_t indexFileEnding = fullEntityName.find_last_of('.');
			std::string jsonFileName =	fullEntityName.substr(0,indexFileEnding);
			jsonFileName += ".json";
			metadataFileNames.push_back(jsonFileName);
		}

		std::list<ot::EntityInformation> entityInfos;
		ot::ModelServiceAPI::getEntityInformation(metadataFileNames, entityInfos);
		Application::instance()->prefetchDocumentsFromStorage(entityInfos);
		for (ot::EntityInformation& info : entityInfos)
		{
			EntityBase* baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(info);
			_jsonFiles.insert({ baseEntity->getName(), std::unique_ptr<EntityFileText>(dynamic_cast<EntityFileText*>(baseEntity)) });
		}
	}
	else if (_csvImporter.getMetadataSelectionFormat() == EntityDatasetImporterCSV::MetadataSelectionFormat::None)
	{
		// Nothing to do
	}
	else
	{
		assert(false);
	}

}


std::unique_ptr<EntityDatasetImporterCSV> CSVSchemaImporter::loadSelectedCSVImporter()
{
	std::list<ot::EntityInformation> selectedInfos = Application::instance()->getSelectedEntityInfos();

	std::list<ot::EntityInformation> importer;
	for (ot::EntityInformation& info : selectedInfos)
	{
		if (info.getEntityType() == EntityDatasetImporterCSV::className())
		{
			importer.push_back(info);
		}
	}
	if (importer.size() != 1)
	{
		return nullptr;
	}

	ot::EntityInformation importerInfo = importer.front();
	EntityBase* baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(importerInfo);
	std::unique_ptr< EntityDatasetImporterCSV> csvDatasetImporter(dynamic_cast<EntityDatasetImporterCSV*>(baseEntity));
	return csvDatasetImporter;
}

MetadataAssemblyData CSVSchemaImporter::extractMetadataAssembly(std::string _seriesClassificationName)
{
	std::list<std::string> containedEntities = ot::ModelServiceAPI::getListOfFolderItems(_seriesClassificationName, true);
	containedEntities.push_back(_seriesClassificationName);
	std::list<ot::EntityInformation> entityInfos;
	ot::ModelServiceAPI::getEntityInformation(containedEntities,entityInfos);

	Application::instance()->prefetchDocumentsFromStorage(entityInfos);
	std::list<std::unique_ptr<EntityParameterizedDataCategorization>> classificationEntities;
	std::list<std::shared_ptr<EntityTableSelectedRanges>> rangeSelections;
	for (ot::EntityInformation& entityInfo : entityInfos)
	{
		auto baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(entityInfo);
		if (entityInfo.getEntityType() == EntityParameterizedDataCategorization::className())
		{
			classificationEntities.push_back(std::unique_ptr<EntityParameterizedDataCategorization>(dynamic_cast<EntityParameterizedDataCategorization*>(baseEntity)));
		}
		else if (entityInfo.getEntityType() == EntityTableSelectedRanges::className())
		{
			rangeSelections.push_back(std::shared_ptr<EntityTableSelectedRanges>(dynamic_cast<EntityTableSelectedRanges*>(baseEntity)));
		}
		else
		{
			assert(false);
		}
	}

	MetadataAssemblyData series;
	MetadataAssemblyData* parameter(new MetadataAssemblyData()), * quantity(new MetadataAssemblyData());

	series.m_next = parameter;
	parameter->m_next = quantity;

	for (auto& rangeSelection : rangeSelections)
	{
		std::string entityName = rangeSelection->getName();
		if (entityName.find(CategorisationFolderNames::getParameterFolderName()) != std::string::npos)
		{
			parameter->m_allSelectionRanges.push_back(rangeSelection);
		}
		else if (entityName.find(CategorisationFolderNames::getQuantityFolderName()) != std::string::npos)
		{
			quantity->m_allSelectionRanges.push_back(rangeSelection);
		}
		else
		{
			const std::string parent = ot::EntityName::getParentPath(entityName);
			if (parent == _seriesClassificationName)
			{
				series.m_allSelectionRanges.push_back(rangeSelection);
			}
			else
			{
				assert(false);
			}
		}		
	}
		
	return series;
}

std::list<DatasetDescription>  CSVSchemaImporter::createDatasetDescription(MetadataAssemblyData& _seriesMetadataAssemblyData, EntityFileCSV* _table, const TableOverrides& _overrides)
{
	MetadataAssemblyData* parameter = _seriesMetadataAssemblyData.m_next;
	MetadataAssemblyData* quantity = parameter->m_next;
	ot::IVisualisationTable* tableView = dynamic_cast<ot::IVisualisationTable*>(_table);
	
	KeyValuesExtractor parameterData;
	parameterData.loadAllRangeSelectionInformation(*parameter, _table, _overrides);

	//Loading quantity information
	KeyValuesExtractor quantityData;
	quantityData.loadAllRangeSelectionInformation(*quantity, _table, _overrides);
	
	std::list<DatasetDescription> datasetDescriptions;
	std::list<std::shared_ptr<ParameterDescription>> sharedParameter;

	for (auto& parameterEntry : *parameterData.getFields())
	{
		MetadataParameter parameter;
		bool isConstant = false;
		parameter.parameterName = parameterEntry.first;
		parameter.unit = TabledataToResultdataHandler::extractUnitFromName(parameter.parameterName);
		parameter.values = parameterEntry.second;
		parameter.typeName = parameter.values.begin()->getTypeName();

		if (parameter.values.size() == 1)
		{
			isConstant = true;
		}
		auto parameterDescription(std::make_shared<ParameterDescription>(parameter, isConstant));
		sharedParameter.push_back(parameterDescription);
	}

	for (const auto& quantityEntry : *quantityData.getFields())
	{
		DatasetDescription datasetDescription;
		std::string quantityName = quantityEntry.first;
		std::string unit = TabledataToResultdataHandler::extractUnitFromName(quantityName);

		auto quantityDescription(std::make_unique<QuantityDescriptionCurve>());
		quantityDescription->setName(quantityName);
		const std::string valueTypeName = quantityEntry.second.begin()->getTypeName();
		quantityDescription->defineQuantityAsSingle(valueTypeName, unit);

		quantityDescription->setDataPoints(quantityEntry.second);
		datasetDescription.setQuantityDescription(quantityDescription.release());
		datasetDescription.addParameterDescriptions(sharedParameter);

		datasetDescriptions.push_back(std::move(datasetDescription));
	}
	

	return datasetDescriptions;
}

std::string CSVSchemaImporter::createSeriesName(const std::string& _currentCSVName, std::list<std::string>& _existingNames, EntityDatasetImporterCSV& _csvImporter)
{
	std::string newName;
	if (EntityDatasetImporterCSV::NamingFormat::Custom == _csvImporter.getNamingFormat())
	{
		const std::string nameBase = _csvImporter.getNamingBase();
		newName = ot::EntityName::createUniqueEntityName(ot::FolderNames::DatasetFolder, _existingNames, nameBase);
	}
	else if (EntityDatasetImporterCSV::NamingFormat::TableName == _csvImporter.getNamingFormat())
	{
		std::string tableName = ot::EntityName::getSubName(_currentCSVName).value();
		tableName = tableName.substr(0,tableName.find_last_of('.'));
		newName = ot::EntityName::createUniqueEntityName(ot::FolderNames::DatasetFolder, _existingNames, tableName);
	}
	else
	{
		assert(false);
	}
	
	return newName;
}

std::optional<ot::JsonDocument> CSVSchemaImporter::createSeriesMetadata(EntityDatasetImporterCSV& _csvImporter, std::map<std::string, std::unique_ptr<EntityFileText>>& _jsonFiles, EntityFileCSV& _csvFile)
{
	if (_csvImporter.getMetadataSelectionFormat() == EntityDatasetImporterCSV::MetadataSelectionFormat::None)
	{
		return ot::JsonDocument();
	}
	else if (_csvImporter.getMetadataSelectionFormat() == EntityDatasetImporterCSV::MetadataSelectionFormat::SameName)
	{
		const std::string textfileName = _csvFile.getName();
		std::string jsonFileName = textfileName.substr(0,textfileName.find_last_of('.')) + ".json";
		auto jsonFileByName = _jsonFiles.find(jsonFileName);
		if (jsonFileByName != _jsonFiles.end())
		{
			auto& metaFile = jsonFileByName->second;
			const std::string content = metaFile->getText();
			ot::JsonDocument doc;
			bool success = doc.fromJson(content);
			if (success)
			{
				return doc;
			}
			else
			{
				OT_USER_LOG_W("Failed to create a json document from: " + jsonFileByName->first);
				return std::nullopt;
			}
		}
		else
		{
			return ot::JsonDocument();
		}
	}
	else
	{
		assert(false);
		return ot::JsonDocument();
	}
}

void CSVSchemaImporter::parseSection(ot::JsonDocument& doc, const char* sectionName, std::map<uint32_t, DataDefinitionOverride>& overridesMap, bool& hasDefinitions)
{
	if (doc.HasMember(sectionName) && doc[sectionName].IsObject()) {
		hasDefinitions = true;
		auto& defs = doc[sectionName];
		for (auto it = defs.MemberBegin(); it != defs.MemberEnd(); ++it) {
			std::string key = it->name.GetString();
			DataDefinitionOverride def;
			if (it->value.IsObject()) {
				for (auto propIt = it->value.MemberBegin(); propIt != it->value.MemberEnd(); ++propIt) 
				{
					std::string propName = ot::String::toLower(propIt->name.GetString());
					if (propName == "name" && propIt->value.IsString()) 
					{
						def.m_Name = propIt->value.GetString();
					}
					else if (propName == "datatype" && propIt->value.IsString()) 
					{
						std::string lowerType = ot::String::toLower(propIt->value.GetString());
						if (lowerType == "int" || lowerType == "integer") lowerType = ot::TypeNames::getInt32TypeName();
						else if (lowerType == "long") lowerType = ot::TypeNames::getInt64TypeName();
						def.m_dataType = lowerType;
					}
					else if (propName == "unit" && propIt->value.IsString()) 
					{
						def.m_unit = propIt->value.GetString();
					}
					else if (propName == "classification" && propIt->value.IsString()) 
					{
						def.m_classification = ot::String::toLower(propIt->value.GetString());
					}
				}
			}
			
			key.erase(std::remove(key.begin(), key.end(), ' '), key.end());
			size_t dashPos = key.find('-');
			if (dashPos != std::string::npos) {
				try {
					uint32_t start = std::stoul(key.substr(0, dashPos));
					uint32_t end = std::stoul(key.substr(dashPos + 1));
					for (uint32_t i = start; i <= end; ++i) {
						overridesMap[i] = def;
					}
				} catch (...) {}
			} else {
				try {
					uint32_t index = std::stoul(key);
					overridesMap[index] = def;
				} catch (...) {}
			}
		}
	}
}

void CSVSchemaImporter::parseOverrides(ot::JsonDocument& _doc, TableOverrides& _overrides)
{
	for (auto it = _doc.MemberBegin(); it != _doc.MemberEnd(); ++it) 
	{
		std::string memberName = ot::String::toLower(it->name.GetString());
		if (memberName == "$columndefinitions$") 
		{
			parseSection(_doc, it->name.GetString(), _overrides.m_columns, _overrides.m_hasColumnDefintions);
		}
		else if (memberName == "$rowdefinitions$") 
		{
			parseSection(_doc, it->name.GetString(), _overrides.m_rows, _overrides.m_hasRowDefintions);
		}
	}
}

bool CSVSchemaImporter::jsonHasClassification(TableOverrides& _overrides, const std::string& _classification, bool _isColumn)
{
	const std::string targetClassification = ot::String::toLower(_classification);
	if (_isColumn) 
	{
		if(_overrides.m_hasColumnDefintions)
		{
			for (const auto& [index, def] : _overrides.m_columns) 
			{
				if (def.m_classification.has_value() && ot::String::toLower(def.m_classification.value()) == targetClassification) 
				{
					return true;
				}
			}
		}
	} 
	else 
	{
		if(_overrides.m_hasRowDefintions) 
		{
			for (const auto& [index, def] : _overrides.m_rows) 
			{
				if (def.m_classification.has_value() && ot::String::toLower(def.m_classification.value()) == targetClassification) 
				{
					return true;
				} 
			}
		}
	}
	return false;
}

void CSVSchemaImporter::generateRangesOutOfJSON(const std::map<uint32_t, DataDefinitionOverride>& _defs, bool _isColumn, EntityFileCSV* _csvFile, uint32_t _maxRows, uint32_t _maxCols, MetadataAssemblyData& _parameterData, MetadataAssemblyData& _quantityData)
{
	for (const auto& [index, def] : _defs) {
		if (def.m_classification.has_value()) {
			std::string classification = ot::String::toLower(def.m_classification.value());
			
			std::shared_ptr<EntityTableSelectedRanges> generatedRange = std::make_shared<EntityTableSelectedRanges>(
			Application::instance()->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

			ot::TableCfg::TableHeaderMode mode;
			if(_isColumn)
			{
				mode = ot::TableCfg::TableHeaderMode::Horizontal;
			}
			else {
				mode = ot::TableCfg::TableHeaderMode::Vertical;
			}

			generatedRange->createProperties("", 0, "", 0, ot::TypeNames::getStringTypeName());
			generatedRange->setTableProperties(_csvFile->getName(), _csvFile->getEntityID(), ot::TableCfg::toString(mode));
			generatedRange->setName("JSON_Generated_" + classification + "_" + std::to_string(index));
			
			if (_isColumn) {
				generatedRange->setSelectEntireColumn(true);
				generatedRange->setRange(ot::TableRange(1, index + 1, _maxRows, index + 1));
			} else {
				generatedRange->setSelectEntireRow(true);
				generatedRange->setRange(ot::TableRange(index + 1, 1, index + 1, _maxCols));
			}

			if (classification == "parameter") {
				_parameterData.m_allSelectionRanges.push_back(generatedRange);
			} else if (classification == "quantity") {
				_quantityData.m_allSelectionRanges.push_back(generatedRange);
			}
		}
	}
}

void CSVSchemaImporter::checkRanges(MetadataAssemblyData* _data, bool& _usesHorizontal, bool& _usesVertical)
{
	if (!_data) return;
	for (auto& range : _data->m_allSelectionRanges) {
		if (range->getTableHeaderMode() == ot::TableCfg::TableHeaderMode::Horizontal) _usesHorizontal = true;
		if (range->getTableHeaderMode() == ot::TableCfg::TableHeaderMode::Vertical) _usesVertical = true;
	}
}
