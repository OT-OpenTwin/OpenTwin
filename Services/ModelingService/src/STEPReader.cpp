// @otlicense
// File: STEPReader.cpp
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

#include "STEPReader.h"
#include "OTCADEntities/EntityGeometry.h"
#include "OTCADEntities/GeometryOperations.h"
#include "ShapeHealing.h"
#include "Application.h"

#include "OTCommunication/Msg.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTServiceFoundation/ModelComponent.h"
#include "OTServiceFoundation/uiComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"

#include "XSControl_WorkSession.hxx"
#include "XSControl_TransferReader.hxx"
#include "StepRepr_RepresentationItem.hxx"
#include "XCAFApp_Application.hxx"
#include "XCAFDoc_DocumentTool.hxx"
#include "XCAFDoc_ShapeTool.hxx"
#include "XCAFDoc_ColorTool.hxx"
#include "TDF_Label.hxx"
#include "TDocStd_Document.hxx"
#include "TDataStd_Name.hxx"
#include "Quantity_Color.hxx"
#include "STEPCAFControl_Reader.hxx"
#include "TopoDS_Iterator.hxx"
#include "BRepBuilderAPI_Transform.hxx"
#include "ShapeFix_Shape.hxx"
#include "ShapeFix_Wireframe.hxx"
#include "ShapeFix_FixSmallFace.hxx"
#include "TopExp_Explorer.hxx"
#include "TopoDS_Face.hxx"
#include "TopoDS_Solid.hxx"
#include "TopoDS.hxx"
#include "ShapeBuild_ReShape.hxx"
#include "BRep_Tool.hxx"
#include "BRepOffsetAPI_Sewing.hxx"
#include "BRepBuilderAPI_MakeSolid.hxx"
#include "BRepCheck_Analyzer.hxx"
#include "BRepLib.hxx"
#include "GProp_GProps.hxx"
#include "BRepGProp.hxx"
#include "BRepTools.hxx"
#include "Bnd_Box.hxx"
#include "BRepBndLib.hxx"
#include "BRepAdaptor_Surface.hxx"
#include "ShapeUpgrade_ShapeDivideArea.hxx"
#include "ShapeUpgrade_FaceDivideArea.hxx"
#include "ShapeCustom_BSplineRestriction.hxx"
#include "ShapeCustom_RestrictionParameters.hxx"
#include "ShapeCustom.hxx"

#include <iostream>
#include <filesystem>
#include <memory>

std::string STEPReader::materialsFolder;
ot::UID STEPReader::materialsFolderID = 0;
std::string STEPReader::geometryFolder;
ot::UID STEPReader::geometryFolderID = 0;

void STEPReader::importSTEPFile(const std::string &fileName, bool removeFile, const std::string &originalName)
{
	std::thread workerThread(&STEPReader::importSTEPFileWorker, this, fileName, removeFile, originalName);
	workerThread.detach();
}

