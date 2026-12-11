// @otlicense
// File: SceneNodeGeometry.cpp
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

#include "OTViewer/GlobalFontPath.h"
#include "OTViewer/Model.h"
#include "OTViewer/ViewerSettings.h"
#include "OTViewer/TextureMapManager.h"
#include "OTViewer/Node/SceneNodeGeometry.h"
#include "OTViewer/Node/SceneNodeMaterial.h"

#include "OTModelEntities/Geometry.h"
#include "OTModelEntities/DataBase.h"

#include <osg/StateSet>
#include <osg/Node>
#include <osg/BlendFunc>
#include <osg/CullFace>
#include <osg/Switch>
#include <osg/Geometry>
#include <osg/Geode>
#include <osg/Depth>
#include <osg/PolygonOffset>
#include <osg/PolygonMode>
#include <osg/LineWidth>
#include <osg/LightModel>
#include <osg/LightSource>
#include <osgText/Text>

#include <osg/Image>
#include <osg/Texture2D>
#include <osgDB/ReadFile>
#include <osg/TextureCubeMap>
#include <osgUtil/HighlightMapGenerator>
#include <osg/TexGen>
#include <osg/TexEnvCombine>
#include <osg/MatrixTransform>
#include <osg/Group>
#include <osg/Matrixd>
#include <osg/Notify>

SceneNodeGeometry::SceneNodeGeometry() :
	m_triangles(nullptr),
	m_edges(nullptr),
	m_edgesHighlighted(nullptr),
	m_faceEdgesHighlightNode(nullptr),
	m_facesHighlightNode(nullptr),
	m_highlightNode(nullptr),
	m_surfaceColorRGB{ 0.0, 0.0, 0.0 },
	m_edgeColorRGB{ 0.0, 0.0, 0.0 },
	m_backFaceCulling(false),
	m_offsetFactor(1.0),
	m_dataEntityID(0),
	m_dataEntityVersion(0),
	m_needsInitialization(false),
	m_materialType("Rough"),
	m_textureType("None"),
	m_reflective(false),
	m_showWhenSelected(false),
	m_textureAttribute(nullptr),
	m_textureAttributeGen(nullptr),
	m_textureAttributeEnv(nullptr),
	m_cutCapGeometryTriangles(nullptr),
	m_cutCapGeometryEdges(nullptr)
{
	m_edgeTransparency = m_transparency = ViewerSettings::instance()->geometrySelectionTransparency;
	m_enableEdgesDisplay = (ViewerSettings::instance()->geometryEdgeColorMode != ViewerSettings::instance()->geometryEdgeColorMode_noColor);
}

SceneNodeGeometry::~SceneNodeGeometry()
{
	// Remove the OSG objects 
	// This geometry node will always have a parent group or switch node

	deleteShapeNode();
}

void SceneNodeGeometry::deleteShapeNode(void)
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
		//m_shapeNode		    = nullptr;  The shape node is a reference pointer belonging to this object and will be deleted when this object is deleted
		m_triangles				= nullptr;
		m_edges                 = nullptr;
		m_edgesHighlighted		= nullptr;
		m_faceEdgesHighlightNode= nullptr;
		m_facesHighlightNode    = nullptr,


		m_faceEdgesHighlight.clear();
		m_triangleToFaceId.clear();
	}
}

void SceneNodeGeometry::setTransformation(const std::vector<double>& _transformation)
{
	if (!_transformation.empty())
	{
		m_transformationMatrix.set(_transformation.data());

		// Here we need to transpose the matrix, since in OpenCascade (where the data comes from), transformation matrices are stored column wise 
		// but in OSG transformation matrices are stored row-wise
		m_transformationMatrix.transpose(m_transformationMatrix);  
	}
}

osg::Matrix SceneNodeGeometry::getParentTransformation(void) 
{ 
	// Check whether we have a SceneNodeGeometry as parent. If so, we need to combine the transforms
	SceneNodeGeometry *geometryParent = dynamic_cast<SceneNodeGeometry *>(getParent());

	if (geometryParent != nullptr)
	{
		osg::Matrix parentMatrix = geometryParent->getTransformationMatrix();

		return parentMatrix;
	}

	return osg::Matrix(); 
}

osg::Matrix SceneNodeGeometry::getTransformationMatrix(void)
{ 
	// Check whether we have a SceneNodeGeometry as parent. If so, we need to combine the transforms
	SceneNodeGeometry *geometryParent = dynamic_cast<SceneNodeGeometry *>(getParent());

	if (geometryParent != nullptr)
	{
		osg::Matrix parentMatrix = geometryParent->getTransformationMatrix();

		return m_transformationMatrix * parentMatrix;
	}

	return m_transformationMatrix;
}

void SceneNodeGeometry::setTransparent(bool t)
{
	if (getShapeNode() == nullptr) return;

	if (isTransparent() == t) return;  // No change necessary

	SceneNodeBase::setTransparent(t);

	bool visible = isVisible();
	bool transparent = isTransparent();
	bool wireframe = isWireframe();

	if (m_showWhenSelected && isSelected())
	{
		visible = true;
		transparent = false;
		wireframe = false;
	}

	updateTransparentState(visible, transparent, wireframe);
	updateWireframeState(false, wireframe, transparent);
}

void SceneNodeGeometry::updateTransparentState(bool visible, bool transparent, bool wireframe)
{
	if (transparent)
	{
		// Set node to transparent state
		osg::StateSet *stateset = getTriangles()->getOrCreateStateSet();
		stateset->clear();

		osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
		blendFunc->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		stateset->setAttributeAndModes(blendFunc);
		stateset->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

		osg::ref_ptr<osg::Depth> depth = new osg::Depth;
		depth->setWriteMask(false);
		stateset->setAttributeAndModes(depth, osg::StateAttribute::ON);
		stateset->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);

		osg::ref_ptr<osg::CullFace> cull = new osg::CullFace();
		cull->setMode(osg::CullFace::BACK);
		stateset->setAttributeAndModes(cull, osg::StateAttribute::ON);

		osg::StateSet *statesetEdge = getEdges()->getOrCreateStateSet();

		statesetEdge->setAttributeAndModes(blendFunc);
		statesetEdge->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

		osg::ref_ptr<osg::Depth> depthEdge = new osg::Depth;
		depthEdge->setWriteMask(false);
		statesetEdge->setAttributeAndModes(depthEdge, osg::StateAttribute::ON);
		statesetEdge->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);

		// Turn on triangle display (is shape is not hidden)
		if (visible)
		{
			if (!wireframe)
			{
				getShapeNode()->setChildValue(getTriangles(), true);
				getShapeNode()->setChildValue(getEdges(), m_enableEdgesDisplay);
			}
			else
			{
				getShapeNode()->setChildValue(getTriangles(), false);
				getShapeNode()->setChildValue(getEdges(), true);
			}
		}

		getShapeNode()->setNodeMask(getShapeNode()->getNodeMask() & ~1);  // Reset last bit of node mask
	}
	else
	{
		// Set node to opaque state
		osg::StateSet *stateset = getTriangles()->getOrCreateStateSet();
		stateset->clear();

		osg::ref_ptr<osg::CullFace> cull = new osg::CullFace();
		cull->setMode(osg::CullFace::BACK);
		stateset->setAttributeAndModes(cull, osg::StateAttribute::ON);
		stateset->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);

		osg::StateSet *statesetEdge = getEdges()->getOrCreateStateSet();

		osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
		statesetEdge->setAttributeAndModes(blendFunc, osg::StateAttribute::OFF);

		if (m_backFaceCulling)
		{
			statesetEdge->setRenderingHint(osg::StateSet::OPAQUE_BIN);

			osg::ref_ptr<osg::Depth> depth = new osg::Depth;
			depth->setWriteMask(true);
			statesetEdge->setAttributeAndModes(depth, osg::StateAttribute::ON);
			statesetEdge->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);
		}
		else
		{ 
			statesetEdge->setRenderBinDetails(-2, "RenderBin");
		}

		// Turn on triangle display (is shape is not hidden and we are not in wireframe state)
		getShapeNode()->setChildValue(getTriangles(), visible && !wireframe);

		// Turn on edge display (if visible)
		getShapeNode()->setChildValue(getEdges(), visible && m_enableEdgesDisplay);

		getShapeNode()->setNodeMask(getShapeNode()->getNodeMask() | 1);  // Set last bit of node mask
	}
}

