// @otlicense
// File: PythonExtension.hpp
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
#include "OTCore/MetadataHandle/MetadataCampaign.h"
#include "OTCore/ComplexNumbers/SerialisationKeys.h"
#include "OTCore/Tuple/TupleDescriptionComplex.h"
#include "OTCore/TypeNames.h"

#include "PythonExtension.h"
#include "PythonException.h"
#include "PythonModuleAPI.h"
#include "PythonLoadedModules.h"
#include "PythonObjectBuilder.h"
#include "EntityBuffer.h"
#include "DataBuffer.h"
#include "Python classes/PythonStructDatasetInfo.h"

#include "OTModelEntities/EntityFile.h"
#include "OTModelAPI/ModelServiceAPI.h"

#include "TestStruct.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
PyObject* PythonExtensions::OT_GetPropertyValue(PyObject* _self, PyObject* _args) 
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 2;
        const int  expectedNumberOfArgumentsOptional = 3;
        if (numberOfArguments != expectedNumberOfArguments && numberOfArguments != expectedNumberOfArgumentsOptional) {
            throw std::exception("OT_GetPropertyValue expects two arguments");
        }
        PythonObjectBuilder pyObBuilder;
        std::string absoluteEntityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        std::string propertyName = pyObBuilder.getStringValueFromTuple(args, 1, "Parameter 1");
        std::string propertyGroup;
        if (numberOfArguments == expectedNumberOfArgumentsOptional)
        {
            propertyGroup = pyObBuilder.getStringValueFromTuple(args, 2, "Parameter 2");
        }

        PyObject* returnValue = EntityBuffer::instance().getEntityPropertyValue(absoluteEntityName, propertyName, propertyGroup);
        return returnValue;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_GetScript(PyObject* _self, PyObject* _args) 
{    
    try
    {
        CPythonObjectBorrowed args(_args);

        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 1;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetScript expects one argument");
        }
        PythonObjectBuilder pyObBuilder;
        std::string absoluteScriptName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");


        auto baseEntity = EntityBuffer::instance().getEntity(absoluteScriptName);
        ot::EntityInformation entityInfo(baseEntity.get());
        std::optional<std::string> moduleName = PythonLoadedModules::instance().getModuleName(entityInfo);
        CPythonObjectNew moduleImported(nullptr);

        if (!moduleName.has_value()) {
            EntityFile* script = dynamic_cast<EntityFile*>(baseEntity.get());
            if (script == nullptr) {
                throw std::exception("Requested script execution cannot be done, since the entity is not a python script.");
            }

            PythonLoadedModules::instance().addModuleForEntity(entityInfo);
            moduleName = PythonLoadedModules::instance().getModuleName(entityInfo);

            const std::vector<char>& plainData = script->getDataEntity()->getData();
            std::string execution(plainData.begin(), plainData.end());
            CPythonObjectBorrowed  newModule(PyImport_AddModule(moduleName.value().c_str()));
            moduleImported = PyImport_ImportModule(moduleName.value().c_str());

            CPythonObjectBorrowed globalDictionary(PyModule_GetDict(moduleImported));
            CPythonObjectNew result(PyRun_String(execution.c_str(), Py_file_input, globalDictionary, globalDictionary));
            if (result == nullptr) {
                throw PythonException();
            }

        }
        else {
            moduleImported = PyImport_ImportModule(moduleName.value().c_str());
        }

        std::string entryPoint = PythonModuleAPI::instance().getModuleEntryPoint(moduleImported);
        return PyObject_GetAttrString(moduleImported, entryPoint.c_str());
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_SetPropertyValue(PyObject* _self, PyObject* _args) 
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 3;
        const int  expectedNumberOfArgumentsOptional = 4;
        if (numberOfArguments != expectedNumberOfArguments && numberOfArguments != expectedNumberOfArgumentsOptional) {
            throw std::exception("OT_SetPropertyValue expects three arguments");
        }

        PythonObjectBuilder pyObBuilder;
        std::string absoluteEntityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        std::string propertyName = pyObBuilder.getStringValueFromTuple(args, 1, "Parameter 1");
        CPythonObjectBorrowed pvalue = pyObBuilder.getTupleItem(args, 2, "Parameter 2");
        std::string propertyGroup;
        if (numberOfArguments == expectedNumberOfArgumentsOptional)
        {
            propertyGroup = pyObBuilder.getStringValueFromTuple(args, 3, "Parameter 3");
        }
        EntityBuffer::instance().updateEntityPropertyValue(absoluteEntityName, propertyName, propertyGroup, pvalue);
        return PyBool_FromLong(true);
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}