void STEPReader::importSTEPFileWorker(const std::string &fileName, bool removeFile, const std::string &originalName)
{
	entityList.clear();

	// Read the STEP file
	ot::LockTypes lockFlags(ot::LockType::ModelWrite | ot::LockType::NavigationWrite | ot::LockType::ViewWrite | ot::LockType::Properties);

	application->getUiComponent()->lockUI(lockFlags);
	application->getUiComponent()->setProgressInformation("Read STEP file", false);
	application->getUiComponent()->setProgress(0);

	application->getUiComponent()->displayMessage("____________________________________________________________\n\nReading STEP file\n\n");

	ot::EntityInformation unitsInfo;
	std::unique_ptr<EntityBase> unitsEntity;
	if (ot::ModelServiceAPI::getEntityInformation("Units", unitsInfo))
	{
		unitsEntity.reset(ot::EntityAPI::readEntityFromEntityIDandVersion(unitsInfo.getEntityID(), unitsInfo.getEntityVersion()));
	}
	auto *units = dynamic_cast<EntityUnits*>(unitsEntity.get());
	const double metersPerUnit = units ? units->getScaleToSIDimension() : 0.0;
	if (metersPerUnit <= 0.0)
	{
		if (removeFile) std::remove(fileName.c_str());
		application->getUiComponent()->displayMessage("STEP import failed: Unable to determine the project length unit.\n");
		application->getUiComponent()->closeProgressInformation();
		application->getUiComponent()->unlockUI(lockFlags);
		return;
	}

	std::string rootName = determineUniqueRootName(originalName);

	// The step file import reads the entities into a flat list and assigns the entity names. The entities are not yet added to the model. All entities are EntityGeometry

	// Enable write caching to database and message queueing
	DataBase::instance().setWritingQueueEnabled(true);
	ot::ModelServiceAPI::enableMessageQueueing(true);

	std::string messages;
	readStepFile(fileName, rootName, removeFile, metersPerUnit, messages);

	// Disable write caching to database (this will also flush all pending writes)
	DataBase::instance().setWritingQueueEnabled(false);
	application->getUiComponent()->setProgress(95);

	std::list<ot::UID> topologyEntityIDList;
	std::list<ot::UID> topologyEntityVersionList;
	std::list<bool> topologyEntityForceVisible;
	std::list<ot::UID> dataEntityIDList;
	std::list<ot::UID> dataEntityVersionList;
	std::list<ot::UID> dataEntityParentList;

	for (EntityGeometry *entity : entityList)
	{
		topologyEntityIDList.push_back(entity->getEntityID());
		topologyEntityVersionList.push_back(entity->getEntityStorageVersion());
		topologyEntityForceVisible.push_back(false);

		dataEntityIDList.push_back(entity->getBrepEntity()->getEntityID());
		dataEntityVersionList.push_back(entity->getBrepEntity()->getEntityStorageVersion());
		dataEntityParentList.push_back(entity->getEntityID());

		dataEntityIDList.push_back(entity->getFacets()->getEntityID());
		dataEntityVersionList.push_back(entity->getFacets()->getEntityStorageVersion());
		dataEntityParentList.push_back(entity->getEntityID());

		delete entity;
	}

	ot::ModelServiceAPI::addEntitiesToModel(topologyEntityIDList, topologyEntityVersionList, topologyEntityForceVisible, dataEntityIDList, dataEntityVersionList, dataEntityParentList, "import STEP file" );

	messages = std::to_string(entityList.size()) + " shape(s) imported.\n\n" + messages;
	application->getUiComponent()->displayMessage(messages);

	// Disable message queueing. This will send all messages.
	ot::ModelServiceAPI::enableMessageQueueing(false);

	// Refresh the view
	application->getUiComponent()->refreshAllViews(ot::ModelServiceAPI::getCurrentVisualizationModelID());

	application->getUiComponent()->setProgress(100);
	application->getUiComponent()->closeProgressInformation();
	application->getUiComponent()->unlockUI(lockFlags);
}

void STEPReader::analyzeGeometry(EntityGeometry *entityGeom, std::string &messages)
{
	const double maxRatioForComplexSplines = 3.5;

	TopoDS_Shape shape = entityGeom->getBrep(); 

	double maxRatio = 0;

	for (TopExp_Explorer aExpFace(shape, TopAbs_FACE); aExpFace.More(); aExpFace.Next())
	{
		TopoDS_Face aFace = TopoDS::Face(aExpFace.Current());
		BRepAdaptor_Surface surface(aFace, Standard_False);

		if (surface.GetType() == GeomAbs_BSplineSurface)
		{
			double maxEdgeLength = 0.0;

			for (TopExp_Explorer aExpEdge(aFace, TopAbs_EDGE); aExpEdge.More(); aExpEdge.Next())
			{
				GProp_GProps gprops;
				BRepGProp::LinearProperties(aExpEdge.Current(), gprops);
				double edgeLength = gprops.Mass();
				if (edgeLength > maxEdgeLength) maxEdgeLength = edgeLength;
			}

			// Get bounding box of face
			Bnd_Box Box;
			BRepBndLib::Add(aFace, Box);
			double boxDiag = sqrt(Box.SquareExtent());

			// Check the ratio between the length of the longest edge and the diagonal of the bounding box (helical  faces have a large ratio here)
			double ratioLength = maxEdgeLength / boxDiag;
			maxRatio = std::max(maxRatio, ratioLength);
		}
	}

	if (maxRatio >= maxRatioForComplexSplines)
	{
		messages += "INFORMATION: " + entityGeom->getName() + " has faces with a large number of spline nodes (" + std::to_string(maxRatio) + ").\n"
			"These faces are automatically simplified by splitting them into multiple less complex faces. It might be necessary to perform a healing operation on this shape.\n\n";

		if (!simplifyComplexSplines(entityGeom, maxRatioForComplexSplines))
		{
			messages += "WARNING: The spline splitting operation has failed, no splines have been simplified.\n\n";
		}
	}
}

