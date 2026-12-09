// @otlicense
// File: SolverElectrostatics.cpp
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

#include "SolverElectrostatics.h"
#include "Application.h"

#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/EntityVisUnstructuredScalarSurface.h"

#include "OTCommunication/ActionTypes.h"
#include "OTServiceFoundation/ModelComponent.h"


#undef min
#undef max

void SolverElectrostatics::writeInputFile(std::ofstream& _controlFile, Application *app)
{
    // Get map of all materials and their corresponding objects
    std::map<std::string, std::list<std::string>> materialsToObjectsMap;
    getMaterialsToObjectsMap(materialsToObjectsMap, app);

    // Get map of all shapes with potential definition
    std::map<std::string, double> potentialDefinitions;
    getPotentialDefinitions(potentialDefinitions);

    // Now we build (alias) names for each material
    std::map<std::string, std::string> materialNameToAliasMap;
    buildMaterialAliases(materialsToObjectsMap, materialNameToAliasMap);

    // Now we build (alias) names for each potential definition
    std::map<std::string, std::string> potentialNameToAliasMap;
    buildPotentialAliases(potentialDefinitions, potentialNameToAliasMap);

    // Write the groups defining the regions
    writeGroups(_controlFile, materialsToObjectsMap, materialNameToAliasMap, potentialDefinitions, potentialNameToAliasMap);

    // Write the functions defining the materials
    writeFunctions(_controlFile, materialNameToAliasMap);

    // Write the constraints defining the boundary conditions and potentials
    writeConstraints(_controlFile, potentialDefinitions, potentialNameToAliasMap);

    // Write the Jacobian
    writeJacobian(_controlFile);

    // Write the integration rules
    writeIntegration(_controlFile);

    // Write the function space
    writeFunctionSpace(_controlFile);

    // Write the formulation
    writeFormulation(_controlFile);

    // Write the resolution
    writeResolution(_controlFile);

    // Write the post-processing
    writePostProcessing(_controlFile);

    // Write the post-operation
    writePostOperation(_controlFile);
}

std::string SolverElectrostatics::runSolver(const std::string& tempDirPath, ot::components::UiComponent* uiComponent)
{
    runSolverExe("model", "EleSta_v", "Map", tempDirPath, uiComponent);

    return solverOutput.str();
}

void SolverElectrostatics::convertResults(const std::string& tempDirPath, Application* app, EntityBase* solverEntity)
{
    long long globalVisualizationMeshID = -1;
    long long globalVisualizationMeshVersion = -1;

    // We first need to convert the potential result file to a vtk file
    convertPotential(tempDirPath, app, solverEntity, globalVisualizationMeshID, globalVisualizationMeshVersion);

    // Now we convert the electric field results to a vtk file
    convertVectorVolume(tempDirPath, app, solverEntity, globalVisualizationMeshID, globalVisualizationMeshVersion, "efield", "E-Field", "V/m", "Electrostatic field strength");
}

void SolverElectrostatics::getMaterialsToObjectsMap(std::map<std::string, std::list<std::string>>& materialsToObjectsMap, Application* app)
{
    // Here we need to loop through all mesh items and their properties and get their materials
    for (auto item : entityProperties)
    {
        if (meshItemInfo[item.first].getEntityType() == "EntityMeshTetItem")
        {
            EntityPropertiesEntityList* materialProperty = dynamic_cast<EntityPropertiesEntityList*>(item.second.getProperty("Material"));

            if (materialProperty != nullptr)
            {
                std::string materialName = app->getModelComponent()->getCurrentMaterialName(materialProperty);
                materialsToObjectsMap[materialName].push_back(meshItemInfo[item.first].getEntityName());
            }
        }
    }
}

void SolverElectrostatics::getPotentialDefinitions(std::map<std::string, double>& potentialDefinitions)
{
    // Here we need to loop through all objects and their properties and check which one has a potential definition
    for (auto item : entityProperties)
    {
        EntityPropertiesDouble *potential = dynamic_cast<EntityPropertiesDouble*>(item.second.getProperty("Electrostatic Potential"));

        if (potential != nullptr)
        {
            potentialDefinitions[meshItemInfo[item.first].getEntityName()] = potential->getValue();
        }
    }
}

