// @otlicense
// File: SolverBase.cpp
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

#include "SolverBase.h"
#include "Application.h"

#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityResultUnstructuredMesh.h"
#include "OTModelEntities/EntityResultUnstructuredMeshData.h"
#include "OTModelEntities/EntityVisUnstructuredScalarVolume.h"
#include "OTModelEntities/EntityVisUnstructuredVectorVolume.h"
#include "OTServiceFoundation/ModelComponent.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

#undef min
#undef max

#include "OTSystem/OperatingSystem.h"
#include "OTServiceFoundation/UiComponent.h"

#include <windows.h> // winapi
#include <UserEnv.h>
#include <codecvt>
#include <stdlib.h>

void SolverBase::setData(EntityBase* _solverEntity, const std::string& _meshDataName, std::map<ot::UID, ot::EntityInformation>& _meshItemInfo,
						 std::map<ot::UID, EntityProperties>& _entityProperties, std::map<std::string, size_t>& _groupNameToIdMap,
						 std::map<std::string, EntityProperties>& _materialProperties)
{
	solverEntity = _solverEntity;
	meshDataName = _meshDataName;
	meshItemInfo = _meshItemInfo;
	entityProperties = _entityProperties;
	groupNameToIdMap = _groupNameToIdMap;
	materialProperties = _materialProperties;
}

bool SolverBase::isPECMaterial(const std::string& materialName)
{
	EntityPropertiesSelection* materialType = dynamic_cast<EntityPropertiesSelection*>(materialProperties[materialName].getProperty("Material type"));
	
	if (materialType != nullptr)
	{
		return (materialType->getValue() == "PEC");
	}

	return false;
}

void SolverBase::runSolverExe(const std::string& inputFileName, const std::string& solvTarget, const std::string& postTarget, const std::string& workingDirectory, ot::components::UiComponent* uiComponent)
{
	std::string exePath = ot::OperatingSystem::getEnvironmentVariableString("OPENTWIN_DEV_ROOT");
	if (exePath.empty())
	{
		// Get the path of the executable
#ifdef _WIN32
		char path[MAX_PATH] = { 0 };
		GetModuleFileNameA(NULL, path, MAX_PATH);
		exePath = path;
#else
		char result[PATH_MAX];
		ssize_t count = readlink("/proc/self/exe", result, PATH_MAX);
		ca_cert_flile = std::string(result, (count > 0) ? count : 0);
#endif
		exePath = exePath.substr(0, exePath.rfind('\\'));
	}
	else
	{
		exePath += "\\Deployment";
	}

	std::string commandLine = "\"" + exePath + "\\getdp.exe\"" + " model -solve " + solvTarget + " -post " + postTarget;

	if (!runExecutableAndWaitForCompletion(commandLine, workingDirectory, uiComponent))
	{
		throw std::string("ERROR: Unable to run GETDP executable. Command line: " + commandLine);
	}
}

#pragma comment(lib, "userenv.lib")