bool STEPReader::simplifyComplexSplines(EntityGeometry *entityGeom, double maxRatioForComplexSplines)
{
	TopoDS_Shape shape = entityGeom->getBrep();

	//		Handle_ShapeCustom_RestrictionParameters restrictPar = new ShapeCustom_RestrictionParameters;
	//		double localtol = tolerance / 10.0;
	//		TopoDS_Shape newShape = ShapeCustom::BSplineRestriction(shape, localtol, localtol, 3, 5, GeomAbs_C0, GeomAbs_C0, true, true, restrictPar);
	//		shape = newShape;

	bool shapeModified = false;

	int maxLoops = 10;

	for (int iloop = 1; iloop <= maxLoops; iloop++)
	{
		bool faceReplaced = false;

		for (TopExp_Explorer aExpFace(shape, TopAbs_FACE); aExpFace.More(); aExpFace.Next())
		{
			TopoDS_Face aFace = TopoDS::Face(aExpFace.Current());
			BRepAdaptor_Surface surface(aFace, Standard_False);

			if (surface.GetType() == GeomAbs_BSplineSurface)
			{
				double maxEdgeLength = 0.0;

				for (TopExp_Explorer aExpEdge(aFace, TopAbs_EDGE); aExpEdge.More(); aExpEdge.Next())
				{
					GProp_GProps gprops;
					BRepGProp::LinearProperties(aExpEdge.Current(), gprops);
					double edgeLength = gprops.Mass();
					if (edgeLength > maxEdgeLength) maxEdgeLength = edgeLength;
				}

				// Get bounding box of face
				Bnd_Box Box;
				BRepBndLib::Add(aFace, Box);
				double boxDiag = sqrt(Box.SquareExtent());

				// Check the ratio between the length of the longest edge and the diagonal of the bounding box (helical  faces have a large ratio here)
				double ratioLength = maxEdgeLength / boxDiag;

				if (ratioLength >= maxRatioForComplexSplines)
				{
					GProp_GProps gprops;
					BRepGProp::SurfaceProperties(aFace, gprops);
					double area = gprops.Mass();

					//Handle_ShapeCustom_RestrictionParameters restrictPar = new ShapeCustom_RestrictionParameters;
					//double localtol = 1e-3;
					//TopoDS_Shape newFace = ShapeCustom::BSplineRestriction(aFace, localtol, localtol, 3, 5, GeomAbs_C0, GeomAbs_C0, true, true, restrictPar);

					Handle_ShapeBuild_ReShape rebuild = new ShapeBuild_ReShape;
					rebuild->Apply(shape);

//					ShapeUpgrade_ShapeDivideArea divider(newFace);
					ShapeUpgrade_ShapeDivideArea divider(aFace);
					divider.MaxArea() = area / ratioLength;
					divider.Perform();
					TopoDS_Shape faceShape = divider.Result();

					rebuild->Replace(aExpFace.Current(), faceShape);
					shape = rebuild->Apply(shape);
					shapeModified = true;

					faceReplaced = true;
				}
			}
		}

		if (!faceReplaced) break;
		if (iloop == maxLoops)
		{
			// We have reached the maximum number of refinement operations, so spline replacement was not successful
			shapeModified = false; // No not change the shape
		}
	}

	if (shapeModified)
	{
		ShapeHealing healer(application);
		std::string messages;
		healer.healShape(entityGeom->getName(), shape, 1e-9, true, true, true, true, messages);

		entityGeom->setBrep(shape);
	}

	return shapeModified;
}

std::string STEPReader::getNameFromLabel(const TDF_Label &label)
{
	std::string name;

	Handle(TDataStd_Name) nameAttribute;

	if (label.FindAttribute(TDataStd_Name::GetID(), nameAttribute))
	{
		TCollection_ExtendedString extstr = nameAttribute->Get();

		char* str = new char[extstr.LengthOfCString() + 1];
		extstr.ToUTF8CString(str);
		name = str;
		delete[] str;
	}

	return name;
}