void SceneNodeGeometry::setWireframe(bool w)
{
	if (isWireframe() == w) return;  // No change necessary

	SceneNodeBase::setWireframe(w);

	if (getShapeNode() != nullptr)
	{
		updateWireframeState(isVisible(), isWireframe(), isTransparent());
	}
}

void SceneNodeGeometry::updateWireframeState(bool visible, bool wireframe, bool transparent)
{
	double lineWidth = 0.0;	
	double lineWidthHighlight = 0.0;	

	if (isWireframe())
	{
		// Set node to wireframe state
		if (visible)
		{
			getShapeNode()->setChildValue(getTriangles(), false);
			getShapeNode()->setChildValue(getEdges(), true);
		}

		setEdgesColor(m_surfaceColorRGB);

		if (isTransparent())
		{
			lineWidth = 1.0;
		}
		else
		{
			lineWidth = 2.5;
		}

		lineWidthHighlight = ViewerSettings::instance()->geometryHighlightLineWidth;
	}
	else
	{
		// Set node to solid state
		if (visible)
		{
			getShapeNode()->setChildValue(getTriangles(), true);
			getShapeNode()->setChildValue(getEdges(), !isTransparent() && m_enableEdgesDisplay);
		}

		double color[] = { getActualEdgeColor(m_edgeColorRGB, 0), getActualEdgeColor(m_edgeColorRGB, 1), getActualEdgeColor(m_edgeColorRGB, 2) };
		setEdgesColor(color);

		lineWidth = 1.0;
		lineWidthHighlight = ViewerSettings::instance()->geometryHighlightLineWidth;
	}

	// Find the line width attribute of the edges and set the width
	osg::StateSet *ss = getEdges()->getOrCreateStateSet();

	// find the line with attribute of the state set
	osg::LineWidth *lineWidthAttribute = dynamic_cast<osg::LineWidth*>(ss->getAttribute(osg::StateAttribute::Type::LINEWIDTH));

	if (lineWidthAttribute != nullptr)
	{
		lineWidthAttribute->setWidth(lineWidth);
	}

	// Find the line width attribute of the edges and set the width
	osg::StateSet *ssHighlight = getEdgesHighlighted()->getOrCreateStateSet();

	// find the line with attribute of the state set
	osg::LineWidth *lineWidthAttributeHighlight = dynamic_cast<osg::LineWidth*>(ssHighlight->getAttribute(osg::StateAttribute::Type::LINEWIDTH));

	if (lineWidthAttributeHighlight != nullptr)
	{
		lineWidthAttributeHighlight->setWidth(lineWidthHighlight);
	}
}

void SceneNodeGeometry::setVisible(bool v)
{
	if (isVisible() == v) return;  // No change necessary

	if (v && m_needsInitialization)
	{
		// This item has not yet been loaded from the storage 
		initializeFromDataStorage();
	}

	SceneNodeBase::setVisible(v);

	setVisibleState(isVisible(), isTransparent(), isWireframe());
}

void SceneNodeGeometry::setVisibleState(bool visible, bool transparent, bool wireframe)
{
	if (getShapeNode() != nullptr)
	{
		if (visible)
		{
			// Set node to visible state

			if (!transparent)
			{
				getShapeNode()->setChildValue(getEdges(), m_enableEdgesDisplay || wireframe);
			}

			if (!wireframe)
			{
				getShapeNode()->setChildValue(getTriangles(), true);
			}
		}
		else
		{
			// Set node to hidden state
			getShapeNode()->setChildValue(getEdges(), false);
			getShapeNode()->setChildValue(getTriangles(), false);
		}
	}
}


void SceneNodeGeometry::setHighlighted(bool h)
{
	if (getShapeNode() == nullptr) return;

	//if (!isVisible())
	//{
	//	h = false;
	//}

	if (isHighlighted() == h) return;  // No change necessary

	getShapeNode()->setChildValue(getEdgesHighlighted(), h);
	getShapeNode()->setChildValue(getEdges(), m_enableEdgesDisplay && (!isVisible() ? false : !h));
	getFaceEdgesHighlight()->setAllChildrenOff();

	SceneNodeBase::setHighlighted(h);
}

void SceneNodeGeometry::setEdgeHighlight(const std::string &faceName, bool h, double thickness)
{
	std::list<ot::UID> faceIdList = getFaceIdFromName(faceName);

	for (auto faceId : faceIdList)
	{
		getFaceEdgesHighlight()->setChildValue(m_faceEdgesHighlight[faceId], h);
		if (h)
		{
			osg::StateSet* ss = m_faceEdgesHighlight[faceId]->getOrCreateStateSet();

			osg::LineWidth* lineWidthAttribute = dynamic_cast<osg::LineWidth*>(ss->getAttribute(osg::StateAttribute::Type::LINEWIDTH));

			if (lineWidthAttribute != nullptr)
			{
				lineWidthAttribute->setWidth(thickness);
			}
		}
	}
}

ot::SelectionHandlingResult SceneNodeGeometry::setSelected(bool selected, const ot::SelectionData& _selectionData, bool _singleSelection, const std::list<SceneNodeBase*>& _selectedNodes, ot::VisualiserInfo& _visualisersInfo)
{
	ot::SelectionHandlingResult result = SceneNodeBase::setSelected(selected, _selectionData,_singleSelection, _selectedNodes, _visualisersInfo);

	// Handle visibility state
	if (m_showWhenSelected)
	{
		if (selected)
		{
			setVisibleState(true, false, false);
			updateTransparentState(true, false, false);
		}
		else
		{
			setVisibleState(isVisible(), isTransparent(), isWireframe());
			updateTransparentState(isVisible(), isTransparent(), isWireframe());
		}
	}

	return result;
}

void SceneNodeGeometry::applyParentTransform(void)
{
	// Check whether we have a SceneNodeGeometry as parent. If so, we need to combine the transforms
	SceneNodeGeometry *geometryParent = dynamic_cast<SceneNodeGeometry *>(getParent());

	if (geometryParent != nullptr)
	{
		osg::Matrix parentMatrix = geometryParent->getTransformationMatrix();

		applyTransform(parentMatrix);
	}
}

void SceneNodeGeometry::applyTransform(osg::Matrix matrix)
{
	osg::MatrixTransform *triangles = dynamic_cast<osg::MatrixTransform *>(getTriangles());
	osg::MatrixTransform* edges = dynamic_cast<osg::MatrixTransform*>(getEdges());
	osg::MatrixTransform *edgesHighlighted = dynamic_cast<osg::MatrixTransform *>(getEdgesHighlighted());
	osg::MatrixTransform* faceEdgesHighlightNode = dynamic_cast<osg::MatrixTransform*>(getFaceEdgesHighlight());
	osg::MatrixTransform* facesHighlightNode = dynamic_cast<osg::MatrixTransform*>(getFacesHighlight());

	if (triangles != nullptr             ) triangles->setMatrix(matrix);
	if (edges != nullptr				 ) edges->setMatrix(matrix);
	if (edgesHighlighted != nullptr      ) edgesHighlighted->setMatrix(matrix);
	if (faceEdgesHighlightNode != nullptr) faceEdgesHighlightNode->setMatrix(matrix);
	if (facesHighlightNode != nullptr    ) facesHighlightNode->setMatrix(matrix);
}