void SolverElectrostatics::buildMaterialAliases(std::map<std::string, std::list<std::string>>& materialsToObjectsMap, std::map<std::string, std::string>& materialNameToAliasMap)
{
    // Now we create an alias name "material#n" for each material
    int count = 1;
    for (auto material : materialsToObjectsMap)
    {
        materialNameToAliasMap[material.first] = "material" + std::to_string(count);
        count++;
    }
}

void SolverElectrostatics::buildPotentialAliases(std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    // Now we create an alias name "potential#n" for each potential definition
    int count = 1;
    for (auto material : potentialDefinitions)
    {
        potentialNameToAliasMap[material.first] = "potential" + std::to_string(count);
        count++;
    }
}

void SolverElectrostatics::writeGroups(std::ofstream& controlFile, 
                                       std::map<std::string, std::list<std::string>>& materialsToObjectsMap, std::map<std::string, std::string>& materialNameToAliasMap,
                                       std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    controlFile << "Group{\n\n";

    // Write for each material which shapes belong to this material (volume groups)
    std::list<std::string> volumeGroupNames;

    for (auto material : materialsToObjectsMap)
    {
        if (!isPECMaterial(material.first))
        {
            std::string groupName = materialNameToAliasMap[material.first];
            std::list<int> groupItemList = meshVolumeGroupIdList(material.second);
            std::string groupList = getGroupList(groupItemList);

            controlFile << "   " << groupName << " = Region[{" << groupList << "}]; \n";
            volumeGroupNames.push_back(groupName);
        }
    }
    controlFile << "\n";

    // Write the regions for potential definitions (surface groups)
    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "   " << potentialName << " = Region[{" << groupList << "}]; \n";
    }
    controlFile << "\n";

    // Write the background surface region
    controlFile <<
        "   SurfInf = Region[{" << groupNameToIdMap["$BOUNDARY"] << "}]; \n\n";

    // Write a list of all non-pec volumes = computation domain
    controlFile <<
        "   DomainCC_Ele = Region[{" << getGroupList(volumeGroupNames) << "}]; \n"
        "}\n\n";
}

std::list<int> SolverElectrostatics::meshVolumeGroupIdList(const std::list<std::string>& itemNames)
{
    std::list<int> groupList;

    for (auto item : itemNames)
    {
        // First we strip the name of the mesh
        std::string plainItemName = "*" + item.substr(meshDataName.size() + 1);  // We add *, since this is a volume group

        int groupID = (int) groupNameToIdMap[plainItemName];
        groupList.push_back(groupID);
    }

    return groupList;
}

std::list<int> SolverElectrostatics::meshSurfaceGroupIdList(const std::list<std::string>& itemNames)
{
    std::list<int> groupList;

    for (auto item : itemNames)
    {
        // First we strip the name of the mesh
        std::string plainItemName = "#" + item.substr(meshDataName.size() + 1);  // We add #, since this is a surface group

        int groupID = (int)groupNameToIdMap[plainItemName];
        groupList.push_back(groupID);
    }

    return groupList;
}

std::string SolverElectrostatics::getGroupList(const std::list<int>& list)
{
    std::string groupName;

    for (auto item : list)
    {
        if (!groupName.empty())
        {
            groupName += ",";
        }

        groupName += std::to_string(item);
    }

    return groupName;
}

std::string SolverElectrostatics::getGroupList(const std::list<std::string>& list)
{
    std::string groupName;

    for (auto item : list)
    {
        if (!groupName.empty())
        {
            groupName += ",";
        }

        groupName += item;
    }

    return groupName;
}

void SolverElectrostatics::writeFunctions(std::ofstream& controlFile, std::map<std::string, std::string>& materialNameToAliasMap)
{
    controlFile << "Function {\n";

    for (auto material : materialNameToAliasMap)
    {
        if (!isPECMaterial(material.first))
        {
            EntityPropertiesDouble* permittivity = dynamic_cast<EntityPropertiesDouble*>(materialProperties[material.first].getProperty("Permittivity (relative)"));

            if (permittivity != nullptr)
            {
                controlFile << "   epsr[" << material.second << "] = " << permittivity->getValue() << "; \n";
            }
        }
    }

    controlFile << "}\n\n";
}