PyObject* PythonExtensions::OT_GetFolderEntities(PyObject* _self, PyObject* _args)
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 2;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetFolderItemNames expects two arguments");
        }

        PythonObjectBuilder pyObBuilder;
        std::string absoluteEntityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        bool recursive = pyObBuilder.getBoolValueFromTuple(args, 1, "Parameter 1");
        std::list<std::string> folderItems = ot::ModelServiceAPI::getListOfFolderItems(absoluteEntityName, recursive);
        PythonObjectBuilder builder;
        CPythonObjectNew list = builder.setStringList(folderItems);
        Py_INCREF(list);
        return list;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }

    return nullptr;
}

PyObject* PythonExtensions::OT_Flush(PyObject* _self, PyObject* _args) 
{
    try
    {
        if (_args != nullptr) {
            throw std::exception("OT_Flush expects zero arguments");
        }

        EntityBuffer::instance().saveChangedEntities();
        PythonObjectBuilder pyObBuilder;
        return PyBool_FromLong(true);
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_FlushEntity(PyObject* _self, PyObject* _args) 
{
    try
    {

        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 1;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_FlushEntity expects one argument");
        }
        EntityBuffer::instance().saveChangedEntities();
        PythonObjectBuilder pyObBuilder;
        return pyObBuilder.setBool(true);
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_GetTableCell(PyObject* _self, PyObject* _args) 
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 3;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetTableCell expects three arguments");
        }
        PythonObjectBuilder pyObBuilder;
        std::string absoluteEntityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        int32_t row = pyObBuilder.getInt32ValueFromTuple(args, 1, "Parameter 1");
        int32_t column = pyObBuilder.getInt32ValueFromTuple(args, 2, "Parameter 2");

        if (row < 0 || column < 0)
        {
            throw std::exception("OT_GetTableCell requires positive indices");
        }

        PyObject* returnValue = EntityBuffer::instance().getTableCellValue(absoluteEntityName, static_cast<uint32_t>(row), static_cast<uint32_t>(column));
        return returnValue;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

static PyObject* PythonExtensions::OT_GetText(PyObject* _self, PyObject* _args)
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 1;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetTableCell expects three arguments");
        }
        PythonObjectBuilder pyObBuilder;
        std::string absoluteEntityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        
        PyObject* textFileContent =  EntityBuffer::instance().getTextEntityContent(absoluteEntityName);
        
        return textFileContent;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_GetPortData(PyObject* _self, PyObject* _args) 
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 1;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetPortData expects one arguments");
        }
        PythonObjectBuilder pyObBuilder;
        std::string portName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        PyObject* returnValue = DataBuffer::instance().getPortData(portName);
        return returnValue;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_GetPortMetaData(PyObject* _self, PyObject* _args)
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 1;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetPortData expects one arguments");
        }
        PythonObjectBuilder pyObBuilder;
        std::string portName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        PyObject* returnValue = DataBuffer::instance().getPortMetaData(portName);
        return returnValue;
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_SetPortData(PyObject* _self, PyObject* _args) 
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 2;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetPortData expects two argument");
        }
        PythonObjectBuilder pyObBuilder;
        std::string portName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        CPythonObjectBorrowed pvalue = pyObBuilder.getTupleItem(args, 1, "Parameter 1");
        std::string values = pyObBuilder.getStringValue(pvalue, "port data");
        DataBuffer::instance().overridePortData(portName, std::move(values));
        return PyBool_FromLong(true);
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_SetPortMetaData(PyObject* _self, PyObject* _args)
{
    try
    {
        CPythonObjectBorrowed args(_args);
        auto numberOfArguments = PyTuple_Size(args);
        const int expectedNumberOfArguments = 2;
        if (numberOfArguments != expectedNumberOfArguments) {
            throw std::exception("OT_GetPortData expects two argument");
        }
        PythonObjectBuilder pyObBuilder;
        std::string portName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
        CPythonObjectBorrowed pvalue = pyObBuilder.getTupleItem(args, 1, "Parameter 1");
        std::string values = pyObBuilder.getStringValue(pvalue, "port data");
        DataBuffer::instance().overridePortMetaData(portName, std::move(values));
        return PyBool_FromLong(true);
    }
    catch (std::exception& _e)
    {
        PyErr_SetString(PyExc_RuntimeError, _e.what());
        return nullptr;
    }
}

