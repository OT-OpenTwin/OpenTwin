// @otlicense
// File: SceneNodeVTK.cpp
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

#include "OTViewer/Model.h"
#include "OTViewer/FrontendAPI.h"
#include "OTViewer/Node/SceneNodeVTK.h"
#include "OTViewer/Node/SceneNodeMaterial.h"

#include "OTModelEntities/Geometry.h"
#include "OTModelEntities/DataBase.h"
#include "OTDataStorage/DocumentAPI.h"

#include <iomanip>
#include <set>

#include <osg/StateSet>
#include <osg/Node>
#include <osg/BlendFunc>
#include <osg/CullFace>
#include <osg/Switch>
#include <osg/Geometry>
#include <osg/Geode>
#include <osg/PolygonOffset>
#include <osg/PolygonMode>
#include <osg/LineWidth>
#include <osg/LightModel>
#include <osg/LightSource>
#include <osg/BlendColor>
#include <osg/Depth>

#include <osg/Image>
#include <osg/Texture2D>
#include <osgDB/ReadFile>

namespace
{
	// All visible VTK plots share the status bar on the UI thread.
	std::set<const SceneNodeVTK*> pendingPlots;

}

void SceneNodeVTK::setPlotLoading(bool loading)
{
	if (loading)
	{
		if (pendingPlots.insert(this).second && pendingPlots.size() == 1)
		{
			FrontendAPI::instance()->setProgressBarVisibility("Updating plot data", true, true);
		}
	}
	else if (pendingPlots.erase(this) && pendingPlots.empty() && FrontendAPI::instance())
	{
		FrontendAPI::instance()->setProgressBarVisibility("Updating plot data", false, true);
	}
}

void SceneNodeVTK::loadOrRequestPlot()
{
	osg::Node* vtkNode = createOSGNodeFromVTK();
	if (vtkNode)
	{
		m_shapeNode->addChild(vtkNode);
		initialized = true;
		setPlotLoading(false);
	}
	else
	{
		// Missing or deleted data may require repeated requests for the same plot.
		setPlotLoading(true);
		FrontendAPI::instance()->updateVTKEntity(getModelEntityID());
	}
}

SceneNodeVTK::SceneNodeVTK() :
	initialized(false),
	dataID(0),
	dataVersion(0)
{

}


SceneNodeVTK::~SceneNodeVTK()
{
	// Remove the OSG objects 
	// This geometry node will always have a parent group or switch node

	setPlotLoading(false);
	deleteShapeNode();
}

void SceneNodeVTK::deleteShapeNode(void)
{
	// loop through all parent nodes
	if (getShapeNode() != nullptr)
	{
		unsigned int numParents = getShapeNode()->getNumParents();

		for (unsigned int i = 0; i < numParents; i++)
		{
			osg::Group *parent = getShapeNode()->getParent(i);

			// Remove the child node from the parent (the node itself will then be deleted by reference counting automatically)
			parent->removeChild(getShapeNode());
		}

		// Now the shape node is invalid, since it might have been deleted by removing it from its parent
		m_shapeNode = nullptr;
	}

	getModel()->removeColorRamp(getName());
}

void SceneNodeVTK::setTransparent(bool t)
{
	if (getShapeNode() == nullptr) return; 

	if (isTransparent() == t) return;  // No change necessary

	SceneNodeBase::setTransparent(t);

	if (isTransparent())
	{
		// Set node to transparent state
		osg::StateSet *stateset = getShapeNode()->getOrCreateStateSet();
		stateset->clear();

		osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
		blendFunc->setFunction(GL_CONSTANT_COLOR, GL_ZERO);
		stateset->setAttributeAndModes(blendFunc);

		osg::ref_ptr<osg::BlendColor> blend = new osg::BlendColor();
		blend->setConstantColor(osg::Vec4(0.25, 0.25, 0.25, 1.0));
		stateset->setAttributeAndModes(blend, osg::StateAttribute::ON);

		stateset->setRenderingHint(osg::StateSet::OPAQUE_BIN);  // We can not render the vtka images transparent, since they have their own transparency settings inside. 
															    // Thereforen, we will just dim them when they are unselected.

		getModel()->setColorRampActive(getName(), false);

		//getShapeNode()->setNodeMask(getShapeNode()->getNodeMask() & ~1);  // Reset last bit of node mask
	}
	else
	{
		// Set node to opaque state
		osg::StateSet *stateset = getShapeNode()->getOrCreateStateSet();
		stateset->clear();

		getModel()->setColorRampActive(getName(), isVisible());

		//getShapeNode()->setNodeMask(getShapeNode()->getNodeMask() | 1);  // Set last bit of node mask
	}
}

void SceneNodeVTK::setWireframe(bool w)
{
	if (getShapeNode() == nullptr) return;

	if (isWireframe() == w) return;  // No change necessary

	SceneNodeBase::setWireframe(w);

	/*
	double lineWidth = 0.0;	
	
	if (isWireframe())
	{
		// Set node to wireframe state
		// Turn off display of triangles (if the shape is not transparent)

		if (!isTransparent())
		{
			getShapeNode()->setChildValue(getTriangles(), false);
		}

		lineWidth = 2.5;
		
	}
	else
	{
		// Set node to solid state
		// Turn on display of triangles (if the shape is not hidden or transparent)

		if (isVisible() && !isTransparent())
		{
			getShapeNode()->setChildValue(getTriangles(), true);
		}

		lineWidth = 1.0;
	}

	// Find the line width attribute of the edges and set the width
	osg::StateSet *ss = getEdges()->getOrCreateStateSet();

	// find the line with attribute of the state set
	osg::LineWidth *lineWidthAttribute = dynamic_cast<osg::LineWidth*>(ss->getAttribute(osg::StateAttribute::Type::LINEWIDTH));

	if (lineWidthAttribute != nullptr)
	{
		lineWidthAttribute->setWidth(lineWidth);
	}
	*/
}