void SolverElectrostatics::writeConstraints(std::ofstream& controlFile, std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    controlFile <<
        "Constraint {\n"
        "  { Name ElectricScalarPotential; Type Assign;\n"
        "    Case {\n";

    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "      { Region " << potentialName << "; Value " << potential.second << "; }\n";
    }

    controlFile <<
        "      { Region SurfInf; Value 0.0; }\n"
        "    }\n"
        "  }\n";

    controlFile <<
        "  { Name ElectricScalarPotential_d2; Type Assign;\n"
        "    Case {\n";

    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "      { Region " << potentialName << "; Value 0.0; }\n";
    }

    controlFile <<
        "      { Region SurfInf; Value 0.0; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeFunctionSpace(std::ofstream& controlFile)
{
    controlFile <<
        "eps0 = 8.854187818e-12;\n\n"
        "Group{\n"
        "  DefineGroup[Domain_Ele, DomainCC_Ele, DomainC_Ele];\n"
        "}\n\n"
        "Function{\n"
        "  DefineFunction[epsr];\n"
        "}\n\n"
        "FunctionSpace{\n"
        "  { Name Hgrad_v_Ele; Type Form0;\n"
        "    BasisFunction {\n"
        "      { Name sn; NameOfCoef vn; Function BF_Node;\n"
        "        Support DomainCC_Ele; Entity NodesOf[All]; }\n"
        "      { Name s2; NameOfCoef v2; Function BF_Node_2E;\n"
        "        Support DomainCC_Ele; Entity EdgesOf[All]; }\n"
        "    }\n"
        "    Constraint {\n"
        "      { NameOfCoef vn; EntityType NodesOf;\n"
        "        NameOfConstraint ElectricScalarPotential; }\n"
        "      { NameOfCoef v2; EntityType NodesOf;\n"
        "        NameOfConstraint ElectricScalarPotential_d2; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeJacobian(std::ofstream& controlFile)
{
    controlFile <<
        "Group{ \n"
        "  DefineGroup[DomainInf]; \n"
        "  DefineVariable[Val_Rint, Val_Rext]; \n"
        "}\n\n"
        "Jacobian{ \n"
        "  { Name Vol; \n"
        "    Case { { Region DomainInf; \n"
        "             Jacobian VolSphShell {Val_Rint, Val_Rext}; }\n"
        "           { Region All; Jacobian Vol; }\n"
        "    }\n"
        "  }\n"
        "  { Name Sur; \n"
        "    Case{ { Region All; Jacobian Sur; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeIntegration(std::ofstream& controlFile)
{
    controlFile <<
        "Integration {\n"
        "   { Name GradGrad; \n"
        "     Case{ {Type Gauss; \n"
        "            Case { { GeoElement Line;          NumberOfPoints   2; }\n"
        "                   { GeoElement Triangle;      NumberOfPoints   4; }\n"
        "                   { GeoElement Quadrangle;    NumberOfPoints   4; }\n"
        "                   { GeoElement Tetrahedron;   NumberOfPoints   4; }\n"
        "                   { GeoElement Hexahedron;    NumberOfPoints   6; }\n"
        "                   { GeoElement Prism;         NumberOfPoints   9; }\n"
        "                   { GeoElement Line2;         NumberOfPoints   3; }\n"
        "                   { GeoElement Triangle2;     NumberOfPoints   6; }\n"
        "                   { GeoElement Quadrangle2;   NumberOfPoints   7; }\n"
        "                   { GeoElement Tetrahedron2;  NumberOfPoints  15; }\n"
        "                   { GeoElement Hexahedron2;   NumberOfPoints  34; }\n"
        "                   { GeoElement Prism2;        NumberOfPoints  21; } }\n"
        "           }\n"
        "         }\n"
        "   }\n"
        "   { Name CurlCurl; \n"
        "     Case{ {Type Gauss; \n"
        "            Case { { GeoElement Triangle;     NumberOfPoints  3; }\n"
        "                   { GeoElement Quadrangle;   NumberOfPoints  4; }\n"
        "                   { GeoElement Tetrahedron;  NumberOfPoints  4; }\n"
        "                   { GeoElement Hexahedron;   NumberOfPoints  6; }\n"
        "                   { GeoElement Prism;        NumberOfPoints  9; }\n"
        "                   { GeoElement Line2;        NumberOfPoints  3; }\n"
        "                   { GeoElement Triangle2;    NumberOfPoints  6; }\n"
        "                   { GeoElement Quadrangle2;  NumberOfPoints  7; }\n"
        "                   { GeoElement Tetrahedron2; NumberOfPoints 15; }\n"
        "                   { GeoElement Hexahedron2;  NumberOfPoints 34; }\n"
        "                   { GeoElement Prism2;       NumberOfPoints 21; } }\n"
        "            }\n"
        "         }\n"
        "   }\n"
        "}\n\n";
}

void SolverElectrostatics::writeFormulation(std::ofstream& controlFile)
{
    controlFile <<
        "Formulation{\n"
        "  { Name Electrostatics_v; Type FemEquation;\n"
        "    Quantity {\n"
        "      { Name v; Type Local; NameOfSpace Hgrad_v_Ele; }\n"
        "    }\n"
        "    Equation {\n"
        "      Integral { [epsr[] * Dof{Grad v} , {Grad v}] ; In DomainCC_Ele;\n"
        "                 Jacobian Vol; Integration GradGrad; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeResolution(std::ofstream& controlFile)
{
    controlFile <<
        "Resolution{\n"
        "  { Name EleSta_v;\n"
        "    System {\n"
        "      { Name Sys_Ele; NameOfFormulation Electrostatics_v; }\n"
        "    }\n"
        "    Operation {\n"
        "      Generate[Sys_Ele]; Solve[Sys_Ele]; SaveSolution[Sys_Ele];\n"
        "    }\n"
        " }\n"
        "}\n\n";
}

void SolverElectrostatics::writePostProcessing(std::ofstream& controlFile)
{
    controlFile <<
        "PostProcessing{\n"
        "  { Name EleSta_v; NameOfFormulation Electrostatics_v;\n"
        "    Quantity {\n"
        "      { Name v;\n"
        "        Value {\n"
        "          Local { [{v}] ; In DomainCC_Ele; Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "      { Name e;\n"
        "        Value {\n"
        "          Local { [-{d v}] ; In DomainCC_Ele; Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "      { Name d;\n"
        "        Value {\n"
        "          Local { [-eps0 * epsr[] * {d v}] ; In DomainCC_Ele;\n"
        "                                             Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "    }\n"
        "  }\n"
        " }\n\n";
}

void SolverElectrostatics::writePostOperation(std::ofstream& controlFile)
{
    controlFile <<
        "PostOperation { \n"
        "  { Name Map; NameOfPostProcessing EleSta_v; \n"
        "     Operation { \n"
        "       Print[v, OnElementsOf DomainCC_Ele, Format Table, File \"potential.pos\"]; \n"
        "       Print[e, OnElementsOf DomainCC_Ele, Format Table, File \"efield.pos\"]; \n";

    for (auto item : groupNameToIdMap)
    {
        // Now we create a file with the potential on the surface of this object
        if (item.first[0] == '#')
        {
            controlFile <<
                "       Print[v, OnElementsOf Region[{" << item.second << "}], Format Table, File \"potential#" << item.second << ".pos\"]; \n";
        }
    }

    controlFile <<
        "     } \n"
        "  } \n"
        "} \n\n";
}

void SolverElectrostatics::convertPotential(const std::string& tempDirPath, Application* app, EntityBase* solverEntity, long long& globalVisualizationMeshID, long long& globalVisualizationMeshVersion)
{
    std::map<std::string, std::string> nodeToPotentialMap;
    double globalMinValue = 0.0, globalMaxValue = 0.0;

    convertScalarVolume(tempDirPath, nodeToPotentialMap, app, solverEntity, globalVisualizationMeshID, globalVisualizationMeshVersion, globalMinValue, globalMaxValue, "potential", "Potential/Volume", "V", "Electrostatic potential");
    convertSurfacePotentials(tempDirPath, nodeToPotentialMap, app, solverEntity, globalMinValue, globalMaxValue);
}




void SolverElectrostatics::convertSurfacePotentials(const std::string& tempDirPath, std::map<std::string, std::string> &nodeToPotentialMap, Application* app, EntityBase* solverEntity, double globalMinValue, double globalMaxValue)
{
    for (auto item : groupNameToIdMap)
    {
        // Now we create a file with the potential on the surface of this object
        if (item.first[0] == '#')
        {
            std::string potentialFileName = tempDirPath + "\\potential#" + std::to_string(item.second) + ".pos";
            std::ifstream potentialFile(potentialFileName);

            std::map<std::string, size_t> nodeToIndexMap;
            std::list<std::string> nodeList;
            std::list<std::string> potentialList;
            std::list<std::vector<size_t>> cellList;
            size_t cellListSize = 0;

            const int elementsPerRow = 17;

            std::vector<std::string> elements;
            elements.resize(elementsPerRow);

            size_t nodeIndex = 0;

            bool fileEndReached = false;
            while (!fileEndReached)
            {
                for (int index = 0; index < elementsPerRow; index++)
                {
                    if (!(potentialFile >> elements[index]))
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

                    size_t indexN1 = getOrAddNode(n1, "", nodeToIndexMap, nodeList, potentialList, nodeIndex, nodeToPotentialMap);
                    size_t indexN2 = getOrAddNode(n2, "", nodeToIndexMap, nodeList, potentialList, nodeIndex, nodeToPotentialMap);
                    size_t indexN3 = getOrAddNode(n3, "", nodeToIndexMap, nodeList, potentialList, nodeIndex, nodeToPotentialMap);

                    std::vector<size_t> cell{ indexN1, indexN2, indexN3 };
                    cellList.push_back(cell);

                    cellListSize += 5;
                }
            }

            potentialFile.close();

            // Now we extract the potential data for the surface
            potentialList.clear();

            for (auto node : nodeList)
            {
                potentialList.push_back(nodeToPotentialMap[node]);
            }

            // Create the surface mesh item if needed
            long long visualizationMeshID = -1;
            long long visualizationMeshVersion = -1;
            storeMesh(3, 5, nodeList, cellList, cellListSize, app, solverEntity, visualizationMeshID, visualizationMeshVersion);

            // Create the surface potential data item 
            long long scalarDataID = -1;
            long long scalarDataVersion = -1;
            storeMeshScalarData(nodeList.size(), cellList.size(), potentialList, app, solverEntity, scalarDataID, scalarDataVersion);

            // Create the potential volume item
            EntityVis2D3D* visualizationEntity = new EntityVisUnstructuredScalarSurface(app->getModelComponent()->createEntityUID(), nullptr, nullptr, nullptr);

            visualizationEntity->setResultType(EntityResultBase::UNSTRUCTURED_SCALAR);
            visualizationEntity->setName(solverEntity->getName() + "/Results/Potential/Surface/" + item.first.substr(1));
            visualizationEntity->setUnit("V");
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
            visualizationEntity->setMesh(visualizationMeshID, visualizationMeshVersion);
            visualizationEntity->setGlobalRange(globalMinValue, globalMaxValue);   // Here we need to set the global range to ensure same scaling for global potential and surface potentials

            visualizationEntity->storeToDataBase();

            app->getModelComponent()->addNewTopologyEntity(visualizationEntity->getEntityID(), visualizationEntity->getEntityStorageVersion(), false);

            delete visualizationEntity;
            visualizationEntity = nullptr;

            // Write the vtk file
            std::string vtkFileName = tempDirPath + "\\potential#" + std::to_string(item.second) + ".vtu";
            std::ofstream vtkFile(vtkFileName);

            vtkFile << "# vtk DataFile Version 2.0" << std::endl;
            vtkFile << "Electrostatic potential" << std::endl;
            vtkFile << "ASCII" << std::endl;
            vtkFile << "DATASET UNSTRUCTURED_GRID" << std::endl << std::endl;

            vtkFile << "POINTS " << nodeList.size() << " float" << std::endl;
            for (auto node : nodeList)
            {
                vtkFile << node << std::endl;
            }

            vtkFile << std::endl << "CELLS " << cellList.size() << " " << 4 * cellList.size() << std::endl;
            for (auto cell : cellList)
            {
                vtkFile << "3 " << cell[0] << " " << cell[1] << " " << cell[2] << std::endl;
            }

            vtkFile << std::endl << "CELL_TYPES " << cellList.size() << std::endl;
            for (auto cell : cellList)
            {
                vtkFile << "5" << std::endl;
            }

            vtkFile << std::endl << "POINT_DATA " << nodeList.size() << std::endl;
            vtkFile << "SCALARS scalars float 1" << std::endl;
            vtkFile << "LOOKUP_TABLE default" << std::endl;

            for (auto node : nodeList)
            {
                vtkFile << nodeToPotentialMap[node] << std::endl;
            }
        }
    }
}
