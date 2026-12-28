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
#include <set>
#include <limits>

#undef min
#undef max

#include "OTSystem/OperatingSystem.h"
#include "OTServiceFoundation/UiComponent.h"

#include <windows.h> // winapi
#include <UserEnv.h>
#include <codecvt>
#include <stdlib.h>

#include <boost/geometry.hpp>
#include <boost/geometry/index/rtree.hpp>

namespace {
    namespace bg = boost::geometry;
    namespace bgi = boost::geometry::index;
    using ResultPoint = bg::model::point<double, 3, bg::cs::cartesian>;

    class ResultNodeIndex {
    public:
        explicit ResultNodeIndex(bool refined) : m_refined(refined) {}

        std::vector<size_t> addCell(const std::vector<std::string>& row, size_t corners,
            std::list<std::string>& nodes, std::list<std::string>* values = nullptr, bool insert = true)
        {
            std::array<std::array<double, 3>, 4> coordinates{};
            double tolerance = 0.0;
            if (m_refined)
            {
                double coordinateScale = 0.0;
                for (size_t corner = 0; corner < corners; ++corner)
                {
                    for (size_t axis = 0; axis < 3; ++axis)
                    {
                        const double value = atof(row[2 + 3 * corner + axis].c_str());
                        coordinates[corner][axis] = value;
                        coordinateScale = std::max(coordinateScale, std::abs(value));
                    }
                }
                // GetDP evaluates neighboring subcells separately, so shared points can differ by roundoff.
                tolerance = 64.0 * std::numeric_limits<double>::epsilon() * coordinateScale;
                for (size_t corner = 1; corner < corners; ++corner)
                {
                    for (size_t other = 0; other < corner; ++other)
                    {
                        const double edgeWidth = std::max({
                            std::abs(coordinates[corner][0] - coordinates[other][0]),
                            std::abs(coordinates[corner][1] - coordinates[other][1]),
                            std::abs(coordinates[corner][2] - coordinates[other][2])
                        });
                        // Preserve distinct corners even on small cells far from the origin.
                        tolerance = std::min(tolerance, 0.125 * edgeWidth);
                    }
                }
            }

            std::vector<size_t> cell;
            cell.reserve(corners);
            for (size_t corner = 0; corner < corners; ++corner)
            {
                const size_t offset = 2 + 3 * corner;
                const std::string node = row[offset] + " " + row[offset + 1] + " " + row[offset + 2];
                const size_t nextIndex = nodes.size();
                const size_t index = getOrInsert(node, coordinates[corner], tolerance, nextIndex, insert);
                if (index == nextIndex)
                {
                    nodes.push_back(node);
                    if (values) values->push_back(row[5 + 3 * corners + corner]);
                }
                cell.push_back(index);
            }
            return cell;
        }

    private:
        size_t getOrInsert(const std::string& node, const std::array<double, 3>& coordinates, double tolerance, size_t nextIndex, bool insert)
        {
            if (!m_refined)
            {
                if (insert) return m_exactNodes.emplace(node, nextIndex).first->second;
                const auto existing = m_exactNodes.find(node);
                return existing == m_exactNodes.end() ? std::numeric_limits<size_t>::max() : existing->second;
            }

            const auto [x, y, z] = coordinates;
            const bg::model::box<ResultPoint> search(
                ResultPoint(x - tolerance, y - tolerance, z - tolerance),
                ResultPoint(x + tolerance, y + tolerance, z + tolerance));
            const auto existing = m_refinedNodes.qbegin(bgi::intersects(search));
            if (existing != m_refinedNodes.qend())
            {
                return existing->second;
            }

            if (!insert) return std::numeric_limits<size_t>::max();
            m_refinedNodes.insert({ ResultPoint(x, y, z), nextIndex });
            return nextIndex;
        }

        bool m_refined;
        std::map<std::string, size_t> m_exactNodes;
        bgi::rtree<std::pair<ResultPoint, size_t>, bgi::quadratic<16>> m_refinedNodes;
    };

    bool readResultRow(std::istream& file, std::vector<std::string>& fields, const std::string& fileName)
    {
        if (!(file >> fields.front())) return false;
        for (size_t column = 1; column < fields.size(); ++column)
        {
            if (!(file >> fields[column]))
            {
                throw std::string("Incomplete GetDP result row in ") + fileName;
            }
        }
        return true;
    }
}