bool SolverBase::runExecutableAndWaitForCompletion(std::string commandLine, std::string workingDirectory, ot::components::UiComponent* uiComponent)
{
	HANDLE hToken = NULL;
	BOOL ok = OpenProcessToken(GetCurrentProcess(), TOKEN_READ, &hToken);
	assert(ok);

	wchar_t* penv = nullptr;
	ok = CreateEnvironmentBlock((void**)&penv, hToken, TRUE);
	assert(ok);

	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> strconverter;
	std::wstring wideString = strconverter.from_bytes(commandLine);

	LPWSTR cl = new WCHAR[wideString.size() + 1];
	wcscpy_s(cl, wideString.size() + 1, wideString.c_str());

	std::wstring workDir = strconverter.from_bytes(workingDirectory);
	LPWSTR wd = new WCHAR[workDir.size() + 1];
	wcscpy_s(wd, workDir.size() + 1, workDir.c_str());

	STARTUPINFO info;
	PROCESS_INFORMATION processInfo;

	HANDLE g_hChildStd_OUT_Rd = NULL;
	HANDLE g_hChildStd_OUT_Wr = NULL;

	SECURITY_ATTRIBUTES saAttr;

	saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
	saAttr.bInheritHandle = TRUE;
	saAttr.lpSecurityDescriptor = NULL;

	bool success = true;

	if (!CreatePipe(&g_hChildStd_OUT_Rd, &g_hChildStd_OUT_Wr, &saAttr, 0))
	{
		success = false;
	}
	else
	{
		if (!SetHandleInformation(g_hChildStd_OUT_Rd, HANDLE_FLAG_INHERIT, 0))
		{
			CloseHandle(g_hChildStd_OUT_Wr);
			success = false;
		}
		else
		{
			ZeroMemory(&info, sizeof(info));
			info.cb = sizeof(info);
			info.hStdError = g_hChildStd_OUT_Wr;
			info.hStdOutput = g_hChildStd_OUT_Wr;
			info.dwFlags |= (STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW);
			info.wShowWindow = SW_HIDE;

			ZeroMemory(&processInfo, sizeof(processInfo));

			if (CreateProcess(NULL, cl, NULL, NULL, TRUE, CREATE_UNICODE_ENVIRONMENT | ABOVE_NORMAL_PRIORITY_CLASS, penv, wd, &info, &processInfo))
			{
				CloseHandle(g_hChildStd_OUT_Wr);
				readFromPipe(g_hChildStd_OUT_Rd, uiComponent);

				WaitForSingleObject(processInfo.hProcess, INFINITE);
				CloseHandle(processInfo.hProcess);
				CloseHandle(processInfo.hThread);
			}
			else
			{
				CloseHandle(g_hChildStd_OUT_Wr);
				success = false;
			}
		}
	}

	delete[] cl;
	cl = nullptr;

	DestroyEnvironmentBlock(penv);

	return success;
}

void SolverBase::readFromPipe(HANDLE g_hChildStd_OUT_Rd, ot::components::UiComponent* uiComponent)

// Read output from the child process's pipe for STDOUT
// and write to the parent process's pipe for STDOUT. 
// Stop when there is no more data. 
{
	#define BUFSIZE 4096 

	DWORD dwRead;
	CHAR chBuf[BUFSIZE];
	BOOL bSuccess = FALSE;

	std::string lastProgressText;

	for (;;)
	{
		bSuccess = ReadFile(g_hChildStd_OUT_Rd, chBuf, BUFSIZE, &dwRead, NULL);
		if (!bSuccess || dwRead == 0) break;

		std::string text(chBuf, dwRead);

		normalizeLineEndings(text);

		updateSolverLogAndProgress(text, uiComponent, lastProgressText);

		if (!bSuccess) break;
	}
}

void SolverBase::normalizeLineEndings(std::string& text)
{
	std::string normalized;
	normalized.reserve(text.size());

	for (std::size_t i = 0; i < text.size(); ++i)
	{
		if (text[i] == '\r')
		{
			// Convert '\r\n' or '\r' to '\n'
			normalized.push_back('\n');

			// Skip '\n' if this is a Windows line ending
			if (i + 1 < text.size() && text[i + 1] == '\n')
				++i;
		}
		else
		{
			normalized.push_back(text[i]);
		}
	}

	text.swap(normalized);
}

std::optional<SolverBaseParsedLine> SolverBase::parseLine(const std::string& line)
{
	std::size_t i = 0;

	// Skip leading whitespace
	while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i])))
		++i;

	// Parse the numeric value
	if (i >= line.size() || !std::isdigit(static_cast<unsigned char>(line[i])))
		return std::nullopt;

	int value = 0;
	while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])))
	{
		value = value * 10 + (line[i] - '0');
		++i;
	}

	// Expect a percent sign
	if (i >= line.size() || line[i] != '%')
		return std::nullopt;

	// Find the colon after the percent sign
	auto colonPos = line.find(':', i + 1);
	if (colonPos == std::string::npos)
		return std::nullopt;

	// Extract the text after the colon
	std::string text = line.substr(colonPos + 1);

	// Optionally trim leading whitespace after the colon
	std::size_t start = 0;
	while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])))
		++start;

	text.erase(0, start);

	return SolverBaseParsedLine{ value, text };
}