void SceneNodeGeometry::initializeFromFacetData(std::vector<Geometry::Node> &nodes, std::list<Geometry::Triangle> &triangles, std::list<Geometry::Edge> &edges, std::map<ot::UID, std::string> &faceNameMap)
{
	// Add a switch (group) node for the shape
	if (m_shapeNode == nullptr)
	{
		// Create an new m_shapeNode
		m_shapeNode = new osg::Switch;

		// Now add the current nodes osg node to the parent's osg node
		getParent()->getShapeNode()->addChild(getShapeNode());

		getModel()->storeShapeNode(this);
	}
	else
	{
		// Delete the children of the shape node
		if (getTriangles() != nullptr) m_shapeNode->removeChild(getTriangles());
		if (getEdges() != nullptr) m_shapeNode->removeChild(getEdges());
		if (getEdgesHighlighted() != nullptr) m_shapeNode->removeChild(getEdgesHighlighted());
		if (getFaceEdgesHighlight() != nullptr) m_shapeNode->removeChild(getFaceEdgesHighlight());
		if (getFacesHighlight() != nullptr) m_shapeNode->removeChild(getFacesHighlight());

		m_triangleToFaceId.clear();
		m_faceEdgesHighlight.clear();
	}

	// Store the triangle / face information

	for (auto t : triangles)
	{
		m_triangleToFaceId.push_back(t.getFaceId());
	}

	setFaceIdToNameMap(faceNameMap);

	// Create the triangle node
	setOffset(m_offsetFactor);
	osg::Node* triangleNode = createOSGNodeFromTriangles(m_surfaceColorRGB, m_materialType, m_textureType, m_reflective, m_backFaceCulling, m_offsetFactor, nodes, triangles);

	// Attach the text to the triangle node
	attachText(triangleNode);

	// Create the edges node
	osg::Node *edgeNode(nullptr), *edgeHighlightedNode(nullptr);
	osg::Switch *faceEdgesHighlightNode(nullptr);

	double color[] = { getActualEdgeColor(m_edgeColorRGB, 0), getActualEdgeColor(m_edgeColorRGB, 1), getActualEdgeColor(m_edgeColorRGB, 2) };
	createOSGNodeFromEdges(color, edges, edgeNode, edgeHighlightedNode, faceEdgesHighlightNode);

	// Create a new entry in the shape map for this object

	setTriangles(triangleNode);
	setEdges(edgeNode);
	setEdgesHighlighted(edgeHighlightedNode);
	setFaceEdgesHighlighted(faceEdgesHighlightNode);
	setFacesHighlighted(new osg::Switch());

	getFacesHighlight()->setNodeMask(getFacesHighlight()->getNodeMask() & ~3); // Reset the first and second bit of the node mask to exclude the highlight geometries from picking

	// Add the triangle and edge nodes to the group node and add the group node to the root
	m_shapeNode->addChild(triangleNode);
	m_shapeNode->addChild(edgeNode);
	m_shapeNode->addChild(edgeHighlightedNode);
	m_shapeNode->addChild(faceEdgesHighlightNode);
	m_shapeNode->addChild(getFacesHighlight());

	// Apply the parent transformation (if any)
	applyParentTransform();

	// Ensure that the triangles are drawn opaquely
	setTransparent(false);

	// Turn off highlighting
	m_shapeNode->setChildValue(edgeHighlightedNode, false);
	((osg::Switch *) faceEdgesHighlightNode)->setAllChildrenOff();

	if (!isVisible())
	{
		// Set node to hidden state
		getShapeNode()->setChildValue(getEdges(), false);
		getShapeNode()->setChildValue(getTriangles(), false);
		getShapeNode()->setChildValue(getFacesHighlight(), false);
	}

	updateWireframeState(isVisible(), isWireframe(), isTransparent());

	// Initialization is completed
	m_needsInitialization = false;
}

void SceneNodeGeometry::updateSurfaceLabelScale()
{
	constexpr float baseCharacterSizePixels = 16.0f;
	if (m_surfaceLabel)
	{
		const float characterSize = baseCharacterSizePixels * static_cast<float>(ViewerSettings::instance()->surfaceLabelScale);
		// Share a small set of glyph resolutions across labels and scale settings.
		constexpr unsigned int maxGlyphResolution = 512;
		unsigned int glyphResolution = 32;
		while (glyphResolution < characterSize && glyphResolution < maxGlyphResolution)
		{
			glyphResolution *= 2;
		}
		if (glyphResolution != m_surfaceLabel->getFontWidth() || glyphResolution != m_surfaceLabel->getFontHeight())
		{
			m_surfaceLabel->setFontResolution(glyphResolution, glyphResolution);
		}
		m_surfaceLabel->setCharacterSize(characterSize);
	}
}

void SceneNodeGeometry::attachText(osg::Node* triangleNode)
{
	m_surfaceLabel = nullptr;
	if (triangleNode == nullptr || textString.empty())
	{
		return;
	}

	constexpr double epsilon = 1.0e-12;
	const double surfaceOffset = 1.0e-4;

	osg::Vec3d normal = textNormal;

	if (normal.length2() < epsilon * epsilon)
	{
		assert(0); // normal is zero
		return;
	}

	normal.normalize();

	// Project the requested text direction onto the text plane.
	osg::Vec3d directionU =
		textDirU - normal * (textDirU * normal);

	if (directionU.length2() < epsilon * epsilon)
	{
		assert(0); // u direction and normal are parallel
		return;
	}

	directionU.normalize();

	// Complete the right-handed orthonormal coordinate system.
	osg::Vec3d directionV = normal ^ directionU;
	directionV.normalize();

	// Local text coordinate system:
	//
	// X axis -> directionU
	// Y axis -> directionV
	// Z axis -> normal
	//
	// OSG uses row-vector multiplication for transformations,
	// therefore the basis vectors are stored in the matrix rows.
		
	osg::Matrixd rotationMatrix(
		directionU.x(), directionU.y(), directionU.z(), 0.0,
		directionV.x(), directionV.y(), directionV.z(), 0.0,
		normal.x(), normal.y(), normal.z(), 0.0,
		0.0, 0.0, 0.0, 1.0);

	osg::ref_ptr<osgText::Text> text = new osgText::Text;

	static const osg::ref_ptr<osgText::Font> surfaceLabelFont = osgText::readRefFontFile(GlobalFontPath::instance());
	text->setFont(surfaceLabelFont.get());
	text->setText(textString);
	text->setCharacterSizeMode(osgText::TextBase::SCREEN_COORDS);
	m_surfaceLabel = text;
	updateSurfaceLabelScale();
	text->setAlignment(osgText::TextBase::CENTER_CENTER);
	text->setColor(osg::Vec4(0.0f, 0.0f, 0.0f, 1.0f));

	text->setAxisAlignment(
		osgText::TextBase::USER_DEFINED_ROTATION);

	text->setRotation(rotationMatrix.getRotate());

	const osg::Vec3d shiftedPosition =
		textPosition + normal * surfaceOffset;

	text->setPosition(
		osg::Vec3(
			static_cast<float>(shiftedPosition.x()),
			static_cast<float>(shiftedPosition.y()),
			static_cast<float>(shiftedPosition.z())));

	// Keep the text independent of the lighting and culling state
	// used by the triangle geometry.
	osg::StateSet* stateSet = text->getOrCreateStateSet();

	stateSet->setMode(
		GL_LIGHTING,
		osg::StateAttribute::OFF |
		osg::StateAttribute::PROTECTED);

	stateSet->setMode(
		GL_CULL_FACE,
		osg::StateAttribute::OFF |
		osg::StateAttribute::PROTECTED);

	// osgText::Text is a Drawable. It can be attached directly to
	// a Geode. For a Group, a separate Geode is created.

	if (osg::Geode* geode = triangleNode->asGeode())
	{
		geode->addDrawable(text.get());
	}
	else if (osg::Group* group = triangleNode->asGroup())
	{
		osg::ref_ptr<osg::Geode> textGeode = new osg::Geode;
		textGeode->setName("TriangleText");
		textGeode->addDrawable(text.get());

		group->addChild(textGeode.get());
	}
	else
	{
		assert(0);
	}
}