void SolverBase::setData(EntityBase* _solverEntity, const std::string& _meshDataName, std::map<ot::UID, ot::EntityInformation>& _meshItemInfo,
						 std::map<ot::UID, EntityProperties>& _entityProperties, std::map<std::string, size_t>& _groupNameToIdMap,
						 std::map<std::string, EntityProperties>& _materialProperties, int _meshOrder)
{
	solverEntity = _solverEntity;
	meshDataName = _meshDataName;
	meshOrder = _meshOrder;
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
	if (m_stopToken.stop_requested()) return true;

	HANDLE hToken = NULL;
	BOOL ok = OpenProcessToken(GetCurrentProcess(), TOKEN_READ, &hToken);
	assert(ok);

	wchar_t* penv = nullptr;
	ok = CreateEnvironmentBlock((void**)&penv, hToken, TRUE);
	CloseHandle(hToken);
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
				{
					// ReadFile can block indefinitely. Terminate only this child, even if it is silent.
					// Unregister the callback before closing the process handle.
					std::stop_callback abort(m_stopToken, [process = processInfo.hProcess]() {
						TerminateProcess(process, ERROR_CANCELLED);
					});
					readFromPipe(g_hChildStd_OUT_Rd, uiComponent);
					WaitForSingleObject(processInfo.hProcess, INFINITE);
				}
				CloseHandle(processInfo.hProcess);
				CloseHandle(processInfo.hThread);
			}
			else
			{
				CloseHandle(g_hChildStd_OUT_Wr);
				success = false;
			}
		}
		CloseHandle(g_hChildStd_OUT_Rd);
	}

	delete[] wd;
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
			if (!uiComponent || m_stopToken.stop_requested()) continue;
			if (parsed->textAfterColon != lastProgressText)
			{
				uiComponent->setProgressInformation(parsed->textAfterColon, false, true);
				lastProgressText = parsed->textAfterColon;
			}

			uiComponent->setProgress(parsed->number);
		}
		else
		{
			output << line << '\n';
		}
	}

	if (uiComponent) uiComponent->displayMessage(output.str());
	solverOutput << output.str();
}

void SolverBase::readScalarResultMesh(const std::string& fileName, size_t corners, std::list<std::string>& nodeList,
    std::list<std::string>& valueList, std::list<std::vector<size_t>>& cellList)
{
    std::ifstream resultFile(fileName);
    std::vector<std::string> row(5 + 4 * corners);
    ResultNodeIndex nodes(meshOrder > 1);
    while (readResultRow(resultFile, row, fileName))
    {
        cellList.push_back(nodes.addCell(row, corners, nodeList, &valueList));
    }
}

void SolverBase::readNormalHeatFlowSurface(std::istream& wall, std::istream& adjacent,
    std::list<std::string>& nodes, std::list<std::array<double, 3>>& vectors, std::list<std::vector<size_t>>& cells)
{
    ResultNodeIndex index(true);
    std::list<std::string> indexedNodes;
    std::set<std::vector<size_t>> wallFaces;
    std::vector<std::string> wallRow(17);
    while (readResultRow(wall, wallRow, "fixed-temperature surface table"))
    {
        auto face = index.addCell(wallRow, 3, indexedNodes);
        std::sort(face.begin(), face.end());
        wallFaces.insert(std::move(face));
    }

    std::vector<std::string> row(29);
    while (!wallFaces.empty() && readResultRow(adjacent, row, "adjacent material heat flux table"))
    {
        const auto tet = index.addCell(row, 4, indexedNodes, nullptr, false);
        if (std::count(tet.begin(), tet.end(), std::numeric_limits<size_t>::max()) > 1)
        {
            continue;
        }

        for (size_t opposite = 0; opposite < 4; ++opposite)
        {
            std::array<size_t, 3> corners = {(opposite + 1) % 4, (opposite + 2) % 4, (opposite + 3) % 4};
            std::vector<size_t> face = {tet[corners[0]], tet[corners[1]], tet[corners[2]]};
            std::sort(face.begin(), face.end());
            const auto match = wallFaces.find(face);
            if (match == wallFaces.end())
            {
                continue;
            }

            std::array<double, 3> edge1{}, edge2{}, inward{}, averageFlux{};
            for (size_t axis = 0; axis < 3; ++axis)
            {
                const double origin = std::stod(row[2 + 3 * corners[0] + axis]);
                edge1[axis] = std::stod(row[2 + 3 * corners[1] + axis]) - origin;
                edge2[axis] = std::stod(row[2 + 3 * corners[2] + axis]) - origin;
                inward[axis] = std::stod(row[2 + 3 * opposite + axis]) - origin;
                for (size_t corner : corners)
                {
                    averageFlux[axis] += std::stod(row[17 + 3 * corner + axis]) / 3.0;
                }
            }

            const std::array<double, 3> normal = {
                edge1[1] * edge2[2] - edge1[2] * edge2[1],
                edge1[2] * edge2[0] - edge1[0] * edge2[2],
                edge1[0] * edge2[1] - edge1[1] * edge2[0]
            };
            const double twiceArea = std::hypot(normal[0], normal[1], normal[2]);
            if (twiceArea == 0.0)
            {
                continue;
            }

            // Positive flux points from the source into the adjacent tetrahedron.
            const double inwardDot = normal[0] * inward[0] + normal[1] * inward[1] + normal[2] * inward[2];
            if (inwardDot == 0.0)
            {
                continue;
            }
            const double normalFlux = (inwardDot > 0.0 ? 1.0 : -1.0) *
                (normal[0] * averageFlux[0] + normal[1] * averageFlux[1] + normal[2] * averageFlux[2]) / twiceArea;
            if (!std::isfinite(normalFlux))
            {
                throw std::string("Invalid normal heat flux in adjacent material table.");
            }

            if (inwardDot < 0.0)
            {
                std::swap(corners[1], corners[2]);
            }
            wallFaces.erase(match);
            // The three vertex samples integrate a linear flux exactly on
            // this triangle. Do not mix the mean with neighbouring faces.
            const double normalScale = normalFlux / twiceArea * (inwardDot > 0.0 ? 1.0 : -1.0);
            vectors.push_back({normal[0] * normalScale, normal[1] * normalScale, normal[2] * normalScale});
            std::vector<size_t> cell;
            for (size_t corner : corners)
            {
                const size_t offset = 2 + 3 * corner;
                cell.push_back(nodes.size());
                nodes.push_back(row[offset] + " " + row[offset + 1] + " " + row[offset + 2]);
            }
            cells.push_back(std::move(cell));
        }
    }
}