std::string STEPReader::getEntityName(const std::string &prefix, const TDF_Label &label, const TopoDS_Shape &theShape, STEPCAFControl_Reader *aReader)
{
	std::string name;

	// Try to get name from representation item first

	const Handle(XSControl_WorkSession)& theSession = aReader->Reader().WS();
	const Handle(XSControl_TransferReader)& aTransferReader = theSession->TransferReader();

	Handle(Standard_Transient) anEntity = aTransferReader->EntityFromShapeResult(theShape, 1);

	if (anEntity.IsNull()) {
		// as just mapped
		anEntity = aTransferReader->EntityFromShapeResult(theShape, -1);
	}

	if (anEntity.IsNull()) {
		// as anything
		anEntity = aTransferReader->EntityFromShapeResult(theShape, 4);
	}

	if (!anEntity.IsNull()) 
	{
		Handle(StepRepr_RepresentationItem) aReprItem = Handle(StepRepr_RepresentationItem)::DownCast(anEntity);;

		if (aReprItem.IsNull()) {
			std::cout << "Error: STEPReader::ReadAttributes():\nStepRepr_RepresentationItem Is NULL" << std::endl;
		}
		else
		{
			name = aReprItem->Name()->ToCString();
		}
	}

	if (name == "")
	{
		// If this does not work, get name from label
		name = getNameFromLabel(label);
	}

	bool addPrefix = true;

	// When importing STEP files which were generated by CST Studio Suite the last name separator is a | character. This needs to be 
	// replaced by / in order to create the entire tree structure. In this case, the name already contains the entire path
	// and therefore no prefix needs to be added
	for (int c = 0; c < name.length(); c++)
	{
		if (name[c] == '|')
		{
			name[c] = '/';
			addPrefix = false;
		}
	}

	// Finally, add the prefix if needed
	if (addPrefix && !prefix.empty())
	{
		name = prefix + name;
	}

	// Ensure a proper name in case that no name is provided
	if (name == "") name = "import";

	return name;
}

Quantity_Color STEPReader::readColor(const TDF_Label &label, const TopoDS_Shape &shape)
{
	Quantity_Color aColor;

	if (colorTool->IsSet(shape, XCAFDoc_ColorGen)) {
		colorTool->GetColor(shape, XCAFDoc_ColorGen, aColor);
	}
	else if (colorTool->IsSet(shape, XCAFDoc_ColorSurf)) {
		colorTool->GetColor(shape, XCAFDoc_ColorSurf, aColor);
	}
	else if (colorTool->IsSet(shape, XCAFDoc_ColorCurv)) {
		colorTool->GetColor(shape, XCAFDoc_ColorCurv, aColor);
	}
	else if (colorTool->IsSet(label, XCAFDoc_ColorGen)) {
		colorTool->GetColor(label, XCAFDoc_ColorGen, aColor);
	}
	else if (colorTool->IsSet(label, XCAFDoc_ColorSurf)) {
		colorTool->GetColor(label, XCAFDoc_ColorSurf, aColor);
	}
	else if (colorTool->IsSet(label, XCAFDoc_ColorCurv)) {
		colorTool->GetColor(label, XCAFDoc_ColorCurv, aColor);
	}
	else
	{
		TopoDS_Iterator it;
		for (it.Initialize(shape); it.More(); it.Next())
		{
			if (colorTool->IsSet(it.Value(), XCAFDoc_ColorGen)) {
				colorTool->GetColor(it.Value(), XCAFDoc_ColorGen, aColor);
			}
			else if (colorTool->IsSet(it.Value(), XCAFDoc_ColorSurf)) {
				colorTool->GetColor(it.Value(), XCAFDoc_ColorSurf, aColor);
			}
			else if (colorTool->IsSet(it.Value(), XCAFDoc_ColorCurv)) {
				colorTool->GetColor(it.Value(), XCAFDoc_ColorCurv, aColor);
			}
		}
	}

	return aColor;
}

