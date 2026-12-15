// @otlicense
// File: BlockHandlerFileWriter.cpp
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
#include "Application.h"
#include "SolverReport.h"
#include "StringConverter.h"
#include "BlockHandlerFileWriter.h"

// OpenTwin header
#include "OTSystem/OTAssert.h"

#include "OTCore/EncodingGuesser.h"
#include "OTCore/EntityName.h"
#include "OTCore/FolderNames.h"
#include "OTCore/DataStruct/GenericDataStruct.h"
#include "OTCore/DataStruct/GenericDataStructSingle.h"
#include "OTCore/DataStruct/GenericDataStructVector.h"
#include "OTCore/DataStruct/GenericDataStructMatrix.h"

#include "OTCommunication/ActionTypes.h"

#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityFileText.h"
#include "OTModelAPI/ModelServiceAPI.h"

BlockHandlerFileWriter::BlockHandlerFileWriter(EntityBlockFileWriter* blockEntity, const HandlerMap& handlerMap)
	:BlockHandler(blockEntity, handlerMap)
{
	m_input = blockEntity->getConnectorInput();
	m_fileName = blockEntity->getFileName();
	if (m_fileName.empty())
	{
		const std::string entityName = blockEntity->getName();
		auto entityNameShort = ot::EntityName::getSubName(entityName);
		if (entityNameShort.has_value())
		{
			m_fileName = entityNameShort.value();
		}
		else
		{
			OT_LOG_W("Failed to deduce a fitting name for the text file");
		}
	}
	m_headline = blockEntity->getHeadline();
	m_fileType =blockEntity->getFileType();
}

bool BlockHandlerFileWriter::executeSpecialized()
{
	if (!m_headline.empty())
	{
		m_fileStream << m_headline<<"\n";
	}

	ot::PipelineData* incommingPortData = m_dataPerPort[m_input.getConnectorName()];
	if (incommingPortData != nullptr)
	{
		m_fileStream <<	ot::json::toJson(incommingPortData->getData());
	}
	else
	{
		SolverReport::instance().addToContentAndDisplay(getErrorDataPipelineNllptr() + "\n", _uiComponent);
	}
		
	createFile();

	return true;
}

void BlockHandlerFileWriter::createFile()
{

	const std::string solverName =	SolverReport::instance().getSolverName();
	const std::string resultFolder = solverName + "/" + ot::FolderNames::FilesFolder;
	const std::string fileName = createNewUniqueTopologyName(resultFolder, m_fileName);

	EntityFileText textFile(_modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
	textFile.setName(fileName);
	textFile.registerCallbacks(
		ot::EntityCallbackBase::Callback::Properties |
		ot::EntityCallbackBase::Callback::Selection,
		Application::instance()->getServiceName()
	);

	textFile.setFileProperties("", m_fileName, m_fileType);
	EntityBinaryData data(_modelComponent->createEntityUID(), nullptr, nullptr, nullptr);
	const std::string fileContent = m_fileStream.str();
	
	ot::EncodingGuesser guesser;
	auto textEncoding = guesser(fileContent.c_str(),fileContent.size());
	textFile.setTextEncoding(textEncoding);

	if(textEncoding != ot::TextEncoding::EncodingStandard::UTF8)
	{
		OT_LOG_D("FileWriter Block: Detected non-UTF-8 encoding for written text file.");
	}
	

	data.setData(fileContent.c_str(), fileContent.size());
	data.storeToDataBase();

	textFile.setDataEntity(data);
	textFile.storeToDataBase();

	ot::ModelServiceAPI::addEntitiesToModel({ textFile.getEntityID() }, { textFile.getEntityStorageVersion() }, { false }, { data.getEntityID() }, { data.getEntityStorageVersion() }, { textFile.getEntityID() }, "Created text file.");
}

std::string BlockHandlerFileWriter::getBlockType() const
{
	return "Filewriter Block";
}