void SceneNodeVTK::setVisible(bool v)
{
	if (isVisible() == v) return;  // No change necessary

	if (v && !initialized)
	{
		loadOrRequestPlot();
	}
	else if (!v)
	{
		setPlotLoading(false);
	}

	SceneNodeBase::setVisible(v);

	if (getShapeNode() != nullptr)
	{
		if (isVisible())
		{
			getShapeNode()->setAllChildrenOn();
			getModel()->setColorRampActive(getName(), true);
		}
		else
		{
			getShapeNode()->setAllChildrenOff();
			getModel()->setColorRampActive(getName(), false);
		}
	}
}

void SceneNodeVTK::setHighlighted(bool h)
{
	if (getShapeNode() == nullptr) return;

	if (isHighlighted() == h) return;  // No change necessary

	SceneNodeBase::setHighlighted(h);
}

void SceneNodeVTK::updateVTKNode(const std::string &projName, unsigned long long visualizationDataID, unsigned long long visualizationDataVersion, const std::string& _colorRampData)
{
	dataID        = visualizationDataID;
	dataVersion   = visualizationDataVersion;
	projectName   = projName;
	colorRampData = _colorRampData;	

	// Add a switch (group) node for the shape
	if (m_shapeNode == nullptr)
	{
		// Create an new shapeNode
		m_shapeNode = new osg::Switch;

		// Now add the current nodes osg node to the parent's osg node
		getParent()->getShapeNode()->addChild(getShapeNode());

		getModel()->storeShapeNode(this);
	}
	else
	{
		// Delete the children of the shape node
		while (m_shapeNode->removeChild((unsigned int)0));
		getModel()->removeColorRamp(getName());
	}

	initialized = false;
	
	if (isVisible())
	{
		loadOrRequestPlot();
	}
}

std::string SceneNodeVTK::loadDataItem(unsigned long long entityID, unsigned long long entityVersion)
{
	auto doc = bsoncxx::builder::basic::document{};

	if (!DataBase::instance().getDocumentFromEntityIDandVersion(entityID, entityVersion, doc))
	{
		// assert(0); This can happen, if the entity is deleted
		return "";
	}

	auto doc_view = doc.view()["Found"].get_document().view();

	std::string entityType = doc_view["SchemaType"].get_utf8().value.data();

	if (entityType != "EntityBinaryData")
	{
		assert(0);
		return "";
	}

	int schemaVersion = (int)DataBase::getIntFromView(doc_view, "SchemaVersion_EntityBinaryData");
	if (schemaVersion != 1)
	{
		assert(0);
		return "";
	}

	if (doc_view.find("file") != doc_view.end())
	{
		const bsoncxx::oid fileId{ doc_view["file"].get_utf8().value.data() };
		bsoncxx::types::value id{ bsoncxx::types::b_oid{fileId} };
		DataStorageAPI::DocumentAPI document;
		std::vector<uint8_t> buffer;
		document.GetDocumentUsingGridFs(id, DataBase::instance().getCollectionName(), buffer);
		return std::string(buffer.begin(), buffer.end());
	}

	auto data = doc_view["data"].get_binary();

	std::string stringData;
	stringData.reserve(data.size);

	for (unsigned long index = 0; index < data.size; index++)
	{
		stringData.push_back(data.bytes[index]);
	}

	return stringData;
}

osg::Node *SceneNodeVTK::createOSGNodeFromVTK(void)
{
	if (dataID == 0)
	{
		return nullptr;
	}

	// Load the binary entity and create the node string
	std::list< std::pair<unsigned long long, unsigned long long>> dataList;
	dataList.push_back(std::pair<unsigned long long, unsigned long long>(dataID, dataVersion));

	DataBase::instance().prefetchDocumentsFromStorage(dataList);

	std::string dataString = loadDataItem(dataID, dataVersion);

	if (dataString.empty())
	{
		// The entity was deleted from the data base and needs to be re-generated
		return nullptr;
	}

	// Convert the node string to an osg node

	std::stringstream dataIn(dataString);

	osg::Node *node = nullptr;

	osgDB::ReaderWriter* rw2 = osgDB::Registry::instance()->getReaderWriterForExtension("osgb");
	if (rw2)
	{
		osgDB::ReaderWriter::ReadResult rr = rw2->readNode(dataIn);
		node = rr.takeNode();
	}

	getModel()->setColorRamp(getName(), colorRampData);

	// return the new osg node
	return node;
}

void SceneNodeVTK::reportTime(const std::string &message, std::time_t &timer)
{
	double seconds = difftime(time(nullptr), timer);

	std::stringstream msg;
	msg << message << ": " << std::setprecision(6) << seconds << " sec." << std::endl;

	FrontendAPI::instance()->displayText(msg.str());

	timer = time(nullptr);
}