PyObject* PythonExtensions::OT_GetTestStruct(PyObject* _self, PyObject* _args)
{
    return TestStruct_create("A test struct", 42.0, 13);
}

PyObject* PythonExtensions::OT_GetPropertyGroups(PyObject* _self, PyObject* _args)
{
    CPythonObjectBorrowed args(_args);
    auto numberOfArguments = PyTuple_Size(args);
    const int expectedNumberOfArguments = 1;
    if (numberOfArguments != expectedNumberOfArguments) {
        throw std::exception("OT_GetPropertyGroups expects one argument");
    }
    PythonObjectBuilder pyObBuilder;
    std::string entityName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
    PyObject* allGroups =  EntityBuffer::instance().getAllPropertyGroups(entityName);
    return allGroups;
}

PyObject *PythonExtensions::OT_GetDatasetInfosForPort(PyObject *_self, PyObject *_args)
{
	CPythonObjectBorrowed args(_args);
	auto numberOfArguments = PyTuple_Size(args);
	const int expectedNumberOfArguments = 1;
	if (numberOfArguments != expectedNumberOfArguments)
	{
		throw std::exception("OT_GetDatasetInfosForPort expects one arguments");
	}
	PythonObjectBuilder pyObBuilder;
	std::string portName = pyObBuilder.getStringValueFromTuple(args, 0, "Parameter 0");
	
	const ot::JsonValue* portMetadaData =DataBuffer::instance().findPortMetadata(portName);

	std::list<DatasetInfoData> datasetInfoDatas;
	if (portMetadaData != nullptr)
	{
		const std::string memberCampaign = "Selected Campaign";
		const std::string memberSeries = "Selected Series label";
		std::string seriesLabel; 
		if (ot::json::exists(portMetadaData->GetObject(), memberSeries))
		{
			seriesLabel = ot::json::getString(portMetadaData->GetObject(), memberSeries);
		}
		ot::ConstJsonObject campaignSerialisation = ot::json::getObject(portMetadaData->GetObject(), memberCampaign);
		MetadataCampaign campaign;
		campaign.setFromJsonObject(campaignSerialisation);
		for (const MetadataSeries& series : campaign.getSeriesMetadata())
		{
			const std::list<MetadataParameter>& dependingParameters = series.getParameter();
			DatasetInfoData datasetInfoBase;
			datasetInfoBase.m_seriesName = series.getLabel();
			for (const MetadataParameter& dependingParameter : dependingParameters)
			{
				datasetInfoBase.m_dependingParameter.push_back(dependingParameter.parameterLabel);
				datasetInfoBase.m_dependingParameterUnits[dependingParameter.parameterLabel] = dependingParameter.unit;
				datasetInfoBase.m_importedParameterNamesByLabel[dependingParameter.parameterLabel] = dependingParameter.parameterName;
			}

			for (const MetadataQuantity& quantity : series.getQuantities())
			{
				DatasetInfoData datasetInfo = datasetInfoBase;
				datasetInfo.m_quantityName = quantity.quantityLabel;
				datasetInfo.m_importedQuantityName = quantity.quantityName;
				if (quantity.m_tupleDescription.getTupleUnits().size() == 1)
				{
					datasetInfo.m_quantityUnit = quantity.m_tupleDescription.getTupleUnits().front();
				}
				else
				{
					for (const std::string& unit : quantity.m_tupleDescription.getTupleUnits())
					{
						datasetInfo.m_quantityUnit += unit + ", ";
						datasetInfo.m_quantityUnit = datasetInfo.m_quantityUnit.substr(0, datasetInfo.m_quantityUnit.size() - 2);
					}
				}
				datasetInfoDatas.push_back(datasetInfo);

			}
		
			
		}

	}
	else
	{
		throw PythonException("Port " + portName + " does not exist or has no metadata.");
	}

	PyObject *list = PyList_New(0);
	if (!list)
		return nullptr;
	for (const auto &info : datasetInfoDatas)
	{
		PyObject *item = PythonStructDatasetInfo_create(info);
		if (!item || PyList_Append(list, item) < 0)
		{
			Py_XDECREF(item);
			Py_DECREF(list);
			return nullptr;
		}
		Py_DECREF(item);
	}
	return list;
}