osg::Node * SceneNodeGeometry::createOSGNodeFromTriangles(double colorRGB[3], const std::string &materialType, const std::string &textureType, bool reflective, bool backFaceCulling, double offsetFactor, std::vector<Geometry::Node> &nodes, std::list<Geometry::Triangle> &triangles)
{
	osg::ref_ptr<osg::Material> material = new osg::Material;

	SceneNodeMaterial sceneNodeMaterial;
	auto materialSet = sceneNodeMaterial.setMaterial(material, materialType, colorRGB[0], colorRGB[1], colorRGB[2], 1.0-m_transparency);

	bool applyTexture = (textureType != "None");

	// Allocate and dimensions arrays for nodes and normals (each triangle has three nodes - the nodes are not shared between adjacent triangles)
	unsigned long long nTriangles = triangles.size();
	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(nTriangles * 3);
	osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array(nTriangles * 3);
	osg::ref_ptr<osg::Vec2Array> textures = new osg::Vec2Array(nTriangles * 3);

	// Now store the triangle vertices in the nodes and normals array

	unsigned long long nVertex = 0;
	unsigned long long nNormal = 0;
	unsigned long long nTexture = 0;

	for (auto triangle : triangles)
	{
		unsigned long long n1 = triangle.getNode(0);
		unsigned long long n2 = triangle.getNode(1);
		unsigned long long n3 = triangle.getNode(2);

		vertices->at(nVertex).set(nodes[n1].getCoord(0), nodes[n1].getCoord(1), nodes[n1].getCoord(2));
		vertices->at(nVertex + 1).set(nodes[n2].getCoord(0), nodes[n2].getCoord(1), nodes[n2].getCoord(2));
		vertices->at(nVertex + 2).set(nodes[n3].getCoord(0), nodes[n3].getCoord(1), nodes[n3].getCoord(2));

		nVertex += 3;

		normals->at(nNormal).set(nodes[n1].getNormal(0), nodes[n1].getNormal(1), nodes[n1].getNormal(2));
		normals->at(nNormal + 1).set(nodes[n2].getNormal(0), nodes[n2].getNormal(1), nodes[n2].getNormal(2));
		normals->at(nNormal + 2).set(nodes[n3].getNormal(0), nodes[n3].getNormal(1), nodes[n3].getNormal(2));

		nNormal += 3;

		textures->at(nTexture).set(nodes[n1].getUVpar(0), nodes[n1].getUVpar(1));
		textures->at(nTexture + 1).set(nodes[n2].getUVpar(0), nodes[n2].getUVpar(1));
		textures->at(nTexture + 2).set(nodes[n3].getUVpar(0), nodes[n3].getUVpar(1));

		nTexture += 3;
	}

	// Store the color in a color array (the color will be shared among all nodes, so only one entry is needed)
	osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array;
	colors->push_back(osg::Vec4(colorRGB[0], colorRGB[1], colorRGB[2], 1.0-m_transparency));

	// Create the geometry object to store the data
	osg::ref_ptr<osg::Geometry> newGeometry = new osg::Geometry;

	if (!ViewerSettings::instance()->useDisplayLists)
	{
		newGeometry->setUseDisplayList(false);
		newGeometry->setUseVertexBufferObjects(ViewerSettings::instance()->useVertexBufferObjects);
	}

	if (!backFaceCulling)
	{
		newGeometry->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::OFF | osg::StateAttribute::OVERRIDE);
	}
	else
	{
		newGeometry->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::ON);
	}

	osg::LightModel *p = new osg::LightModel;
	p->setTwoSided(true);
	newGeometry->getOrCreateStateSet()->setAttributeAndModes(p);
	newGeometry->getOrCreateStateSet()->setAttributeAndModes(new osg::PolygonMode(osg::PolygonMode::FRONT_AND_BACK, osg::PolygonMode::FILL));

	newGeometry->getOrCreateStateSet()->setAttributeAndModes(new osg::PolygonOffset(2.0f * offsetFactor, 2.0f * offsetFactor));

	newGeometry->setVertexArray(vertices);
	newGeometry->setTexCoordArray(0, textures);

	newGeometry->setNormalArray(normals);
	newGeometry->setNormalBinding(osg::Geometry::BIND_PER_VERTEX);

	newGeometry->setColorArray(colors);
	newGeometry->setColorBinding(osg::Geometry::BIND_OVERALL);

	newGeometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, nTriangles * 3));

	newGeometry->getOrCreateStateSet()->setAttribute(material);

	// Now create the geometry node and assign the drawable
	osg::Geode *triangleNode = new osg::Geode;

	if (applyTexture) 
	{
		assignTexture(newGeometry, textureType, reflective, colorRGB[0], colorRGB[1], colorRGB[2]);
	}

	delete materialSet;
	materialSet = nullptr;

	triangleNode->addDrawable(newGeometry);

	osg::MatrixTransform *transformNode = new osg::MatrixTransform;
	transformNode->addChild(triangleNode);

	return transformNode;
}

void SceneNodeGeometry::createOSGNodeFromEdges(double colorRGB[3], std::list<Geometry::Edge> &edges, osg::Node *&edgesNode, osg::Node *&edgesHighlightedNode, osg::Switch *&faceEdgesHighlightNode)
{
	// Allocate and dimensions the array for nodes (each edge has two nodes - the nodes are not shared between adjacent edges)

	// Count the number of simple edge segments
	unsigned long long nEdges = 0;

	std::map<unsigned long long, std::list<Geometry::Edge *>> faceIdToEdgesList;

	m_edgeStartIndex.clear();
	m_edgeFaceId.clear();

	m_edgeStartIndex.reserve(edges.size());
	m_edgeFaceId.reserve(edges.size());

	for (auto &edge : edges)
	{
		m_edgeStartIndex.push_back(nEdges);
		m_edgeFaceId.push_back(edge.getFaceId());

		nEdges += edge.getNpoints() - 1;
		faceIdToEdgesList[edge.getFaceId()].push_back(&edge);
	}

	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(nEdges * 2);

	// Now store the edge vertices in the array
	unsigned long long nVertex = 0;
	for (auto edge : edges)
	{
		for (int i = 0; i < edge.getNpoints() - 1; i++)
		{
			Geometry::Point p1 = edge.getPoint(i);
			Geometry::Point p2 = edge.getPoint(i + 1);

			vertices->at(nVertex).set(p1.getX(), p1.getY(), p1.getZ());
			vertices->at(nVertex + 1).set(p2.getX(), p2.getY(), p2.getZ());

			nVertex += 2;
		}
	}

	// Now build the osg nodes for the edge and the selected edge
	edgesNode = buildEdgesOSGNode(nEdges, vertices, colorRGB[0], colorRGB[1], colorRGB[2], 1.0- m_edgeTransparency, true, 1.0);
	edgesHighlightedNode = buildEdgesOSGNode(nEdges, vertices, 
											 ViewerSettings::instance()->geometryHighlightColor.r() / 255.0, 
											 ViewerSettings::instance()->geometryHighlightColor.g() / 255.0,
											 ViewerSettings::instance()->geometryHighlightColor.b() / 255.0, 
											 1.0, true, ViewerSettings::instance()->geometryHighlightLineWidth);

	if (!m_backFaceCulling)
	{
		osg::StateSet *ss = edgesNode->getOrCreateStateSet();
		ss->setRenderBinDetails(-2, "RenderBin");
	}
	
	// In the next step, we build a edge highlight node for each face
	faceEdgesHighlightNode = new osg::Switch;

	for (auto faceEdges : faceIdToEdgesList)
	{
		unsigned long long nEdges = 0;

		for (auto edge : faceEdges.second)
		{
			nEdges += edge->getNpoints() - 1;
		}

		osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(nEdges * 2);

		// Now store the edge vertices in the array
		unsigned long long nVertex = 0;
		for (auto edge : faceEdges.second)
		{
			for (int i = 0; i < edge->getNpoints() - 1; i++)
			{
				Geometry::Point p1 = edge->getPoint(i);
				Geometry::Point p2 = edge->getPoint(i + 1);

				vertices->at(nVertex).set(p1.getX(), p1.getY(), p1.getZ());
				vertices->at(nVertex + 1).set(p2.getX(), p2.getY(), p2.getZ());

				nVertex += 2;
			}
		}

		osg::Node *faceEdgesNode = buildEdgesOSGNode(nEdges, vertices, 
													 ViewerSettings::instance()->geometryHighlightColor.r() / 255.0,
													 ViewerSettings::instance()->geometryHighlightColor.g() / 255.0,
													 ViewerSettings::instance()->geometryHighlightColor.b() / 255.0, 
													 1.0, false, ViewerSettings::instance()->geometryHighlightLineWidth);

		m_faceEdgesHighlight[faceEdges.first] = faceEdgesNode;
		faceEdgesHighlightNode->addChild(faceEdgesNode);
	}
}