bool SolverBase::convertNormalHeatFlowSurface(const std::string& wallFile, const std::string& adjacentFile,
    Application* app, EntityBase* resultParent, EntityVisUnstructuredVectorVolume::SurfaceField& field)
{
    std::list<std::string> nodes;
    std::list<std::array<double, 3>> vectors;
    std::list<std::vector<size_t>> cells;
    std::ifstream wall(wallFile);
    std::ifstream adjacent(adjacentFile);
    if (!wall || !adjacent)
    {
        throw std::string("Unable to read GetDP normal heat flux tables: ") + wallFile + ", " + adjacentFile;
    }
    readNormalHeatFlowSurface(wall, adjacent, nodes, vectors, cells);
    if (cells.empty())
    {
        return false;
    }

    long long meshID = -1, meshVersion = -1;
    storeMesh(3, 5, nodes, cells, 5 * cells.size(), app, resultParent, meshID, meshVersion);
    std::list<double> magnitudes;
    for (const auto& vector : vectors)
    {
        magnitudes.push_back(std::hypot(vector[0], vector[1], vector[2]));
    }
    long long sourceID = -1, sourceVersion = -1;
    storeMeshVectorData(nodes.size(), cells.size(), magnitudes, vectors, app, resultParent, sourceID, sourceVersion);
    field = {static_cast<ot::UID>(sourceID), static_cast<ot::UID>(sourceVersion),
        static_cast<ot::UID>(meshID), static_cast<ot::UID>(meshVersion)};
    return true;
}

void SolverBase::convertScalarVolume(const std::string& tempDirPath, Application* app, EntityBase* resultParent,
    long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion, double& globalMinValue, double& globalMaxValue,
    const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title)
{
    const std::string resultFileName = tempDirPath + "\\" + fileStem + ".pos";
    std::list<std::string> nodeList;
    std::list<std::string> valueList;
    std::list<std::vector<size_t>> cellList;
    readScalarResultMesh(resultFileName, 4, nodeList, valueList, cellList);
    const size_t cellListSize = 6 * cellList.size();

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

void SolverBase::storeMesh(int numberNodes, int cellType, std::list<std::string>& nodeList, std::list<std::vector<size_t>>& cellList, size_t cellListSize, Application* app, EntityBase* resultParent, long long& visualizationMeshID, long long& visualizationMeshVersion)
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
    visualizationMesh->setTetMeshSnapshot(m_tetMeshSnapshot);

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

void SolverBase::convertVectorVolume(const std::string& tempDirPath, Application* app, EntityBase* resultParent, long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion, const std::string& fileStem, const std::string& resultName, const std::string& unit, const std::string& title,
    const std::map<ot::UID, EntityVisUnstructuredVectorVolume::SurfaceField>& surfaceFields)
{
    const std::string resultFileName = tempDirPath + "\\" + fileStem + ".pos";
    std::ifstream resultFile(resultFileName);
    std::list<std::string> nodeList;
    std::list<std::vector<size_t>> cellList;
    std::list<std::array<double, 3>> vectorList;
    std::list<double> magnitudeList;

    // GetDP writes four vector samples per linear result tetrahedron.
    std::vector<std::string> row(29);
    ResultNodeIndex nodes(meshOrder > 1);
    while (readResultRow(resultFile, row, resultFileName))
    {
        cellList.push_back(nodes.addCell(row, 4, nodeList));
        std::array<double, 3> average{};
        for (size_t corner = 0; corner < 4; ++corner)
        {
            for (size_t axis = 0; axis < average.size(); ++axis)
            {
                average[axis] += 0.25 * atof(row[17 + 3 * corner + axis].c_str());
            }
        }
        vectorList.push_back(average);
        magnitudeList.push_back(std::hypot(average[0], average[1], average[2]));
    }
    const size_t cellListSize = 6 * cellList.size();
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
    auto* visualizationEntity = new EntityVisUnstructuredVectorVolume(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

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
    visualizationEntity->setSurfaceFields(surfaceFields);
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