namespace
{
	enum class CurveValueType { Int32, Int64, Double, Boolean, String, Complex };

	bool isCurveNumber(CurveValueType _type)
	{
		return _type == CurveValueType::Int32 || _type == CurveValueType::Int64 || _type == CurveValueType::Double;
	}

	CurveValueType inferCurveValueType(const ot::JsonValue& _value, bool _allowComplex)
	{
		if (_value.IsInt()) return CurveValueType::Int32;
		if (_value.IsInt64()) return CurveValueType::Int64;
		if (_value.IsDouble()) return CurveValueType::Double;
		if (_value.IsBool()) return CurveValueType::Boolean;
		if (_value.IsString()) return CurveValueType::String;

		using namespace ot::ComplexNumbers::SerialisationKeys;
		if (_allowComplex && _value.IsObject() && _value.MemberCount() == 2 &&
			_value.HasMember(g_real.c_str()) && _value[g_real.c_str()].IsNumber() &&
			_value.HasMember(g_imag.c_str()) && _value[g_imag.c_str()].IsNumber())
			return CurveValueType::Complex;

		throw std::invalid_argument("Unsupported curve value. Use a scalar or a quantity with numeric real and imag fields.");
	}

	std::string curveScalarTypeName(CurveValueType _type)
	{
		switch (_type)
		{
		case CurveValueType::Int32: return ot::TypeNames::getInt32TypeName();
		case CurveValueType::Int64: return ot::TypeNames::getInt64TypeName();
		case CurveValueType::Double: return ot::TypeNames::getDoubleTypeName();
		case CurveValueType::Boolean: return ot::TypeNames::getBoolTypeName();
		case CurveValueType::String: return ot::TypeNames::getStringTypeName();
		case CurveValueType::Complex: break;
		}
		throw std::invalid_argument("Expected a scalar curve value.");
	}

	struct CurveColumn
	{
		std::optional<CurveValueType> type;
		bool hasNull = false;

		void observe(const ot::JsonValue& _value, const std::string& _name, bool _allowComplex)
		{
			if (_value.IsNull())
			{
				hasNull = true;
				return;
			}
			const CurveValueType observed = inferCurveValueType(_value, _allowComplex);
			if (!type || *type == observed)
				type = observed;
			else if (isCurveNumber(*type) && isCurveNumber(observed))
				type = std::max(*type, observed);
			else
				throw std::invalid_argument("Inconsistent value types for '" + _name + "'.");
		}

		CurveValueType resolve(const std::string& _name) const
		{
			if (!type)
				throw std::invalid_argument("Cannot infer the datatype of '" + _name + "' from null values.");
			if (hasNull && !isCurveNumber(*type))
				throw std::invalid_argument("Null values are only supported in numeric scalar fields.");
			return *type;
		}
	};
}

