// @otlicense
// File: STEPReader.h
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

#include <string>
#include <list>
#include <map>

#include "OTCore/CoreTypes.h"

#include "XCAFDoc_ColorTool.hxx"
#include "XCAFDoc_ShapeTool.hxx"

class EntityBase;
class EntityGeometry;
class Application;

class STEPCAFControl_Reader;
class TopoDS_Shape;
class TDF_Label;
class Model;

class STEPReader
{
public:
	STEPReader(Application *_app, const std::string &_serviceName) : application(_app), serviceName(_serviceName) { };
	virtual ~STEPReader() { };

	void importSTEPFile(const std::string &fileName, bool removeFile, const std::string &originalName);

private:
	void importSTEPFileWorker(const std::string &fileName, bool removeFile, const std::string &originalName);
	void readStepFile(std::string fileName, const std::string &rootName, bool removeFile, double metersPerUnit, std::string &messages);
	std::string getNameFromLabel(const TDF_Label &label);
	std::string getEntityName(const std::string &prefix, const TDF_Label &label, const TopoDS_Shape &theShape, STEPCAFControl_Reader *aReader);
	Quantity_Color readColor(const TDF_Label &label, const TopoDS_Shape &shape);
	void processNode(const TDF_Label &itemLabel, std::string prefix, STEPCAFControl_Reader *reader, TopLoc_Location aLocation, const std::string &rootName, std::map<std::string, bool> &existingEntityNames, std::string &messages, int &shapesIndex, int numberOfShapes, bool buildShapes);
	void splitCompoundShapes(TopoDS_Shape &itemShape, std::list<TopoDS_Shape> &shapeList);
	void analyzeGeometry(EntityGeometry *entityGeom, std::string &messages);
	bool simplifyComplexSplines(EntityGeometry *entityGeom, double maxRatioForComplexSplines);
	std::string determineUniqueRootName(const std::string &fileName);

	std::list<EntityGeometry *> entityList;

	Handle(XCAFDoc_ColorTool) colorTool;
	Handle(XCAFDoc_ShapeTool) shapeTool;

	Application *application;
	std::string serviceName;
	static std::string materialsFolder;
	static ot::UID materialsFolderID;
	static std::string geometryFolder;
	static ot::UID geometryFolderID;
};