std::string SceneNodeGeometry::getEdgeNameFromFaceIds(unsigned long long faceId1, unsigned long long faceId2)
{
	std::string face1 = getFaceNameFromId(faceId1);
	std::string face2 = getFaceNameFromId(faceId2);

	if (face1.empty() || face2.empty()) return "";

	if (face1 == face2) return "";

	if (face1 <= face2)
	{ 
		return face1 + ";" + face2;
	}
	else
	{
		return face2 + ";" + face1;
	}
}

ot::UID SceneNodeGeometry::getFaceIdFromEdgePrimitiveIndex(unsigned long long hitIndex)
{
	// First, we need to determine the correponding edge. Lets find the closes start index lower than the hitIndex
	if (m_edgeStartIndex.size() == 0) return -1;

	unsigned long long start = 0;
	unsigned long long end = m_edgeStartIndex.size()-1;

	long long center = -1;

	while (1)
	{
		center = (start + end) / 2;

		if (m_edgeStartIndex[start] == hitIndex)
		{
			center = start;
			break;
		}
		else if (m_edgeStartIndex[end] == hitIndex)
		{
			center = end;
			break;
		}
		else if (m_edgeStartIndex[center] < hitIndex)
		{
			start = center;
		}
		else if (m_edgeStartIndex[center] > hitIndex)
		{
			end = center;
		}
		else
		{
			// The center index is the hitIndex -> we found the corresponding edge
			break;
		}

		if (end - start == 1 && m_edgeStartIndex[start] <= hitIndex && m_edgeStartIndex[end] > hitIndex)
		{
			center = start;
			break;
		}

		if (end - start == 1 && m_edgeStartIndex[end] <= hitIndex)
		{
			center = end;
			break;
		}

		if (end == start)
		{
			// The range is empty, but we did not find the hit index
			center = -1;
			break;
		}
	}

	if (center >= 0 && center < m_edgeStartIndex.size())
	{
		// Now we have the edge index -> get the correponding faceId
		ot::UID faceId = m_edgeFaceId[center];

		return faceId;
	}
	else
	{
		assert(0);
	}

	return -1;
}


osg::Node *SceneNodeGeometry::buildEdgesOSGNode(unsigned long long nEdges, osg::ref_ptr <osg::Vec3Array> &vertices, double r, double g, double b, double transp, bool depthTest, double width)
{
	osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array;
	colors->push_back(osg::Vec4(r, g, b, transp));

	// Create the geometry object to store the data
	osg::ref_ptr<osg::Geometry> newGeometry = new osg::Geometry;

	if (!ViewerSettings::instance()->useDisplayLists)
	{
		newGeometry->setUseDisplayList(false);
		newGeometry->setUseVertexBufferObjects(ViewerSettings::instance()->useVertexBufferObjects);
	}

	newGeometry->setVertexArray(vertices);

	newGeometry->setColorArray(colors);
	newGeometry->setColorBinding(osg::Geometry::BIND_OVERALL);

	newGeometry->addPrimitiveSet(new osg::DrawArrays(osg::PrimitiveSet::LINES, 0, nEdges * 2));

//	if (depthTest) {
//		osg::ref_ptr<osg::Material> matEdges = new osg::Material;
//		this->setMaterialProperties(matEdges, r, g, b);
//		newGeometry->getOrCreateStateSet()->setAttribute(matEdges);
//	}

	// Now create the geometry node and assign the drawable
	osg::Geode *edgesNode = new osg::Geode;
	edgesNode->addDrawable(newGeometry);

	// Set the display attributes for the edges geometry

	osg::MatrixTransform *transformNode = new osg::MatrixTransform;
	transformNode->addChild(edgesNode);

	osg::StateSet *ss = transformNode->getOrCreateStateSet();

	//osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
	//blendFunc->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	//ss->setAttributeAndModes(blendFunc);

	ss->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
	ss->setMode(GL_BLEND, osg::StateAttribute::OFF);
	ss->setAttributeAndModes(new osg::PolygonMode(osg::PolygonMode::FRONT_AND_BACK, osg::PolygonMode::LINE));
	ss->setMode(GL_LINE_SMOOTH, osg::StateAttribute::ON);
	ss->setAttribute(new osg::LineWidth(width), osg::StateAttribute::ON);

	if (!depthTest)
	{
		ss->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

		osg::ref_ptr<osg::Depth> depth = new osg::Depth;
		depth->setWriteMask(false);
		ss->setAttributeAndModes(depth, osg::StateAttribute::ON);
		ss->setMode(GL_DEPTH_TEST, osg::StateAttribute::OFF);
	}

	return transformNode;
}

void SceneNodeGeometry::setEdgeHighlightNode(unsigned long long faceId1, unsigned long long faceId2)
{
	osg::Node* highlightNode = getEdgeHighlightNode(faceId1, faceId2, ViewerSettings::instance()->geometryHighlightLineWidth);
	setHighlightNode(highlightNode);
}

osg::Node* SceneNodeGeometry::getEdgeHighlightNode(unsigned long long faceId1, unsigned long long faceId2, double lineWidth)
{
	if (m_edges == nullptr) return nullptr;

	// First, we get the geometry drawable of the edges
	osg::MatrixTransform* transformNode = dynamic_cast<osg::MatrixTransform*>(m_edges);
	if (transformNode == nullptr) return nullptr;

	osg::ref_ptr<osg::Geode> edgesNode = dynamic_cast<osg::Geode*>(transformNode->getChild(0));
	if (!edgesNode.valid()) return nullptr;

	osg::ref_ptr<osg::Geometry> geometry = dynamic_cast<osg::Geometry*>(edgesNode->getDrawable(0));
	if (!geometry.valid()) return nullptr;

	// Now we get the vertices from this drawable which belong to the two faces
	osg::ref_ptr <osg::Vec3Array> vertices = dynamic_cast<osg::Vec3Array*>(geometry->getVertexArray());
	if (!vertices.valid()) return nullptr;

	unsigned int numberVertices = vertices->getNumElements();
	unsigned int numberEdges = numberVertices / 2;

	unsigned long long edgeIndex = 0;
	unsigned long long edgeCount = 0;

	std::list<osg::Vec3> faceEdges1, faceEdges2;

	for (unsigned int i = 0; i < vertices->size()-1; i+=2)
	{
		if (edgeIndex + 1 < m_edgeStartIndex.size())
		{
			if (m_edgeStartIndex[edgeIndex + 1] == edgeCount)
			{
				edgeIndex++;
			}
		}
		edgeCount++;

		osg::Vec3& v1 = (*vertices)[i];
		osg::Vec3& v2 = (*vertices)[i+1];

		if (m_edgeFaceId[edgeIndex] == faceId1)
		{
			faceEdges1.push_back(v1);
			faceEdges1.push_back(v2);
		}
		else if (m_edgeFaceId[edgeIndex] == faceId2)
		{
			faceEdges2.push_back(v1);
			faceEdges2.push_back(v2);
		}
	}

	std::vector<osg::Vec3> edgeVector1{ std::begin(faceEdges1), std::end(faceEdges1) };
	std::vector<osg::Vec3> edgeVector2{ std::begin(faceEdges2), std::end(faceEdges2) };

	// Now we loop through all edges of the first face and check whether it is contained in the second face as well

	std::list<osg::Vec3> commonEdges;

	for (unsigned int i = 0; i < edgeVector1.size() / 2; i++)
	{
		osg::Vec3& v1 = edgeVector1[2*i];
		osg::Vec3& v2 = edgeVector1[2*i + 1];

		bool found = false;

		for (unsigned int j = 0; j < edgeVector2.size() / 2; j++)
		{
			osg::Vec3& w1 = edgeVector2[2 * j];
			osg::Vec3& w2 = edgeVector2[2 * j + 1];

			if (v1 == w1 && v2 == w2)
			{
				found = true;
				break;
			}
		}

		if (found)
		{
			commonEdges.push_back(v1);
			commonEdges.push_back(v2);
		}
	}

	if (commonEdges.empty()) return nullptr;

	// Now we create an edge
	unsigned long long nEdges = commonEdges.size() / 2;

	osg::ref_ptr<osg::Vec3Array> points = new osg::Vec3Array(nEdges * 2);

	// Now store the edge vertices in the array

	unsigned long long nVertex = 0;

	for (auto point : commonEdges)
	{
		points->at(nVertex).set(point.x(), point.y(), point.z());
		nVertex += 1;
	}

	osg::Node* edgeNode = buildEdgesOSGNode(nEdges, points,
											ViewerSettings::instance()->geometryHighlightColor.r() / 255.0,
											ViewerSettings::instance()->geometryHighlightColor.g() / 255.0,
											ViewerSettings::instance()->geometryHighlightColor.b() / 255.0, 
											1.0, false, lineWidth);

	if (edgeNode != nullptr)
	{
		edgeNode->setNodeMask(getShapeNode()->getNodeMask() & ~1);  // Reset last bit of node mask
	}

	return edgeNode;
}