PyObject *PythonExtensions::OT_CreateCurveDataset(PyObject *_self, PyObject *_args)
{
	const char *dataPoints = nullptr;
	const char *seriesName = nullptr;
	const char *portName = nullptr;
	PyObject *datasetInfoArg = nullptr;
	if (!PyArg_ParseTuple(_args, "sOss:CreateCurveDataset", &dataPoints, &datasetInfoArg, &seriesName, &portName))
		return nullptr;

	try
	{
		if (PyList_Check(datasetInfoArg))
		{
			if (PyList_GET_SIZE(datasetInfoArg) != 1)
				throw std::invalid_argument("Select exactly one DatasetInfo for CreateCurveDataset.");
			datasetInfoArg = PyList_GET_ITEM(datasetInfoArg, 0);
		}
		const DatasetInfoData *datasetInfo = PythonStructDatasetInfo_getData(datasetInfoArg);
		if (!datasetInfo)
			return nullptr;

		ot::JsonDocument rows;
		if (!rows.fromJson(dataPoints) || !rows.IsArray() || rows.Empty())
			throw std::invalid_argument("CreateCurveDataset requires a nonempty JSON array of datapoints.");

		const std::string quantityField = MetadataQuantity::getFieldName();
		const std::string seriesField = MetadataSeries::getFieldName();
		const std::string valuesField = "Values";
		std::string quantityLabel;
		CurveColumn quantityColumn;
		std::map<std::string, CurveColumn> parameters;
		bool firstRow = true;
		for (const ot::JsonValue& row : rows.GetArray())
		{
			if (!row.IsObject() || !row.HasMember(quantityField.c_str()) || !row[quantityField.c_str()].IsString() ||
				!row.HasMember(seriesField.c_str()) || !row[seriesField.c_str()].IsString() || !row.HasMember(valuesField.c_str()))
				throw std::invalid_argument("Every datapoint must contain Quantity, Series and Values.");

			const std::string rowQuantity = row[quantityField.c_str()].GetString();
			if (firstRow)
				quantityLabel = rowQuantity;
			if (quantityLabel.empty() || rowQuantity != quantityLabel)
				throw std::invalid_argument("CreateCurveDataset requires exactly one quantity.");
			quantityColumn.observe(row[valuesField.c_str()], quantityLabel, true);

			for (const auto& member : row.GetObject())
			{
				const std::string label = member.name.GetString();
				if (label == quantityField || label == seriesField || label == valuesField)
					continue;
				if (firstRow)
					parameters.try_emplace(label);
				const auto parameter = parameters.find(label);
				if (parameter == parameters.end())
					throw std::invalid_argument("All datapoints must have the same parameter fields.");
				parameter->second.observe(member.value, label, false);
			}
			if (row.MemberCount() != parameters.size() + 3)
				throw std::invalid_argument("All datapoints must have the same parameter fields.");
			firstRow = false;
		}

		MetadataSeries series(seriesName);
		MetadataQuantity quantity;
		quantity.quantityLabel = quantityLabel;
		quantity.quantityName = quantityLabel;
		if (quantityLabel == datasetInfo->m_quantityName && !datasetInfo->m_importedQuantityName.empty())
			quantity.quantityName = datasetInfo->m_importedQuantityName;
		quantity.dataDimensions = {1};

		const CurveValueType quantityType = quantityColumn.resolve(quantityLabel);
		const std::string& quantityUnit = datasetInfo->m_quantityUnit;
		if (quantityType == CurveValueType::Complex)
		{
			quantity.m_tupleDescription.setTupleTypeName(ot::TupleDescriptionComplex::name());
			quantity.m_tupleDescription.setTupleFormatName(ot::ComplexNumbers::getFormatString(ot::ComplexNumberFormat::Cartesian));
			const std::string type = ot::TypeNames::getDoubleTypeName();
			quantity.m_tupleDescription.setTupleElementDataTypes({type, type});
			quantity.m_tupleDescription.setTupleUnits({quantityUnit, quantityUnit});
		}
		else
		{
			quantity.m_tupleDescription.setTupleElementDataTypes({curveScalarTypeName(quantityType)});
			quantity.m_tupleDescription.setTupleUnits({quantityUnit});
		}

		ot::UID parameterID = 0;
		for (const auto& [label, column] : parameters)
		{
			MetadataParameter parameter;
			parameter.parameterName = label;
			const auto name = datasetInfo->m_importedParameterNamesByLabel.find(label);
			if (name != datasetInfo->m_importedParameterNamesByLabel.end() && !name->second.empty())
				parameter.parameterName = name->second;
			parameter.parameterLabel = label;
			const auto unit = datasetInfo->m_dependingParameterUnits.find(label);
			if (unit != datasetInfo->m_dependingParameterUnits.end())
				parameter.unit = unit->second;
			parameter.typeName = curveScalarTypeName(column.resolve(label));
			parameter.parameterUID = ++parameterID;
			quantity.dependingParameterIds.push_back(parameterID);
			series.addParameter(parameter);
		}
		series.addQuantity(quantity);

		MetadataCampaign campaign;
		campaign.addSeriesMetadata(std::move(series));

		ot::JsonDocument metadata;
		ot::JsonObject serializedCampaign;
		campaign.addToJsonObject(serializedCampaign, metadata.GetAllocator());
		metadata.AddMember("Selected Campaign", serializedCampaign, metadata.GetAllocator());
		const std::string serializedMetadata = ot::json::toJson(metadata);

		DataBuffer::instance().overridePortData(portName, dataPoints);
		DataBuffer::instance().overridePortMetaData(portName, serializedMetadata);
		Py_RETURN_NONE;
	}
	catch (const std::invalid_argument& error)
	{
		PyErr_SetString(PyExc_ValueError, error.what());
	}
	catch (const std::bad_alloc&)
	{
		return PyErr_NoMemory();
	}
	catch (const std::exception& error)
	{
		if (!PyErr_Occurred())
			PyErr_SetString(PyExc_RuntimeError, error.what());
	}
	return nullptr;
}