void SolverBase::updateSolverLogAndProgress(const std::string &text, ot::components::UiComponent* uiComponent, std::string &lastProgressText)
{
	std::istringstream input(text);
	std::ostringstream output;

	std::string line;

	while (std::getline(input, line))
	{
		if (auto parsed = parseLine(line))
		{
			if (parsed->textAfterColon != lastProgressText)
			{
				uiComponent->setProgressInformation(parsed->textAfterColon, false);
				lastProgressText = parsed->textAfterColon;
			}

			uiComponent->setProgress(parsed->number);
		}
		else
		{
			output << line << '\n';
		}
	}

	uiComponent->displayMessage(output.str());
	solverOutput << output.str();
}

void SolverBase::convertScalarVolume(const std::string& tempDirPath, std::map<std::string, std::string>& nodeToValueMap, Application* app, EntityBase*resultParent,
                                                  long long &globalVisualizationMeshID, long long &globalVisualizationMeshVersion, double &globalMinValue, double &globalMaxValue, const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title)
{
    // The GetDP table contains corner coordinates and scalar values for each tetrahedron.
    std::string resultFileName = tempDirPath + "\\" + fileStem + ".pos";
    std::ifstream resultFile(resultFileName);

    std::map<std::string, size_t> nodeToIndexMap;
    std::list<std::string> nodeList;
    std::list<std::string> valueList;
    std::list<std::vector<size_t>> cellList;
    size_t cellListSize = 0;

    size_t nodeIndex = 0;

    // Now read the file line by line
    const int elementsPerRow = 21;

    std::vector<std::string> elements;
    elements.resize(elementsPerRow);

    bool fileEndReached = false;
    while (!fileEndReached)
    {
        for (int index = 0; index < elementsPerRow; index++)
        {
            if (!(resultFile >> elements[index]))
            {
                // We have reached the end of the file
                fileEndReached = true;
                break;
            }
        }

        if (!fileEndReached)
        {
            // Now we process the line
            std::string n1 = elements[2] + " " + elements[3] + " " + elements[4];
            std::string n2 = elements[5] + " " + elements[6] + " " + elements[7];
            std::string n3 = elements[8] + " " + elements[9] + " " + elements[10];
            std::string n4 = elements[11] + " " + elements[12] + " " + elements[13];

            size_t indexN1 = getOrAddNode(n1, elements[17], nodeToIndexMap, nodeList, valueList, nodeIndex, nodeToValueMap);
            size_t indexN2 = getOrAddNode(n2, elements[18], nodeToIndexMap, nodeList, valueList, nodeIndex, nodeToValueMap);
            size_t indexN3 = getOrAddNode(n3, elements[19], nodeToIndexMap, nodeList, valueList, nodeIndex, nodeToValueMap);
            size_t indexN4 = getOrAddNode(n4, elements[20], nodeToIndexMap, nodeList, valueList, nodeIndex, nodeToValueMap);

            std::vector<size_t> cell{ indexN1, indexN2, indexN3, indexN4 };
            cellList.push_back(cell);

            cellListSize += 6;
        }
    }

    resultFile.close();

    if (cellList.empty())
    {
        throw std::string("No volume results in ") + resultFileName;
    }

    // Create the global mesh item if needed
    if (globalVisualizationMeshID == -1 || globalVisualizationMeshVersion == -1)
    {
        storeMesh(4, 10, nodeList, cellList, cellListSize, app, resultParent, globalVisualizationMeshID, globalVisualizationMeshVersion);
    }

    // Create the value data item
    long long scalarDataID = -1;
    long long scalarDataVersion = -1;
    storeMeshScalarData(nodeList.size(), cellList.size(), valueList, app, resultParent, scalarDataID, scalarDataVersion);

    // Create the value volume item
    EntityVis2D3D* visualizationEntity = new EntityVisUnstructuredScalarVolume(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    visualizationEntity->setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
    visualizationEntity->setName(resultParent->getName() + "/Results/" + resultName);
    visualizationEntity->setUnit(unit);
    visualizationEntity->setTreeItemEditable(true);
    visualizationEntity->setInitiallyHidden(true);
    visualizationEntity->registerCallbacks(
        ot::EntityCallbackBase::Callback::Properties |
        ot::EntityCallbackBase::Callback::Selection |
        ot::EntityCallbackBase::Callback::DataNotify,
        OT_INFO_SERVICE_TYPE_VisualizationService
    );

    visualizationEntity->createProperties();

    visualizationEntity->setSource(scalarDataID, scalarDataVersion);
    visualizationEntity->setMesh(globalVisualizationMeshID, globalVisualizationMeshVersion);

    findScalarRange(valueList, globalMinValue, globalMaxValue);
    visualizationEntity->setGlobalRange(globalMinValue, globalMaxValue);

    visualizationEntity->storeToDataBase();

    app->getModelComponent()->addNewTopologyEntity(visualizationEntity->getEntityID(), visualizationEntity->getEntityStorageVersion(), false);

    delete visualizationEntity;
    visualizationEntity = nullptr;

    // Now write the vtk file information based on the intermediate data structures
    std::string vtkFileName = tempDirPath + "\\" + fileStem + ".vtu";
    std::ofstream vtkFile(vtkFileName);

    vtkFile << "# vtk DataFile Version 2.0" << std::endl;
    vtkFile << title << std::endl;
    vtkFile << "ASCII" << std::endl;
    vtkFile << "DATASET UNSTRUCTURED_GRID" << std::endl << std::endl;

    vtkFile << "POINTS " << nodeList.size() << " float" << std::endl;
    for (auto node : nodeList)
    {
        vtkFile << node << std::endl;
    }

    vtkFile << std::endl << "CELLS " << cellList.size() << " " << 5 * cellList.size() << std::endl;
    for (auto cell : cellList)
    {
        vtkFile << "4 " << cell[0] << " " << cell[1] << " " << cell[2] << " " << cell[3] << std::endl;
    }

    vtkFile << std::endl << "CELL_TYPES " << cellList.size() << std::endl;
    for (auto cell : cellList)
    {
        vtkFile << "10" << std::endl;
    }

    vtkFile << std::endl << "POINT_DATA " << nodeList.size() << std::endl;
    vtkFile << "SCALARS scalars float 1" << std::endl;
    vtkFile << "LOOKUP_TABLE default" << std::endl;

    for (auto value : valueList)
    {
        vtkFile << value << std::endl;
    }

    vtkFile.close();
}

void SolverBase::findScalarRange(std::list<std::string> &valueList, double &globalMinValue, double &globalMaxValue)
{
    if (valueList.empty())
    {
        globalMinValue = globalMaxValue = 0.0;
        return;
    }

    globalMaxValue = std::numeric_limits<double>::lowest();
    globalMinValue = std::numeric_limits<double>::max();

    for (const auto& scalar : valueList)
    {
        double value = atof(scalar.c_str());

        globalMaxValue = std::max(globalMaxValue, value);
        globalMinValue = std::min(globalMinValue, value);
    }
}

size_t SolverBase::getOrAddNode(const std::string& node, const std::string& value,
                                          std::map<std::string, size_t> &nodeToIndexMap, std::list<std::string> &nodeList, std::list<std::string> &valueList,
                                          size_t &nodeIndex, std::map<std::string, std::string>& nodeToValueMap)
{
    size_t index = 0;

    if (nodeToIndexMap.count(node) == 0)
    {
        index = nodeIndex;
        nodeIndex++;

        nodeToIndexMap[node] = index;

        nodeList.push_back(node);
        valueList.push_back(value);

        if (!value.empty())
        {
            nodeToValueMap[node] = value;
        }
    }
    else
    {
        index = nodeToIndexMap[node];
    }

    return index;
}

void SolverBase::storeMesh(int numberNodes, int cellType, std::list<std::string>& nodeList, std::list<std::vector<size_t>>& cellList, size_t& cellListSize, Application* app, EntityBase* resultParent, long long& visualizationMeshID, long long& visualizationMeshVersion)
{
    // Create the global mesh item if needed
    EntityBinaryData* xcoord = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
    EntityBinaryData* ycoord = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
    EntityBinaryData* zcoord = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
    EntityBinaryData* cells = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    double* xc = new double[nodeList.size()];
    double* yc = new double[nodeList.size()];
    double* zc = new double[nodeList.size()];

    size_t index = 0;
    for (auto node : nodeList)
    {
        std::stringstream ss(node);

        ss >> xc[index];
        ss >> yc[index];
        ss >> zc[index];

        index++;
        assert(index <= nodeList.size());
    }

    xcoord->setData((char*)xc, sizeof(double) * nodeList.size());
    ycoord->setData((char*)yc, sizeof(double) * nodeList.size());
    zcoord->setData((char*)zc, sizeof(double) * nodeList.size());

    xcoord->storeToDataBase();
    ycoord->storeToDataBase();
    zcoord->storeToDataBase();

    delete[] xc; xc = nullptr;
    delete[] yc; yc = nullptr;
    delete[] zc; zc = nullptr;

    int* c = new int[cellListSize];

    index = 0;
    for (auto cell : cellList)
    {
        c[index++] = numberNodes;

        for (size_t nodeIndex = 0; nodeIndex < numberNodes; nodeIndex++)
        {
            c[index++] = (int)cell[nodeIndex];
        }

        c[index++] = cellType;

        assert(index <= cellListSize);
    }

    cells->setData((char*)c, sizeof(int) * cellListSize);
    cells->storeToDataBase();

    delete[] c; c = nullptr;

    long long xcEntityID        = xcoord->getEntityID();
    long long xcEntityVersion   = xcoord->getEntityStorageVersion();
    long long ycEntityID        = ycoord->getEntityID();
    long long ycEntityVersion   = ycoord->getEntityStorageVersion();
    long long zcEntityID        = zcoord->getEntityID();
    long long zcEntityVersion   = zcoord->getEntityStorageVersion();
    long long cellEntityID      = cells->getEntityID();
    long long cellEntityVersion = cells->getEntityStorageVersion();

    EntityResultUnstructuredMesh* visualizationMesh = new EntityResultUnstructuredMesh(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    visualizationMesh->setMeshData(nodeList.size(), cellList.size(), cellListSize, xcoord, ycoord, zcoord, cells);

    visualizationMesh->storeToDataBase();

    app->getModelComponent()->addNewDataEntity(xcEntityID, xcEntityVersion, visualizationMesh->getEntityID());
    app->getModelComponent()->addNewDataEntity(ycEntityID, ycEntityVersion, visualizationMesh->getEntityID());
    app->getModelComponent()->addNewDataEntity(zcEntityID, zcEntityVersion, visualizationMesh->getEntityID());
    app->getModelComponent()->addNewDataEntity(cellEntityID, cellEntityVersion, visualizationMesh->getEntityID());

    app->getModelComponent()->addNewDataEntity(visualizationMesh->getEntityID(), visualizationMesh->getEntityStorageVersion(), resultParent->getEntityID());

    visualizationMeshID      = visualizationMesh->getEntityID();
    visualizationMeshVersion = visualizationMesh->getEntityStorageVersion();

    delete visualizationMesh;
    visualizationMesh = nullptr;
}

void SolverBase::storeMeshScalarData(size_t numberPoints, size_t numberCells, std::list<std::string>& valueList, Application* app, EntityBase* resultParent, long long& visualizationMeshDataID, long long& visualizationMeshDataVersion)
{
    // Create the value data item
    EntityBinaryData* pointScalar = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
    EntityBinaryData* pointVector = nullptr;
    EntityBinaryData* cellScalar = nullptr;
    EntityBinaryData* cellVector = nullptr;

    float* p = new float[valueList.size()];

    size_t index = 0;
    for (auto value : valueList)
    {
        p[index] = (float)atof(value.c_str());

        index++;
        assert(index <= valueList.size());
    }

    pointScalar->setData((char*)p, sizeof(float) * valueList.size());
    pointScalar->storeToDataBase();

    delete[] p; p = nullptr;

    long long pointScalarID      = pointScalar->getEntityID();
    long long pointScalarVersion = pointScalar->getEntityStorageVersion();

    EntityResultUnstructuredMeshData* visualizationMeshData = new EntityResultUnstructuredMeshData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    visualizationMeshData->setData(numberPoints, numberCells, pointScalar, pointVector, cellScalar, cellVector);
    visualizationMeshData->storeToDataBase();

    app->getModelComponent()->addNewDataEntity(pointScalarID, pointScalarVersion, visualizationMeshData->getEntityID());
    app->getModelComponent()->addNewDataEntity(visualizationMeshData->getEntityID(), visualizationMeshData->getEntityStorageVersion(), resultParent->getEntityID());

    visualizationMeshDataID      = visualizationMeshData->getEntityID();
    visualizationMeshDataVersion = visualizationMeshData->getEntityStorageVersion();

    delete visualizationMeshData;
    visualizationMeshData = nullptr;
}

void SolverBase::convertVectorVolume(const std::string& tempDirPath, Application* app, EntityBase* resultParent, long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion, const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title)
{
    // The GetDP table contains corner coordinates and four vector samples per tetrahedron.
    std::string resultFileName = tempDirPath + "\\" + fileStem + ".pos";
    std::ifstream resultFile(resultFileName);

    std::map<std::string, size_t> nodeToIndexMap;
    std::list<std::string> nodeList;
    std::list<std::vector<size_t>> cellList;
    std::list<std::array<double, 3>> vectorList;
    std::list<double> magnitudeList;
    size_t cellListSize = 0;

    size_t nodeIndex = 0;

    // Now read the file line by line
    const int elementsPerRow = 29;

    std::vector<std::string> elements;
    elements.resize(elementsPerRow);

    bool fileEndReached = false;
    while (!fileEndReached)
    {
        for (int index = 0; index < elementsPerRow; index++)
        {
            if (!(resultFile >> elements[index]))
            {
                // We have reached the end of the file
                fileEndReached = true;
                break;
            }
        }

        if (!fileEndReached)
        {
            // Now we process the line
            std::string n1 = elements[2] + " " + elements[3] + " " + elements[4];
            std::string n2 = elements[5] + " " + elements[6] + " " + elements[7];
            std::string n3 = elements[8] + " " + elements[9] + " " + elements[10];
            std::string n4 = elements[11] + " " + elements[12] + " " + elements[13];

            size_t indexN1 = getOrAddCellNode(n1, nodeToIndexMap, nodeList, nodeIndex);
            size_t indexN2 = getOrAddCellNode(n2, nodeToIndexMap, nodeList, nodeIndex);
            size_t indexN3 = getOrAddCellNode(n3, nodeToIndexMap, nodeList, nodeIndex);
            size_t indexN4 = getOrAddCellNode(n4, nodeToIndexMap, nodeList, nodeIndex);

            double x1 = atof(elements[17].c_str());
            double y1 = atof(elements[18].c_str());
            double z1 = atof(elements[19].c_str());

            double x2 = atof(elements[20].c_str());
            double y2 = atof(elements[21].c_str());
            double z2 = atof(elements[22].c_str());

            double x3 = atof(elements[23].c_str());
            double y3 = atof(elements[24].c_str());
            double z3 = atof(elements[25].c_str());

            double x4 = atof(elements[26].c_str());
            double y4 = atof(elements[27].c_str());
            double z4 = atof(elements[28].c_str());

            double xAverage = 0.25 * (x1 + x2 + x3 + x4);
            double yAverage = 0.25 * (y1 + y2 + y3 + y4);
            double zAverage = 0.25 * (z1 + z2 + z3 + z4);

            double magnitude = sqrt(xAverage * xAverage + yAverage * yAverage + zAverage * zAverage);

            const std::array<double, 3> averageVector{ xAverage, yAverage, zAverage };

            std::vector<size_t> cell{ indexN1, indexN2, indexN3, indexN4 };
            cellList.push_back(cell);
            vectorList.push_back(averageVector);
            magnitudeList.push_back(magnitude);

            cellListSize += 6;
        }
    }

    resultFile.close();
    if (cellList.empty())
    {
        throw std::string("No vector volume results in ") + resultFileName;
    }

    // Create the global mesh item if needed
    if (globalVisualizationMeshID == -1 || globalVisualizationMeshVersion == -1)
    {
        storeMesh(4, 10, nodeList, cellList, cellListSize, app, resultParent, globalVisualizationMeshID, globalVisualizationMeshVersion);
    }

    // Create the vector data item
    long long vectorDataID = -1;
    long long vectorDataVersion = -1;
    storeMeshVectorData(nodeList.size(), cellList.size(), magnitudeList, vectorList, app, resultParent, vectorDataID, vectorDataVersion);

    // Create the vector volume item
    EntityVis2D3D* visualizationEntity = new EntityVisUnstructuredVectorVolume(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    visualizationEntity->setResultType(EntityResultBase::UNSTRUCTURED_VECTOR);
    visualizationEntity->setName(resultParent->getName() + "/Results/" + resultName);
    visualizationEntity->setUnit(unit);
    visualizationEntity->setTreeItemEditable(true);
    visualizationEntity->setInitiallyHidden(true);
    visualizationEntity->registerCallbacks(
        ot::EntityCallbackBase::Callback::Properties |
        ot::EntityCallbackBase::Callback::Selection |
        ot::EntityCallbackBase::Callback::DataNotify,
        OT_INFO_SERVICE_TYPE_VisualizationService
    );

    visualizationEntity->createProperties();

    visualizationEntity->setSource(vectorDataID, vectorDataVersion);
    visualizationEntity->setMesh(globalVisualizationMeshID, globalVisualizationMeshVersion);

    visualizationEntity->storeToDataBase();

    app->getModelComponent()->addNewTopologyEntity(visualizationEntity->getEntityID(), visualizationEntity->getEntityStorageVersion(), false);

    delete visualizationEntity;
    visualizationEntity = nullptr;

    // Now write the vtk file information based on the intermediate data structures
    std::string vtkFileName = tempDirPath + "\\" + fileStem + ".vtu";
    std::ofstream vtkFile(vtkFileName);

    vtkFile << "# vtk DataFile Version 2.0" << std::endl;
    vtkFile << title << std::endl;
    vtkFile << "ASCII" << std::endl;
    vtkFile << "DATASET UNSTRUCTURED_GRID" << std::endl << std::endl;

    vtkFile << "POINTS " << nodeList.size() << " float" << std::endl;
    for (auto node : nodeList)
    {
        vtkFile << node << std::endl;
    }

    vtkFile << std::endl << "CELLS " << cellList.size() << " " << 5 * cellList.size() << std::endl;
    for (auto cell : cellList)
    {
        vtkFile << "4 " << cell[0] << " " << cell[1] << " " << cell[2] << " " << cell[3] << std::endl;
    }

    vtkFile << std::endl << "CELL_TYPES " << cellList.size() << std::endl;
    for (auto cell : cellList)
    {
        vtkFile << "10" << std::endl;
    }

    vtkFile << std::endl << "CELL_DATA " << vectorList.size() << std::endl;
    vtkFile << "SCALARS scalars float 1" << std::endl;
    vtkFile << "LOOKUP_TABLE default" << std::endl;

    for (auto magnitude : magnitudeList)
    {
        vtkFile << magnitude << std::endl;
    }

    vtkFile << "VECTORS vectors float" << std::endl;

    for (auto vector : vectorList)
    {
        vtkFile << vector[0] << " " << vector[1] << " " << vector[2] << std::endl;
    }

    vtkFile.close();
}

size_t SolverBase::getOrAddCellNode(const std::string& node, std::map<std::string, size_t>& nodeToIndexMap, std::list<std::string>& nodeList, size_t& nodeIndex)
{
    size_t index = 0;

    if (nodeToIndexMap.count(node) == 0)
    {
        index = nodeIndex;
        nodeIndex++;

        nodeToIndexMap[node] = index;

        nodeList.push_back(node);
    }
    else
    {
        index = nodeToIndexMap[node];
    }

    return index;
}

void SolverBase::storeMeshVectorData(size_t numberPoints, size_t numberCells, const std::list<double>& magnitudeList, const std::list<std::array<double, 3>>& vectorList, Application* app, EntityBase* resultParent, long long& visualizationMeshDataID, long long& visualizationMeshDataVersion)
{
    // Store cell vectors and their magnitudes.
    EntityBinaryData* pointScalar = nullptr;
    EntityBinaryData* pointVector = nullptr;
    EntityBinaryData* cellScalar = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);
    EntityBinaryData* cellVector = new EntityBinaryData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    float* m = new float[magnitudeList.size()];

    size_t index = 0;
    for (auto mag : magnitudeList)
    {
        m[index] = (float)mag;

        index++;
        assert(index <= magnitudeList.size());
    }

    cellScalar->setData((char*)m, sizeof(float) * magnitudeList.size());
    cellScalar->storeToDataBase();

    delete[] m; m = nullptr;

    float* v = new float[3 * vectorList.size()];

    index = 0;
    for (const auto& vector : vectorList)
    {
        v[index++] = static_cast<float>(vector[0]);
        v[index++] = static_cast<float>(vector[1]);
        v[index++] = static_cast<float>(vector[2]);

        assert(index <= 3 * vectorList.size());
    }

    cellVector->setData((char*)v, sizeof(float) * 3 * vectorList.size());
    cellVector->storeToDataBase();

    delete[] v; v = nullptr;

    long long cellScalarID      = cellScalar->getEntityID();
    long long cellScalarVersion = cellScalar->getEntityStorageVersion();
    long long cellVectorID      = cellVector->getEntityID();
    long long cellVectorVersion = cellVector->getEntityStorageVersion();

    EntityResultUnstructuredMeshData* visualizationMeshData = new EntityResultUnstructuredMeshData(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

    visualizationMeshData->setData(numberPoints, numberCells, pointScalar, pointVector, cellScalar, cellVector);
    visualizationMeshData->storeToDataBase();

    app->getModelComponent()->addNewDataEntity(cellScalarID, cellScalarVersion, visualizationMeshData->getEntityID());
    app->getModelComponent()->addNewDataEntity(cellVectorID, cellVectorVersion, visualizationMeshData->getEntityID());
    app->getModelComponent()->addNewDataEntity(visualizationMeshData->getEntityID(), visualizationMeshData->getEntityStorageVersion(), resultParent->getEntityID());

    visualizationMeshDataID = visualizationMeshData->getEntityID();
    visualizationMeshDataVersion = visualizationMeshData->getEntityStorageVersion();

    delete visualizationMeshData;
    visualizationMeshData = nullptr;
}