void SceneNodeGeometry::setCutCapGeometryTriangles(osg::ref_ptr<osg::Geometry>& geometry)
{
	deleteCutCapGeometryTriangles();

	osg::Transform* triangleTransform = dynamic_cast<osg::Transform*>(getTriangles());
	assert(triangleTransform != nullptr);

	assert(triangleTransform->getNumChildren() == 1);
	osg::Geode* triangleNode = dynamic_cast<osg::Geode*>(triangleTransform->getChild(0));
	assert(triangleNode != nullptr);

	if (triangleNode != nullptr)
	{
		triangleNode->addDrawable(geometry);
		m_cutCapGeometryTriangles = geometry;
	}
}

void SceneNodeGeometry::deleteCutCapGeometryTriangles()
{
	if (m_cutCapGeometryTriangles == nullptr) return;

	// First, update the color of the triangles
	osg::Transform* triangleTransform = dynamic_cast<osg::Transform*>(getTriangles());
	assert(triangleTransform != nullptr);

	assert(triangleTransform->getNumChildren() == 1);
	osg::Geode* triangleNode = dynamic_cast<osg::Geode*>(triangleTransform->getChild(0));
	assert(triangleNode != nullptr);

	if (triangleNode != nullptr)
	{
		triangleNode->removeDrawable(m_cutCapGeometryTriangles);
	}
}

void SceneNodeGeometry::setCutCapGeometryEdges(osg::ref_ptr<osg::Geometry>& geometry)
{
	deleteCutCapGeometryEdges();

	osg::Transform* triangleTransform = dynamic_cast<osg::Transform*>(getTriangles());
	assert(triangleTransform != nullptr);

	assert(triangleTransform->getNumChildren() == 1);
	osg::Geode* triangleNode = dynamic_cast<osg::Geode*>(triangleTransform->getChild(0));
	assert(triangleNode != nullptr);

	if (triangleNode != nullptr)
	{
		triangleNode->addDrawable(geometry);
		m_cutCapGeometryEdges = geometry;
	}
}

void SceneNodeGeometry::deleteCutCapGeometryEdges()
{
	if (m_cutCapGeometryEdges == nullptr) return;

	// First, update the color of the triangles
	osg::Transform* triangleTransform = dynamic_cast<osg::Transform*>(getTriangles());
	assert(triangleTransform != nullptr);

	assert(triangleTransform->getNumChildren() == 1);
	osg::Geode* triangleNode = dynamic_cast<osg::Geode*>(triangleTransform->getChild(0));
	assert(triangleNode != nullptr);

	if (triangleNode != nullptr)
	{
		triangleNode->removeDrawable(m_cutCapGeometryEdges);
	}
}

void SceneNodeGeometry::updateObjectColor(double surfaceColorRGB[3], const double edgeColorRGB[3], const std::string &materialType, const std::string &textureType, bool reflective)
{
	// First, update the color of the triangles
	osg::Transform *triangleTransform = dynamic_cast<osg::Transform *>(getTriangles());
	assert(triangleTransform != nullptr);

	assert(triangleTransform->getNumChildren() == 1);
	osg::Geode *triangleNode = dynamic_cast<osg::Geode *>(triangleTransform->getChild(0));
	assert(triangleNode != nullptr);

	if (triangleNode != nullptr)
	{
		for (int i = 0; i < triangleNode->getNumDrawables(); i++)
		{
			osg::Geometry *geometry = dynamic_cast<osg::Geometry *>(triangleNode->getDrawable(i));

			if (geometry != nullptr)
			{
				osg::ref_ptr<osg::Material> material = new osg::Material;

				SceneNodeMaterial sceneNodeMaterial;
				sceneNodeMaterial.setMaterial(material, materialType, surfaceColorRGB[0], surfaceColorRGB[1], surfaceColorRGB[2], 1.0-m_transparency);

				geometry->getOrCreateStateSet()->setAttribute(material);

				if (m_textureAttribute != nullptr) geometry->getOrCreateStateSet()->removeTextureAttribute(0, m_textureAttribute);
				if (m_textureAttributeGen != nullptr) geometry->getOrCreateStateSet()->removeTextureAttribute(0, m_textureAttributeGen);
				if (m_textureAttributeEnv != nullptr) geometry->getOrCreateStateSet()->removeTextureAttribute(0, m_textureAttributeEnv);

				m_textureAttribute = nullptr;
				m_textureAttributeGen = nullptr;
				m_textureAttributeEnv = nullptr;

				if (textureType != "None")
				{
					assignTexture(geometry, textureType, reflective, surfaceColorRGB[0], surfaceColorRGB[1], surfaceColorRGB[2]);
				}

				geometry->dirtyGLObjects();
			}
		}
	}

	// Now update the edges color
	double color[] = { getActualEdgeColor(edgeColorRGB, 0), getActualEdgeColor(edgeColorRGB, 1), getActualEdgeColor(edgeColorRGB, 2) };
	setEdgesColor(color);
}

double SceneNodeGeometry::getActualEdgeColor(const double colorRGB[], int index)
{
	if (ViewerSettings::instance()->geometryEdgeColorMode == ViewerSettings::instance()->geometryEdgeColorMode_custom)
	{
		double color[] = { ViewerSettings::instance()->geometryEdgeColor.r() / 255.0, 
						   ViewerSettings::instance()->geometryEdgeColor.g() / 255.0, 
						   ViewerSettings::instance()->geometryEdgeColor.b() / 255.0};
		return color[index];
	}
	else
	{
		return colorRGB[index];
	}
}

void SceneNodeGeometry::updateObjectFacetsFromDataBase(ot::UID _dataEntityID, ot::UID _dataEntityVersion)
{
	deleteShapeNode();

	setStorage(m_projectName, _dataEntityID, _dataEntityVersion);

	if (!isVisible())
	{
		setNeedsInitialization();
	}
	else
	{
		initializeFromDataStorage();
	}
}

void SceneNodeGeometry::initializeFromDataStorage(void)
{
	// Here we need to read the facets from the data base entry first

	std::vector<Geometry::Node> nodes;
	std::list<Geometry::Triangle> triangles;
	std::list<Geometry::Edge> edges;
	std::map<ot::UID, std::string> faceNameMap;
	std::string errors;

	auto doc = bsoncxx::builder::basic::document{};

	if (!DataBase::instance().getDocumentFromEntityIDandVersion(m_dataEntityID, m_dataEntityVersion, doc))
	{
		assert(0);
		return;
	}

	auto doc_view = doc.view()["Found"].get_document().view();

	std::string entityType = doc_view["SchemaType"].get_utf8().value.data();

	if (entityType != "EntityFacetData")
	{
		assert(0);
		return;
	}

	int schemaVersion = (int)DataBase::getIntFromView(doc_view, "SchemaVersion_EntityFacetData");
	if (schemaVersion != 1)
	{
		assert(0);
		return;
	}

	bsoncxx::document::view nodesObj = doc_view["Nodes"].get_document().view();
	bsoncxx::document::view  trianglesObj = doc_view["Triangles"].get_document().view();
	bsoncxx::document::view  edgesObj = doc_view["Edges"].get_document().view();

	errors = doc_view["Errors"].get_utf8().value.data();

	DataBase::readBSON(nodesObj, nodes);
	DataBase::readBSON(trianglesObj, triangles);
	DataBase::readBSON(edgesObj, edges);

	faceNameMap.clear();
	try
	{
		bsoncxx::document::view  faceNamesObj = doc_view["FaceNames"].get_document().view();
		Geometry::readBSON(faceNamesObj, faceNameMap);
	}
	catch (std::exception)
	{

	}

	initializeFromFacetData(nodes, triangles, edges, faceNameMap);
}