void STEPReader::processNode(const TDF_Label &itemLabel, std::string prefix, STEPCAFControl_Reader *reader, TopLoc_Location aLocation, const std::string &rootName, 
							 std::map<std::string, bool> &existingEntityNames, std::string &messages, int &shapesIndex, int numberOfShapes, bool buildShapes)
{
	std::string itemName = getNameFromLabel(itemLabel);

	if (shapeTool->IsAssembly(itemLabel))
	{
		TDF_LabelSequence childLabels;
		if (shapeTool->GetComponents(itemLabel, childLabels))
		{
			prefix = prefix + itemName + "/";

			for (int i = 1; i <= childLabels.Length(); i++)
			{
				TDF_Label childLabel = childLabels.Value(i);

				processNode(childLabel, prefix, reader, aLocation, rootName, existingEntityNames, messages, shapesIndex, numberOfShapes, buildShapes);
			}
		}
	}
	else if (shapeTool->IsReference(itemLabel))
	{
		TopLoc_Location loc = shapeTool->GetLocation(itemLabel);

		aLocation = aLocation.Multiplied(loc);

		TDF_Label referredLabel;
		shapeTool->GetReferredShape(itemLabel, referredLabel);

		processNode(referredLabel, prefix, reader, aLocation, rootName, existingEntityNames, messages, shapesIndex, numberOfShapes, buildShapes);
	}
	else
	{
		TopoDS_Shape itemShape;
		if (shapeTool->GetShape(itemLabel, itemShape))
		{
			if (buildShapes)
			{
				Quantity_Color aColor = readColor(itemLabel, itemShape);
				std::string name = getEntityName(prefix, itemLabel, itemShape, reader);

				if (!aLocation.IsIdentity())
				{
					gp_Trsf myTransf = aLocation.Transformation();

					BRepBuilderAPI_Transform transform(itemShape, myTransf);
					itemShape = transform.ModifiedShape(itemShape);
				}

				int count = 1;

				// It may be that the body is a compound. In this case, we need to split the compound.
				std::list<TopoDS_Shape> shapes;
				splitCompoundShapes(itemShape, shapes);

				if (materialsFolder.empty())
				{
					// The materials folder information has not yet been retrieved. We get the information about the entity from the model
					materialsFolder = "Materials";

					std::list<std::string> entityList{ materialsFolder };
					std::list<ot::EntityInformation> entityInfo;

					ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);

					assert(entityInfo.size() == 1);
					assert(entityInfo.front().getEntityName() == materialsFolder);

					materialsFolderID = entityInfo.front().getEntityID();
				}

				if (geometryFolder.empty())
				{
					// The materials folder information has not yet been retrieved. We get the information about the entity from the model
					geometryFolder = "Geometry";

					std::list<std::string> entityList{ geometryFolder };
					std::list<ot::EntityInformation> entityInfo;

					ot::ModelServiceAPI::getEntityInformation(entityList, entityInfo);

					assert(entityInfo.size() == 1);
					assert(entityInfo.front().getEntityName() == geometryFolder);

					geometryFolderID = entityInfo.front().getEntityID();
				}

				for (auto itemShape : shapes)
				{
					// Make name unique
					std::string thisName = rootName + "/" + name;

					std::string nameBase = thisName;
					while (existingEntityNames.find(thisName) != existingEntityNames.end())
					{
						thisName = nameBase + "_" + std::to_string(count);
						count++;
					}

					BRepTools::Clean(itemShape);

					double red = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Red());
					double green = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Green());
					double blue = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Blue());

					int colorR = (int)(red * 255 + 0.5);
					int colorG = (int)(green * 255 + 0.5);
					int colorB = (int)(blue * 255 + 0.5);

					// Store entity
					ot::UID entityID = application->getModelComponent()->createEntityUID();
					ot::UID brepID = application->getModelComponent()->createEntityUID();
					ot::UID facetsID = application->getModelComponent()->createEntityUID();

					EntityGeometry *entityGeom = new EntityGeometry(entityID, nullptr, nullptr, nullptr);
					entityGeom->setName(thisName);
					entityGeom->setTreeItemEditable(true);
					entityGeom->setBrep(itemShape);
					entityGeom->registerCallbacks(
						ot::EntityCallbackBase::Callback::Properties |
						ot::EntityCallbackBase::Callback::Selection |
						ot::EntityCallbackBase::Callback::DataNotify,
						Application::instance().getServiceName()
					);

					std::map< const opencascade::handle<TopoDS_TShape>, std::string> allFaceNames;

					TopExp_Explorer exp;
					size_t count = 1;
					for (exp.Init(itemShape, TopAbs_FACE); exp.More(); exp.Next())
					{
						TopoDS_Face aFace = TopoDS::Face(exp.Current());

						allFaceNames[aFace.TShape()] = "f" + std::to_string(count);
						count++;
					}

					entityGeom->getBrepEntity()->setFaceNameMap(allFaceNames);

					entityGeom->createProperties(colorR, colorG, colorB, geometryFolder, geometryFolderID, materialsFolder, materialsFolderID);

					analyzeGeometry(entityGeom, messages);

					entityGeom->getBrepEntity()->setEntityID(brepID);
					entityGeom->getFacets()->setEntityID(facetsID);

					entityGeom->facetEntity(false);
					entityGeom->storeToDataBase();

					entityList.push_back(entityGeom);
					existingEntityNames[thisName] = true;
				}

				// Set progress
				int percent = 20 + (int)(75.0 * shapesIndex / numberOfShapes);
				application->getUiComponent()->setProgress(percent);
			}

			shapesIndex++;
		}
		else
		{
			assert(0);
		}
	}
}