void SceneNodeGeometry::setMaterialProperties(osg::ref_ptr<osg::Material>& mat, double r, double g, double b) 
{
	mat->setAmbient(osg::Material::FRONT_AND_BACK,
		osg::Vec4(r, g, b, 1.f));
	mat->setDiffuse(osg::Material::FRONT_AND_BACK,
		osg::Vec4(r, g, b, 1.f));
	mat->setSpecular(osg::Material::FRONT_AND_BACK,
		osg::Vec4(r, g, b, 1.f));
	mat->setShininess(osg::Material::FRONT_AND_BACK, 100.f);
	mat->setAlpha(osg::Material::FRONT_AND_BACK, 0.1);

	mat->setColorMode(osg::Material::OFF);
}

void SceneNodeGeometry::assignTexture(osg::Geometry *geometry, const std::string &textureType, bool reflective, double r, double g, double b)
{
	osg::ref_ptr<osg::Texture2D> texture2D = TextureMapManager::getTexture(textureType);

	if (texture2D != nullptr)
	{
		if (reflective)
		{
			geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture2D, osg::StateAttribute::ON);
			m_textureAttribute = texture2D;

			//Set automatically generated coordinates
			osg::ref_ptr<osg::TexGen> texgen = new osg::TexGen;
			texgen->setMode(osg::TexGen::SPHERE_MAP);
			m_textureAttributeGen = texgen;

			//Set the arts and science environment, the mode is BLEND
			osg::ref_ptr<osg::TexEnv> texenv = new osg::TexEnv;
			texenv->setMode(osg::TexEnv::BLEND);
			//Set the color of BLEND operation
			texenv->setColor(osg::Vec4((float) r, (float) g, (float) b, 0.0f));
			m_textureAttributeEnv = texenv;

			geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texgen, osg::StateAttribute::ON);

			geometry->getOrCreateStateSet()->setTextureAttribute(0, texenv);
		}
		else
		{
			texture2D->setDataVariance(osg::Object::DYNAMIC);

			texture2D->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
			texture2D->setWrap(osg::Texture::WRAP_R, osg::Texture::REPEAT);

			texture2D->setFilter(osg::Texture2D::MIN_FILTER, osg::Texture2D::LINEAR);
			texture2D->setFilter(osg::Texture2D::MAG_FILTER, osg::Texture2D::LINEAR);

			geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture2D, osg::StateAttribute::ON);
			m_textureAttribute = texture2D;
		}
	}
	else
	{
		assert(0); // Texture missing
	}
}

void SceneNodeGeometry::setFaceIdToNameMap(std::map<ot::UID, std::string> &map)
{
	m_faceIdToNameMap = map;

	for (auto face : map)
	{
		m_faceNameToIdMap[face.second].push_back(face.first);
	}
}

std::string SceneNodeGeometry::getFaceNameFromId(unsigned long long faceId)
{
	auto item = m_faceIdToNameMap.find(faceId);

	if (item != m_faceIdToNameMap.end())
	{
		return item->second;
	}

	return "";
}

std::list<ot::UID> SceneNodeGeometry::getFaceIdFromName(const std::string &faceName)
{
	auto item = m_faceNameToIdMap.find(faceName);

	if (item != m_faceNameToIdMap.end())
	{
		return item->second;
	}

	return {};
}

void SceneNodeGeometry::setHighlightNode(osg::Node* highlight)
{
	if (getShapeNode() == nullptr) return;

	if (m_highlightNode != nullptr)
	{
		getShapeNode()->removeChild(m_highlightNode);
		m_highlightNode = nullptr;
	}

	if (highlight != nullptr)
	{
		getShapeNode()->addChild(highlight);
		m_highlightNode = highlight;
	}
}

void SceneNodeGeometry::setText(const std::string& _textString, const std::vector<double>& _textPosition, const std::vector<double> &_textNormal, const std::vector<double> &_textDirU)
{
	textString   = _textString;
	textPosition = osg::Vec3d(_textPosition[0], _textPosition[1], _textPosition[2]);
	textNormal   = osg::Vec3d(_textNormal[0], _textNormal[1], _textNormal[2]);
	textDirU     = osg::Vec3d(_textDirU[0], _textDirU[1], _textDirU[2]);
}

void SceneNodeGeometry::removeSelectedEdge(osg::Node* selected)
{
	if (getShapeNode() == nullptr) return;

	getShapeNode()->removeChild(selected);
}

osg::Node* SceneNodeGeometry::addSelectedEdge(unsigned long long faceId1, unsigned long long faceId2)
{
	if (getShapeNode() == nullptr) return nullptr;

	osg::Node* selected = getEdgeHighlightNode(faceId1, faceId2, ViewerSettings::instance()->geometryHighlightLineWidth);

	getShapeNode()->addChild(selected);

	return selected;
}

void SceneNodeGeometry::setTransparency(double value)
{
	SceneNodeBase::setTransparency(value);
	m_edgeTransparency = value;

	double color[] = { getActualEdgeColor(m_edgeColorRGB, 0), getActualEdgeColor(m_edgeColorRGB, 1), getActualEdgeColor(m_edgeColorRGB, 2) };
	updateObjectColor(m_surfaceColorRGB, color, m_materialType, m_textureType, m_reflective);
}

void SceneNodeGeometry::setHighlightColor(const ot::Color& colorValue)
{
	// Change the color for the highlight edges of the solids
	osg::Transform* edgeTransform = dynamic_cast<osg::Transform*>(m_edgesHighlighted);
	assert(edgeTransform != nullptr);

	assert(edgeTransform->getNumChildren() == 1);
	osg::Geode* edgesHighlightedGeode = dynamic_cast<osg::Geode*>(edgeTransform->getChild(0));
	assert(edgesHighlightedGeode != nullptr);

	if (edgesHighlightedGeode != nullptr)
	{
		osg::Geometry* edgesGeometry = dynamic_cast<osg::Geometry*>(edgesHighlightedGeode->getDrawable(0));
		assert(edgesGeometry != nullptr);

		osg::Vec4Array* colorArray = dynamic_cast<osg::Vec4Array*>(edgesGeometry->getColorArray());
		if (colorArray != nullptr)
		{
			for (auto& color : *colorArray)
			{
				color[0] = colorValue.toColorF().r();
				color[1] = colorValue.toColorF().g();
				color[2] = colorValue.toColorF().b();
			}
		}

		colorArray->dirty();
		edgesGeometry->dirtyGLObjects();
	}

	// Now we change the color for the highlight edges of the faces
	unsigned int numChildren = m_faceEdgesHighlightNode->getNumChildren();

	for (unsigned int i = 0; i < numChildren; ++i)
	{
		osg::Node* child = m_faceEdgesHighlightNode->getChild(i);

		osg::Transform* edgeTransform = dynamic_cast<osg::Transform*>(child);
		assert(edgeTransform != nullptr);

		assert(edgeTransform->getNumChildren() == 1);
		osg::Geode* edgesHighlightedGeode = dynamic_cast<osg::Geode*>(edgeTransform->getChild(0));
		assert(edgesHighlightedGeode != nullptr);

		if (edgesHighlightedGeode != nullptr)
		{
			osg::Geometry* edgesGeometry = dynamic_cast<osg::Geometry*>(edgesHighlightedGeode->getDrawable(0));
			assert(edgesGeometry != nullptr);

			osg::Vec4Array* colorArray = dynamic_cast<osg::Vec4Array*>(edgesGeometry->getColorArray());
			if (colorArray != nullptr)
			{
				for (auto& color : *colorArray)
				{
					color[0] = colorValue.toColorF().r();
					color[1] = colorValue.toColorF().g();
					color[2] = colorValue.toColorF().b();
				}
			}

			colorArray->dirty();
			edgesGeometry->dirtyGLObjects();
		}
	}

	// Now we change the color for the faces
	unsigned int numHighlightFaces = m_facesHighlightNode->getNumChildren();

	for (unsigned int i = 0; i < numHighlightFaces; ++i)
	{
		osg::Node* child = m_facesHighlightNode->getChild(i);

		osg::Transform* faceTransform = dynamic_cast<osg::Transform*>(child);
		assert(faceTransform != nullptr);

		assert(faceTransform->getNumChildren() == 1);
		osg::Geode* facesHighlightedGeode = dynamic_cast<osg::Geode*>(faceTransform->getChild(0));
		assert(facesHighlightedGeode != nullptr);

		if (facesHighlightedGeode != nullptr)
		{
			assert(facesHighlightedGeode->getNumDrawables() == 1);

			osg::Geometry* facesGeometry = dynamic_cast<osg::Geometry*>(facesHighlightedGeode->getDrawable(0));
			assert(facesGeometry != nullptr);

			osg::ref_ptr<osg::Material> material = new osg::Material;

			SceneNodeMaterial sceneNodeMaterial;
			sceneNodeMaterial.setMaterial(material, "Rough", colorValue.toColorF().r(), colorValue.toColorF().g(), colorValue.toColorF().b(), 1.0 - m_transparency);

			facesGeometry->getOrCreateStateSet()->setAttribute(material);
			facesGeometry->dirtyGLObjects();
		}
	}
}

void SceneNodeGeometry::setHighlightLineWidth(double lineWidth)
{
	// Change the width for the highlight edges of the solids
	osg::Transform* edgeTransform = dynamic_cast<osg::Transform*>(m_edgesHighlighted);
	assert(edgeTransform != nullptr);

	osg::StateSet* ss = edgeTransform->getStateSet();

	if (ss != nullptr)
	{
		auto* lw = dynamic_cast<osg::LineWidth*>(ss->getAttribute(osg::StateAttribute::LINEWIDTH));
		lw->setWidth(lineWidth);
	}
}

void SceneNodeGeometry::updateEdgeColorMode()
{
	m_enableEdgesDisplay = (ViewerSettings::instance()->geometryEdgeColorMode != ViewerSettings::instance()->geometryEdgeColorMode_noColor);

	double color[] = { getActualEdgeColor(m_edgeColorRGB, 0), getActualEdgeColor(m_edgeColorRGB, 1), getActualEdgeColor(m_edgeColorRGB, 2) };
	updateObjectColor(m_surfaceColorRGB, color, m_materialType, m_textureType, m_reflective);

	updateWireframeState(isVisible(), isWireframe(), isTransparent());
	updateTransparentState(isVisible(), isTransparent(), isWireframe());
}

void SceneNodeGeometry::setEdgesColor(const double color[])
{
	osg::Transform* edgeTransform = dynamic_cast<osg::Transform*>(getEdges());
	assert(edgeTransform != nullptr);

	assert(edgeTransform->getNumChildren() == 1);
	osg::Geode* edgesNode = dynamic_cast<osg::Geode*>(edgeTransform->getChild(0));
	assert(edgesNode != nullptr);

	if (edgesNode != nullptr)
	{
		for (int i = 0; i < edgesNode->getNumDrawables(); i++)
		{
			osg::Geometry* geometry = dynamic_cast<osg::Geometry*>(edgesNode->getDrawable(i));

			if (geometry != nullptr)
			{
				osg::Array* dataArray = geometry->getColorArray();
				osg::Vec4Array* colorArray = dynamic_cast<osg::Vec4Array*>(dataArray);

				if (colorArray != nullptr)
				{
					(*colorArray)[0] = osg::Vec4(color[0], color[1], color[2], 1.0 - m_edgeTransparency);
				}

				geometry->dirtyGLObjects();
			}
		}
	}
}

void SceneNodeGeometry::selectFace(int faceId, bool flag)
{
	if (getFacesHighlight() == nullptr) return;

	// Check if face is already selected
	if (getFacesHighlight()->getNumChildren() > 0)
	{
		for (int child = 0; child < getFacesHighlight()->getNumChildren(); child++)
		{
			osg::Node* childNode = getFacesHighlight()->getChild(child);
			assert(childNode != nullptr);

			int childFaceId = -1;
			if (childNode->getUserValue("id", childFaceId))
			{
				if (faceId == childFaceId)
				{
					// We found the face in the list
					if (flag)
					{
						return; // Nothing to do, the face is already selected
					}
					else
					{
						// We need to remove this face
						getFacesHighlight()->removeChild(childNode);
						return;
					}
				}
			}
		}
	}

	// Here we want to select a face which is not already selected. Therefore, we need to create a new node with the face triangles
	std::list<int> triangleIndexList;
	determineFaceTriangles(faceId, triangleIndexList);

	osg::Node* faceNode = createFaceNodeFromTriangles(faceId, triangleIndexList);

	if (faceNode != nullptr)
	{
		faceNode->setUserValue("id", faceId);
		getFacesHighlight()->addChild(faceNode);
		getFacesHighlight()->setAllChildrenOn();
	}
}

void SceneNodeGeometry::determineFaceTriangles(int faceId, std::list<int> &triangleIndexList)
{
	int triangleIndex = 0;
	for (auto triangleFace : m_triangleToFaceId)
	{
		if (triangleFace == faceId)
		{
			triangleIndexList.push_back(triangleIndex);
		}

		triangleIndex++;
	}
}

osg::Node* SceneNodeGeometry::createFaceNodeFromTriangles(int faceId, std::list<int>& triangleIndexList)
{
	if (triangleIndexList.empty()) return nullptr;

	// First we need to extract the vertices and triangle information from the vertex array
	std::vector<Geometry::Node> nodes;
	std::list<Geometry::Triangle> triangles;

	nodes.reserve(triangleIndexList.size() * 3);

	osg::Transform* triangleTransform = dynamic_cast<osg::Transform*>(getTriangles());
	if (triangleTransform == nullptr) return nullptr;
	assert(triangleTransform->getNumChildren() == 1);

	osg::Geode* triangleNode = dynamic_cast<osg::Geode*>(triangleTransform->getChild(0));
	if (triangleNode == nullptr) return nullptr;

	if (triangleNode->getNumDrawables() != 1) return nullptr;

	osg::Geometry* geometry = dynamic_cast<osg::Geometry*>(triangleNode->getDrawable(0));
	if (geometry == nullptr) return nullptr;

	osg::Vec3Array* vertices = dynamic_cast<osg::Vec3Array*>(geometry->getVertexArray());
	if (vertices == nullptr) return nullptr;

	osg::Vec3Array* normals = dynamic_cast<osg::Vec3Array*>(geometry->getNormalArray());
	if (normals == nullptr) return nullptr;

	int nodeIndex = 0;

	for (auto triangleIndex : triangleIndexList)
	{
		osg::Vec3 v1 = (*vertices)[3 * triangleIndex];
		osg::Vec3 v2 = (*vertices)[3 * triangleIndex + 1];
		osg::Vec3 v3 = (*vertices)[3 * triangleIndex + 2];

		osg::Vec3 n1 = (*normals)[3 * triangleIndex];
		osg::Vec3 n2 = (*normals)[3 * triangleIndex + 1];
		osg::Vec3 n3 = (*normals)[3 * triangleIndex + 2];

		Geometry::Node p1;
		p1.setCoords(v1.x(), v1.y(), v1.z());
		p1.setNormals(n1.x(), n1.y(), n1.z());

		Geometry::Node p2;
		p2.setCoords(v2.x(), v2.y(), v2.z());
		p2.setNormals(n2.x(), n2.y(), n2.z());

		Geometry::Node p3;
		p3.setCoords(v3.x(), v3.y(), v3.z());
		p3.setNormals(n3.x(), n3.y(), n3.z());

		nodes.push_back(p1);
		nodes.push_back(p2);
		nodes.push_back(p3);

		Geometry::Triangle t;
		t.setNodes(nodeIndex, nodeIndex + 1, nodeIndex + 2);
		t.setFaceId(faceId);

		triangles.push_back(t);

		nodeIndex += 3;
	}

	double colorRGB[] = { ViewerSettings::instance()->geometryHighlightColor.r() / 255.0,  ViewerSettings::instance()->geometryHighlightColor.g() / 255.0,  ViewerSettings::instance()->geometryHighlightColor.b() / 255.0 };
	double offset = -2.0;

	osg::Node *faceNode = createOSGNodeFromTriangles(colorRGB, "Rough", "None", false, false, offset, nodes, triangles);

	return faceNode;
}