void STEPReader::splitCompoundShapes(TopoDS_Shape &itemShape, std::list<TopoDS_Shape> &shapeList)
{
	TopExp_Explorer exp;
	for (exp.Init(itemShape, TopAbs_SOLID); exp.More(); exp.Next())
	{
		TopoDS_Shape currentShape = exp.Current();
		shapeList.push_back(currentShape);
	}
}

void STEPReader::readStepFile(std::string fileName, const std::string &rootName, bool removeFile, double metersPerUnit, std::string &messages)
{

	// Set up the reader and the document
	STEPCAFControl_Reader reader;
	reader.SetNameMode(true);
	reader.SetColorMode(true);

	reader.ReadFile((Standard_CString)fileName.c_str());
	application->getUiComponent()->setProgress(5);

	Handle(TDocStd_Document) doc;
	Handle(XCAFApp_Application) anApp = XCAFApp_Application::GetApplication();
	anApp->NewDocument("MDTV-XCAF", doc);
	XCAFDoc_DocumentTool::SetLengthUnit(doc, metersPerUnit);

	// Transfer file to a document
	try
	{
		if (!reader.Transfer(doc)) {
			assert(0);
		}
	}
	catch (...)
	{
	}

	application->getUiComponent()->setProgress(20);
	
	if (removeFile)
	{
		// Remove the file
		std::remove(fileName.c_str());
	}

	shapeTool = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
	colorTool = XCAFDoc_DocumentTool::ColorTool(doc->Main());

	// Get a list of assembly root labels
	TDF_LabelSequence rootLabels;
	shapeTool->GetFreeShapes(rootLabels);

	TopLoc_Location aLocation;
	aLocation.Identity();

	std::map<std::string, bool> existingEntityNames;

	// First, count the number of shapes
	int numberOfShapes = 0;

	for (int i = 1; i <= rootLabels.Length(); i++)
	{
		TDF_Label rootLabel = rootLabels.Value(i);

		processNode(rootLabel, "", &reader, aLocation, rootName, existingEntityNames, messages, numberOfShapes, 0, false);
	}

	// Now build the shapes

	int shapesIndex = 0;
	for (int i = 1; i <= rootLabels.Length(); i++)
	{
		TDF_Label rootLabel = rootLabels.Value(i);

		processNode(rootLabel, "", &reader, aLocation, rootName, existingEntityNames, messages, shapesIndex, numberOfShapes, true);
	}
}

std::string STEPReader::determineUniqueRootName(const std::string &fileName)
{
	// Get the base name for the step import folder
	std::string baseName = "Geometry/" + std::filesystem::path(fileName).stem().string();

	// First get a list of all folder items of the Geometries folder
	std::list<std::string> geometryItems = ot::ModelServiceAPI::getListOfFolderItems("Geometry");

	// Create a unique name for the new solver item
	std::string rootName = baseName;

	int count = 1;
	while (std::find(geometryItems.begin(), geometryItems.end(), rootName) != geometryItems.end())
	{
		rootName = baseName + "_" + std::to_string(count);
		count++;
	}

	return rootName;
}
