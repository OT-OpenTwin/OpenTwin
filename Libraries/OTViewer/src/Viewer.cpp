// @otlicense
// File: Viewer.cpp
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

// OpenTwin header
#include "OTSystem/OTAssert.h"
#include "OTCore/Logging/Logger.h"
#include "OTGui/Properties/Property.h"
#include "OTGui/Properties/PropertyInt.h"
#include "OTGui/Properties/PropertyBool.h"
#include "OTGui/Properties/PropertyColor.h"
#include "OTGui/Properties/PropertyGroup.h"
#include "OTGui/Properties/PropertyDouble.h"
#include "OTGui/Properties/PropertyString.h"
#include "OTGui/Properties/PropertyStringList.h"
#include "OTWidgets/Event/TouchpadGesture.h"
#include "OTWidgets/Style/GlobalColorStyle.h"

// OpenTwin Viewer header
#include "OTViewer/Model.h"
#include "OTViewer/Viewer.h"
#include "OTViewer/AxisCross.h"
#include "OTViewer/ViewerAPI.h"
#include "OTViewer/Rubberband.h"
#include "OTViewer/FrontendAPI.h"
#include "OTViewer/HandlerBase.h"
#include "OTViewer/HandleArrow.h"
#include "OTViewer/PlotManager.h"
#include "OTViewer/Node/SceneNodeVTK.h"
#include "OTViewer/WorkingPlane.h"
#include "OTViewer/GlobalFontPath.h"
#include "OTViewer/ViewerSettings.h"
#include "OTViewer/PlotManagerView.h"
#include "OTViewer/AxisCenterCross.h"
#include "OTViewer/ViewManipulator.h"
#include "OTViewer/ClipPlaneManipulator.h"
#include "OTViewer/TransformManipulator.h"
#include "OTViewer/ViewerObjectSelectionHandler.h"
#include "OTViewer/Debugging/ViewerDebug.h"
#include "OTViewer/ColorRamp.h"

// Qt header
#include <QtCore/qobject.h>
#include <QtGui/qevent.h>
#include <QtGui/qwindow.h>
#include <QtGui/qopenglcontext.h>
#include <QtGui/qopenglfunctions.h>
#include <QtOpenGLWidgets/qopenglwidget.h>

// OSG header
#include <osg/Depth>
#include <osg/Camera>
#include <osg/ComputeBoundsVisitor>
#include <osg/Material>
#include <osgText/Text>
#include <osg/BlendFunc>
#include <osg/LightModel>
#include <osg/PolygonMode>
#include <osg/ShapeDrawable>
#include <osg/AutoTransform>
#include <osg/PolygonOffset>
#include <osg/MatrixTransform>
#include <osgGA/EventQueue>
#include <osgGA/CameraManipulator>
#include <osgViewer/GraphicsWindow>
#include <osgViewer/Viewer>
#include <osgViewer/CompositeViewer>
#include <osgUtil/Optimizer>

#include <algorithm>

Viewer::Viewer(ot::UID modelID, ot::UID viewerID, double sw, double sh, int backgroundR, int backgroundG, int backgroundB, int overlayTextR, int overlayTextG, int overlayTextB, QWidget* _parent) :
	QOpenGLWidget(_parent),
	viewerUID(viewerID),
	model(nullptr),
	scaleWidth(sw),
	scaleHeight(sh),
	graphicsWindow(nullptr),
	osgViewer(nullptr),
	leftButtonDown(false),
	middleButtonDown(false),
	rightButtonDown(false),
	selectionHandler(nullptr),
	overlayBoxTop(nullptr),
	overlayBoxBottom(nullptr),
	overlayTextTop(nullptr),
	overlayTextBottom(nullptr),
	mouseCursorText(nullptr),
	rubberband(nullptr),
	rubberbandGroup(nullptr),
	workingPlane(nullptr),
	workingPlaneGroup(nullptr),
	axisCross(nullptr),
	axisCrossGroup(nullptr),
	osgLight(nullptr),
	lightSourceDistance(2.0),
	lightSourceDistanceInfinite(false),
	lastPlotEmpty(true),
	freezeViewFlag(false),
	currentHandler(nullptr),
	clipPlaneActive(false),
	clipPlaneTransform(nullptr),
	clipPlaneManipulator(nullptr),
	overlayTextNodeTop(nullptr),
	overlayTextNodeBottom(nullptr),
	overlayColorRampNode(nullptr),
	mouseCursorX(0.0),
	mouseCursorY(0.0),
	freezeWorkingPlane(false),
	osgOverlayCamera(nullptr)
{
	OT_VIEWER_DBG_PTR(this, "Viewer created");

	model = ViewerAPI::getModelFromID(modelID);
	assert(model != nullptr);

	model->attachViewer(this);

	// Create osg viewer 

	setFocusPolicy(Qt::StrongFocus);
	setCursor(QCursor(Qt::CrossCursor));

	setMouseTracking(true);

	// Create new graphics window

	graphicsWindow = new osgViewer::GraphicsWindowEmbedded(this->x(), this->y(), this->width(), this->height());

	// Create new main camera
	float aspectRatio = static_cast<float>(this->width()) / static_cast<float>(this->height());

	osgCamera = new osg::Camera;
	osgCamera->setViewport(0, 0, this->width(), this->height());

	setClearColor(backgroundR, backgroundG, backgroundB, overlayTextR, overlayTextG, overlayTextB);

	osgCamera->setProjectionMatrixAsPerspective(15.f, aspectRatio, 1.f, 10000.f);
	osgCamera->setGraphicsContext(graphicsWindow);

	// Create an overlay camera
	osgOverlayCamera = createOverlayCamera(0, width(), 0, height());

	// Create the overlay text
	overlayFont = osgText::readFontFile(GlobalFontPath::instance());

	// Create new manipulator
	osgCameraManipulator = new osgGA::ViewManipulator;
	osgCameraManipulator->setAutoComputeHomePosition(true);

	rootNode = new osg::Group;
	osg::Node *geometryRootNode = model->getOSGRootNode();

	clipNode = new osg::ClipNode;
	clipNode->addChild(geometryRootNode);

	rootNode->addChild(clipNode);
	rootNode->addChild(osgOverlayCamera);

	rubberbandTransform = new osg::MatrixTransform;
	rootNode->addChild(rubberbandTransform);

	rubberbandGroup = new osg::Switch;
	rubberbandTransform->addChild(rubberbandGroup);

	workingPlaneGroup = new osg::Group;
	rootNode->addChild(workingPlaneGroup);
	workingPlane = new WorkingPlane(geometryRootNode, workingPlaneGroup);
	workingPlane->setVisible(true);

	axisCrossGroup = new osg::Group;
	axisCross = new AxisCross(axisCrossGroup, overlayFont);
	axisCross->setVisible(true);

	axisCenterCrossGroup = new osg::Group;
	rootNode->addChild(axisCenterCrossGroup);
	axisCenterCross = new AxisCenterCross(geometryRootNode, axisCenterCrossGroup);
	axisCenterCross->setVisible(false);

	handlerNode = new osg::Switch;
	rootNode->addChild(handlerNode);
	handlerNode->getOrCreateStateSet()->setMode(GL_CLIP_PLANE0, osg::StateAttribute::OFF | osg::StateAttribute::OVERRIDE);

	osgLight = new osg::Light;

	osgLight->setLightNum(0);
	osgLight->setAmbient(osg::Vec4(0.5f, 0.5f, 0.5f, 1.0f));
	osgLight->setDiffuse(osg::Vec4(1.0f, 1.0f, 1.0f, 1.0f));
	osgLight->setSpecular(osg::Vec4(1.0f, 1.0f, 1.0f, 1.f));
	osgLight->setPosition(osg::Vec4(0.0f, 0.0f, 0.0f, 1.f));

	osg::ref_ptr<osg::LightSource> osgLightSource = new osg::LightSource;
	osgLightSource->setLight(osgLight);

	osg::StateSet* rootStateSet = new osg::StateSet;
	rootNode->setStateSet(rootStateSet);

	rootNode->addChild(osgLightSource);
	osgLightSource->setStateSetModes(*(rootNode->getOrCreateStateSet()), osg::StateAttribute::ON);
	
	// Create new viewer
	osgViewer = new osgViewer::Viewer();
	osgViewer->setCamera(osgCamera);
	osgViewer->setSceneData(rootNode);
	//osgViewer->setLight(osgLight);
	osgViewer->setCameraManipulator(osgCameraManipulator);
	osgViewer->setThreadingModel(osgViewer::Viewer::SingleThreaded);
	osgViewer->realize();

	unsigned int clearMask = osgCamera->getClearMask();
	osgCamera->setClearMask(clearMask | GL_STENCIL_BUFFER_BIT);
	osgCamera->setClearStencil(0);

	selectionHandler = new ViewerObjectSelectionHandler(this);
	selectionHandler->setModel(model);

	osgViewer->addEventHandler(selectionHandler);

	// Create a view for the axis cross

	osgAxisCamera = new osg::Camera;

	osgAxisCamera->setViewport(0, 0, this->width()/6, this->height()/6);
	osgAxisCamera->setProjectionMatrixAsPerspective(15.f, aspectRatio, 1.f, 10000.f);
	osgAxisCamera->setGraphicsContext(graphicsWindow);
	osgAxisCamera->setClearMask(GL_DEPTH_BUFFER_BIT );

	osgAxisViewer = new osgViewer::Viewer();

	osg::ref_ptr<osg::Light> osgAxisLight = new osg::Light;

	osgAxisLight->setAmbient(osg::Vec4(0.5f, 0.5f, 0.5f, 1.0f));
	osgAxisLight->setDiffuse(osg::Vec4(1.0f, 1.0f, 1.0f, 1.0f));
	osgAxisLight->setSpecular(osg::Vec4(1.0f, 1.0f, 1.0f, 1.f));

	osgAxisViewer->setCamera(osgAxisCamera);
	osgAxisViewer->setSceneData(axisCrossGroup);
	osgAxisViewer->setThreadingModel(osgViewer::Viewer::SingleThreaded);
	osgAxisViewer->setLight(osgAxisLight);
	osgAxisViewer->realize();

	// Create settings
	ot::PropertyGridCfg dataset = createSettings();

	// Load
	FrontendAPI::instance()->loadSettings(dataset);
	FrontendAPI::instance()->updateSettings(dataset);
	
	settingsSynchronized(dataset);

	setClearColorAutomatic(backgroundR, backgroundG, backgroundB, overlayTextR, overlayTextG, overlayTextB);

	// Apply Settings
	setLightSourceDistance(ViewerSettings::instance()->geometryLightSourceDistance);

	reset();

	this->connect(&ot::GlobalColorStyle::instance(), &ot::GlobalColorStyle::currentStyleChanged, this, &Viewer::slotColorStyleChanged);
}

Viewer::~Viewer() {
	OT_VIEWER_DBG_PTR(this, "Viewer destroyed");

	if (model != nullptr) {
		model->detachViewer(this);
	}

	if (selectionHandler != nullptr) delete selectionHandler;
	selectionHandler = nullptr;

	if (workingPlane != nullptr) delete workingPlane;
	workingPlane = nullptr;
	if (axisCross != nullptr) delete axisCross;
	axisCross = nullptr;

	ViewerAPI::viewerDestroyed(viewerUID);
}

void Viewer::slotColorStyleChanged(void) 
{
	setClearColorAutomatic();
	refresh();
}

void Viewer::slotUpdateViewerSettings(void) {
	ot::PropertyGridCfg settings = createSettings();
	FrontendAPI::instance()->updateSettings(settings);
	FrontendAPI::instance()->saveSettings(settings);
}

void Viewer::freeze3DView(bool flag)
{
	freezeViewFlag = flag;

	if (!flag)
	{
		refresh();
	}
}

void Viewer::getDebugInformation(ot::JsonObject& _object, ot::JsonAllocator& _allocator) const {
	using namespace ot;
	_object.AddMember("ViewerID", viewerUID, _allocator);
	if (model) {
		JsonObject modelObj;
		modelObj.AddMember("ModelID", model->getID(), _allocator);
		_object.AddMember("Model", modelObj, _allocator);
	}
	else {
		_object.AddMember("Model", JsonNullValue(), _allocator);
	}

	_object.AddMember("ScaleWidth", scaleWidth, _allocator);
	_object.AddMember("ScaleHeight", scaleHeight, _allocator);

	_object.AddMember("LeftButtonDown", leftButtonDown, _allocator);
	_object.AddMember("MiddleButtonDown", middleButtonDown, _allocator);
	_object.AddMember("RightButtonDown", rightButtonDown, _allocator);

	if (selectionHandler) {
		JsonObject selectionHandlerObj;
		
		if (selectionHandler->getModel()) {
			selectionHandlerObj.AddMember("ModelID", selectionHandler->getModel()->getID(), _allocator);
		} else {
			selectionHandlerObj.AddMember("ModelID", JsonNullValue(), _allocator);
		}
		selectionHandlerObj.AddMember("IsActive", selectionHandler->getActive(), _allocator);

		if (selectionHandler->getCreator()) {
			JsonObject creatorObj;
			creatorObj.AddMember("ViewerID", selectionHandler->getCreator()->getViewerID(), _allocator);
			selectionHandlerObj.AddMember("Creator", creatorObj, _allocator);
		}
		else {
			selectionHandlerObj.AddMember("Creator", JsonNullValue(), _allocator);
		}

		selectionHandlerObj.AddMember("LastHeight", selectionHandler->getLastHeight(), _allocator);

		_object.AddMember("SelectionHandler", selectionHandlerObj, _allocator);
	} else {
		_object.AddMember("SelectionHandler", JsonNullValue(), _allocator);
	}

	_object.AddMember("LightSourceDistance", lightSourceDistance, _allocator);
	_object.AddMember("LightSourceDistanceInfinite", lightSourceDistanceInfinite, _allocator);

	_object.AddMember("VersionGraphTabName", JsonString(m_versionGraphTabName, _allocator), _allocator);
	
	_object.AddMember("LastPlotEmpty", lastPlotEmpty, _allocator);
	_object.AddMember("FreezeViewFlag", freezeViewFlag, _allocator);

	_object.AddMember("ClipPlaneActive", clipPlaneActive, _allocator);

	_object.AddMember("CursorText", JsonString(cursorText, _allocator), _allocator);

	_object.AddMember("MouseCursorX", mouseCursorX, _allocator);
	_object.AddMember("MouseCursorY", mouseCursorY, _allocator);

	_object.AddMember("ViewColorAutoBackgroundR", viewColorAutoBackgroundR, _allocator);
	_object.AddMember("ViewColorAutoBackgroundG", viewColorAutoBackgroundG, _allocator);
	_object.AddMember("ViewColorAutoBackgroundB", viewColorAutoBackgroundB, _allocator);

	_object.AddMember("FreezeWorkingPlane", freezeWorkingPlane, _allocator);
}

void Viewer::reset()
{
	if (osgViewer != nullptr)
	{
		updateProjection();
		osgViewer->home();

		osg::Quat rotX;
		rotX.makeRotate(-0.15 * M_PI, osg::Vec3d(1.0, 0.0, 0.0));

		osg::Quat rotZ;
		rotZ.makeRotate(0.25 * M_PI, osg::Vec3d(0.0, 0.0, 1.0));

		osgCameraManipulator->setRotation(osgCameraManipulator->getRotation() * rotX * rotZ);

		fitView();
	}
}

void Viewer::fitView()
{
	if (!osgViewer || width() <= 0 || height() <= 0) return;

	// Fit only the visible model, excluding the working plane and viewer overlays.
	osg::ComputeBoundsVisitor boundsVisitor(osg::NodeVisitor::TRAVERSE_ACTIVE_CHILDREN);
	model->getOSGRootNode()->accept(boundsVisitor);
	const osg::BoundingBox& bounds = boundsVisitor.getBoundingBox();
	if (!bounds.valid() || bounds.radius() <= 0.0) return;

	const osg::Vec3d center = bounds.center();
	const osg::Quat rotation = osgCameraManipulator->getRotation();
	const osg::Quat worldToView = rotation.inverse();
	const osg::Matrixd& projection = osgCamera->getProjectionMatrix();
	constexpr double viewFraction = 0.85;
	osg::Vec3d corners[8];
	double nearestZ = 0.0;
	for (unsigned int i = 0; i < 8; ++i)
	{
		corners[i] = worldToView * (osg::Vec3d(bounds.corner(i)) - center);
		nearestZ = std::max(nearestZ, corners[i].z());
	}

	// Keep the nearest corner in front of the camera even for an end-on line.
	double distance = 1.01 * nearestZ;

	// At depth d - z each corner allows a lateral camera shift of (d - z) * slope.
	// The smallest distance that fits all corners is where these intervals first overlap.
	for (int axis = 0; axis < 2; ++axis)
	{
		const double slope = viewFraction / projection(axis, axis);
		double left = 0.0;
		double right = 0.0;
		for (const auto& corner : corners)
		{
			left = std::min(left, corner[axis] - corner.z() * slope);
			right = std::max(right, corner[axis] + corner.z() * slope);
		}
		distance = std::max(distance, (right - left) / (2.0 * slope));
	}

	if (!std::isfinite(distance) || distance <= 0.0) return;

	// Center opposite projected edges, accounting for their different depths.
	osg::Vec3d shift(0.0, 0.0, 0.0);
	for (int axis = 0; axis < 2; ++axis)
	{
		double maxSlope = 0.0;
		for (const auto& a : corners)
		{
			for (const auto& b : corners)
			{
				const double slope = (a[axis] - b[axis]) / (2.0 * distance - a.z() - b.z());
				if (slope > maxSlope)
				{
					maxSlope = slope;
					shift[axis] = a[axis] - slope * (distance - a.z());
				}
			}
		}
	}

	osgCameraManipulator->setCenter(center + rotation * shift);
	osgCameraManipulator->setDistance(distance);
}

void Viewer::showRightView()
{
	if (!osgViewer || width() <= 0 || height() <= 0)
		return;

	osg::ComputeBoundsVisitor boundsVisitor(osg::NodeVisitor::TRAVERSE_ACTIVE_CHILDREN);
	model->getOSGRootNode()->accept(boundsVisitor);
	const osg::BoundingBox &bounds = boundsVisitor.getBoundingBox();
	if (!bounds.valid() || bounds.radius() <= 0.0)
		return;

	const osg::Vec3d center = bounds.center();
	const osg::Vec3d eye = center + osg::Vec3d(bounds.radius(), 0.0, 0.0);

	osgCameraManipulator->setTransformation(eye, center, osg::Vec3d(0.0, 0.0, 1.0));

	fitView();
}

void Viewer::showLeftView()
{
	if (!osgViewer || width() <= 0 || height() <= 0)
		return;

	osg::ComputeBoundsVisitor boundsVisitor(osg::NodeVisitor::TRAVERSE_ACTIVE_CHILDREN);
	model->getOSGRootNode()->accept(boundsVisitor);
	const osg::BoundingBox &bounds = boundsVisitor.getBoundingBox();
	if (!bounds.valid() || bounds.radius() <= 0.0)
		return;

	const osg::Vec3d center = bounds.center();
	const osg::Vec3d eye = center - osg::Vec3d(bounds.radius(), 0.0, 0.0);

	osgCameraManipulator->setTransformation(eye, center, osg::Vec3d(0.0, 0.0, 1.0));

	fitView();
}

void Viewer::showTopView()
{
	if (!osgViewer || width() <= 0 || height() <= 0)
		return;

	osg::ComputeBoundsVisitor boundsVisitor(osg::NodeVisitor::TRAVERSE_ACTIVE_CHILDREN);
	model->getOSGRootNode()->accept(boundsVisitor);
	const osg::BoundingBox &bounds = boundsVisitor.getBoundingBox();
	if (!bounds.valid() || bounds.radius() <= 0.0)
		return;

	const osg::Vec3d center = bounds.center();
	const osg::Vec3d eye = center + osg::Vec3d(0.0, 0.0, bounds.radius());

	osgCameraManipulator->setTransformation(eye, center, osg::Vec3d(0.0, 1.0, 0.0));

	fitView();
}

void Viewer::refresh(bool _ignoreUpdateSettingsRequest)
{
	if (freezeViewFlag) return;

	static bool busy = false;
	if (busy)
	{
		assert(0);
		return;
	}
	busy = true;
	
	if (!getFreezeWorkingPlane())
	{
		if (workingPlane) {
			if (workingPlane->refreshAfterModelChange() && !_ignoreUpdateSettingsRequest) {
				FrontendAPI::instance()->updateSettings(createSettings());
			}
		}
		if (axisCenterCross) { axisCenterCross->refreshAfterGeometryChange(); }
	}

	if (lastPlotEmpty)
	{
		reset();
	}

	update();

	busy = false;
}

osg::Camera* Viewer::createOverlayCamera(double xmin, double xmax, double ymin, double ymax)
{
	osg::Camera *camera = new osg::Camera;

	camera->setProjectionMatrix(osg::Matrix::ortho2D(xmin, xmax, ymin, ymax));
	camera->setReferenceFrame(osg::Transform::ABSOLUTE_RF);
	camera->setViewMatrix(osg::Matrix::identity());
	camera->setClearMask(GL_DEPTH_BUFFER_BIT);
	camera->setAllowEventFocus(false);
	camera->setRenderOrder(osg::Camera::POST_RENDER);

	return camera;
}

osgText::Text *Viewer::createText(const osg::Vec2 &pos, const osg::Vec4 &color, const std::string &message, float textSize, osgText::TextBase::AlignmentType alignment)
{
	osg::Vec3 pos3(pos.x(), pos.y(), 0.0);

	osg::ref_ptr<osgText::Text> text = new osgText::Text;

	text->setFont(overlayFont);
	text->setCharacterSize(textSize);
	text->setFontResolution(120, 120);
	text->setAxisAlignment(osgText::TextBase::XY_PLANE);
	text->setAlignment(alignment);
	text->setPosition(pos3);
	text->setColor(color);
	text->setText(message);
	text->setLineSpacing(0.25);
	text->setCharacterSizeMode(osgText::TextBase::SCREEN_COORDS);

	return text.release();
}

void Viewer::removeOverlayTop(void)
{
	if (osgOverlayCamera == nullptr) return;

	while (osgOverlayCamera->removeChild(overlayTextNodeTop));

	overlayBoxTop = nullptr;
	overlayTextTop = nullptr;

	refresh();
}

void Viewer::removeOverlayBottom(void)
{
	if (osgOverlayCamera == nullptr) return;

	while (osgOverlayCamera->removeChild(overlayTextNodeBottom));

	overlayBoxBottom = nullptr;
	overlayTextBottom = nullptr;

	refresh();
}

void Viewer::setOverlayTextTop(const std::string &text)
{
	if (osgOverlayCamera == nullptr) return;

	removeOverlayTop();

	overlayTextNodeTop = new osg::Geode;

	osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
	blendFunc->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	const int textHeight = 15;

	overlayBoxTop = new osg::ShapeDrawable;
	overlayBoxTop->setShape(new osg::Box(osg::Vec3(this->width()/2, this->height()- textHeight, -1.0), this->width(), 2* textHeight, 0.0));
	overlayBoxTop->setColor(osg::Vec4(1.0, 0.95, 0.62, 0.8));

	overlayTextTop = createText(osg::Vec2(this->width() / 2, this->height() - textHeight), osg::Vec4(0.0, 0.0, 0.0, 1.0), text, 1.0f * textHeight);

	overlayTextNodeTop->addDrawable(overlayBoxTop);
	overlayTextNodeTop->addDrawable(overlayTextTop);
	overlayTextNodeTop->getOrCreateStateSet()->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
	overlayTextNodeTop->getOrCreateStateSet()->setAttributeAndModes(blendFunc);

	osgOverlayCamera->addChild(overlayTextNodeTop);

	refresh();
}

void Viewer::setOverlayTextBottom(const std::string& text)
{
	if (osgOverlayCamera == nullptr) return;

	removeOverlayBottom();

	overlayTextNodeBottom = new osg::Geode;

	osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
	blendFunc->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	const int characterHeight = 15.0;
	double borderSize = 0.5 * characterHeight;

	overlayTextBottom = createText(osg::Vec2(this->width()- borderSize, borderSize), osg::Vec4(0.0, 0.0, 0.0, 1.0), text, characterHeight, osgText::TextBase::AlignmentType::RIGHT_BOTTOM);
	osg::BoundingBox textBox = overlayTextBottom->getBoundingBox();

	double textWidth = textBox.xMax() - textBox.xMin() + 2 * borderSize;
	double textHeight = textBox.yMax() - textBox.yMin() + 2 * borderSize;

	overlayBoxBottom = new osg::ShapeDrawable;
	overlayBoxBottom->setShape(new osg::Box(osg::Vec3(this->width() - 0.5 * textWidth, 0.5* textHeight, -1.0), textWidth, textHeight, 0.0));
	overlayBoxBottom->setColor(osg::Vec4(1.0, 0.95, 0.62, 0.8));

	overlayTextNodeBottom->addDrawable(overlayBoxBottom);
	overlayTextNodeBottom->addDrawable(overlayTextBottom);
	overlayTextNodeBottom->getOrCreateStateSet()->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
	overlayTextNodeBottom->getOrCreateStateSet()->setAttributeAndModes(blendFunc);

	osgOverlayCamera->addChild(overlayTextNodeBottom);

	refresh();
}

void Viewer::updateOverlaySize(int width, int height)
{
	if (osgOverlayCamera != nullptr)
	{
		osgOverlayCamera->setProjectionMatrix(osg::Matrix::ortho2D(0, width, 0, height));
	}

	double characterHeight = 15.0;

	if (overlayBoxTop && overlayTextTop)
	{
		overlayTextTop->setPosition(osg::Vec3(width / 2, height - characterHeight, 0.0));
		overlayBoxTop->setShape(new osg::Box(osg::Vec3(width / 2, height - characterHeight, -1.0), width, 2 * characterHeight, 0.0));
	}

	if (overlayBoxBottom && overlayTextBottom)
	{
		double borderSize = 0.5 * characterHeight;

		overlayTextBottom->setPosition(osg::Vec3(width - borderSize, borderSize, 0.0));
		osg::BoundingBox textBox = overlayTextBottom->getBoundingBox();

		double textWidth = textBox.xMax() - textBox.xMin() + 2 * borderSize;
		double textHeight = textBox.yMax() - textBox.yMin() + 2 * borderSize;

		overlayBoxBottom->setShape(new osg::Box(osg::Vec3(width - 0.5 * textWidth, 0.5 * textHeight, -1.0), textWidth, textHeight, 0.0));
	}

	setActiveColorRamp(&currentColorRamp);
}

void Viewer::setClearColorAutomatic(int backgroundR, int backgroundG, int backgroundB, int foregroundR, int foregroundG, int foregroundB)
{
	viewColorAutoBackgroundR = backgroundR;
	viewColorAutoBackgroundG = backgroundG;
	viewColorAutoBackgroundB = backgroundB;

	setClearColorAutomatic();
}

void Viewer::setClearColorAutomatic(void)
{
	if (ViewerSettings::instance()->viewBackgroundColorAutomatic)
	{
		ot::ColorStyleValue backColor = ot::GlobalColorStyle::instance().getCurrentStyle().getValue(ot::ColorStyleValueEntry::WindowBackground);
		ot::ColorStyleValue frontColor = ot::GlobalColorStyle::instance().getCurrentStyle().getValue(ot::ColorStyleValueEntry::WindowForeground);

		viewColorAutoBackgroundR = backColor.toColor().red();
		viewColorAutoBackgroundG = backColor.toColor().green();
		viewColorAutoBackgroundB = backColor.toColor().blue();

		setClearColor(viewColorAutoBackgroundR, viewColorAutoBackgroundG, viewColorAutoBackgroundB, 
			          frontColor.toColor().red(), frontColor.toColor().green(), frontColor.toColor().blue());
	}
	else
	{
		// Set the view background color
		setClearColor(ViewerSettings::instance()->viewBackgroundColor.r(), ViewerSettings::instance()->viewBackgroundColor.g(), ViewerSettings::instance()->viewBackgroundColor.b(), 
					  ViewerSettings::instance()->viewForegroundColor.r(), ViewerSettings::instance()->viewForegroundColor.g(), ViewerSettings::instance()->viewForegroundColor.b());
	}

	refresh();
}

void Viewer::setClearColor(int backgroundR, int backgroundG, int backgroundB, int overlayTextR, int overlayTextG, int overlayTextB) 
{
	if (osgCamera == nullptr) return; 

	osgCamera->setClearColor(osg::Vec4((float)backgroundR / 255.0, (float)backgroundG / 255.0, (float)backgroundB / 255.0, 1.0f));

	overlayTextColor[0] = (overlayTextR / 255.0);
	overlayTextColor[1] = (overlayTextG / 255.0);
	overlayTextColor[2] = (overlayTextB / 255.0);

	if (axisCross != nullptr) axisCross->setTextColor(overlayTextColor);
	setActiveColorRamp(&currentColorRamp);
}

void Viewer::setLightSourceDistance(const std::string &value)
{
	if (value == "Low")
	{
		lightSourceDistance = 1.15;
		lightSourceDistanceInfinite = false;
	}
	else if (value == "Medium")
	{
		lightSourceDistance = 2.0;
		lightSourceDistanceInfinite = false;
	}
	else if (value == "High")
	{
		lightSourceDistance = 10.0;
		lightSourceDistanceInfinite = false;
	}
	else if (value == "Infinite")
	{
		lightSourceDistance = 10.0;
		lightSourceDistanceInfinite = true;
	}
	else
	{
		assert(0); // Unknown value
	}

	refresh();
}

void Viewer::paintGL()
{
	if (freezeViewFlag) return;

	if (osgViewer != nullptr)
	{
		osgCameraManipulator->updateCamera(*osgCamera);

		// Determine whether the cliplane is oriented towards the viewer
		if (clipPlaneActive)
		{
			osg::Vec3 clipplaneP1 =  clipPlanePoint;
			osg::Vec3 clipplaneP2 =  clipPlanePoint + clipPlaneNormal;

			clipplaneP1 =  clipplaneP1 * osgCamera->getViewMatrix() * osgCamera->getProjectionMatrix();
			clipplaneP2 =  clipplaneP2 * osgCamera->getViewMatrix() * osgCamera->getProjectionMatrix();

			double zDir = clipplaneP2.z() - clipplaneP1.z();

			if (zDir < 0.0)
			{
				// Invert the clipplane
				updateClipPlane(-clipPlaneNormal, clipPlanePoint);
			}
		}

		osg::Vec3f eye, center, up;
		osgCamera->getViewMatrixAsLookAt(eye, center, up);

		eye -= center;
		eye.normalize();

		double size = model->getOSGRootNode()->computeBound().radius();

		if (osgLight != nullptr)
		{		
			osg::Vec3f lightPosition = model->getOSGRootNode()->computeBound().center() + eye * (lightSourceDistance * size);
			osg::Vec4f lightPos4(lightPosition.x(), lightPosition.y(), lightPosition.z(), lightSourceDistanceInfinite ? 0.0 : 1.0);

			osgLight->setPosition(lightPos4);
			osgLight->setDirection(osg::Vec3f(eye.x(), eye.y(), eye.z()));

			if (size <= 0.0)
			{
				osgLight->setConstantAttenuation(1.0f);
				osgLight->setLinearAttenuation(0.0);
			}
			else
			{
				float dynamicLight = 0.1f;
				osgLight->setConstantAttenuation(1 - dynamicLight);
				osgLight->setLinearAttenuation(dynamicLight / (lightSourceDistance * size));
			}
		}

		lastPlotEmpty = (osgCameraManipulator->getDistance() <= 0);

		osgViewer->frame();

		eye *= 12.5;
		center.set(0.0, 0.0, 0.0);
		osgAxisCamera->setViewMatrixAsLookAt(eye, center, up);
		osgAxisViewer->frame();
	}
}

void Viewer::resizeGL(int width, int height)
{
	if (graphicsWindow == nullptr) return;

	getEventQueue()->windowResize(this->x() *scaleWidth, this->y() * scaleHeight, width * scaleWidth, height * scaleHeight);
	graphicsWindow->resized(this->x() * scaleWidth, this->y() * scaleHeight, width * scaleWidth, height * scaleHeight);

	osgCamera->setViewport(0, 0, this->width() * scaleWidth, this->height()* scaleHeight);

	int dx = this->width() / 6 * scaleWidth;
	int dy = this->height() / 6 * scaleHeight;

	int offsetX = 0;
	int offsetY = 0;

	if (dx > dy) offsetX = (dx - dy) / 2;
	if (dy > dx) offsetY = (dy - dx) / 2;

	osgAxisCamera->setViewport(-offsetX, -offsetY, dx, dy);

	updateProjection();

	updateOverlaySize(width, height);
}

void Viewer::updateProjection(void)
{
	int dx = this->width() / 6 * scaleWidth;
	int dy = this->height() / 6 * scaleHeight;

	float aspectRatio = 1.0f * dx / dy;

	osgCamera->setProjectionMatrixAsPerspective(15.f, aspectRatio, 1.f, 10000.f);
	osgAxisCamera->setProjectionMatrixAsPerspective(15.f, aspectRatio, 1.f, 10000.f);
}

void Viewer::initializeGL()
{
	if (osgViewer == nullptr) return;

	osg::Node* rootNode = dynamic_cast <osg::Node*> (osgViewer->getSceneData());

	osg::Material* material = new osg::Material;
	material->setColorMode(osg::Material::AMBIENT_AND_DIFFUSE);
	material->setShininess(osg::Material::FRONT_AND_BACK, 128.0);

	osg::StateSet* stateSet = rootNode->getOrCreateStateSet();
	stateSet->setAttributeAndModes(material, osg::StateAttribute::ON);
	stateSet->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);
}

void Viewer::mouseMoveEvent(QMouseEvent* event)
{
	if (graphicsWindow == nullptr) return;

	if (leftButtonDown || middleButtonDown || rightButtonDown)
	{
		model->clearHoverView();
	}

	getEventQueue()->mouseMotion(event->x() * scaleWidth, event->y() * scaleHeight);

	mouseCursorX = event->x() * scaleWidth;
	mouseCursorY = event->y() * scaleHeight;
}

void Viewer::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (graphicsWindow == nullptr) return;

	unsigned int button = 0;

	switch (event->button())
	{
	case Qt::LeftButton:    button = 1; break;
	case Qt::MiddleButton:  button = 2; break;
	case Qt::RightButton:   button = 3; break;
	default: break;
	}

	getEventQueue()->mouseDoubleButtonPress(event->x() * scaleWidth, event->y() * scaleHeight, button);
}

void Viewer::mousePressEvent(QMouseEvent* event)
{
	if (graphicsWindow == nullptr) return;

	unsigned int button = 0;

	switch (event->button()) 
	{
		case Qt::LeftButton:    button = 1; leftButtonDown = true; break;
		case Qt::MiddleButton:  button = 2; middleButtonDown = true; break;
		case Qt::RightButton:   button = 3; rightButtonDown  = true; break;
		default: break;
	}

	getEventQueue()->mouseButtonPress(event->x() * scaleWidth, event->y() * scaleHeight, button);
}

void Viewer::mouseReleaseEvent(QMouseEvent* event)
{
	if (graphicsWindow == nullptr) return;

	unsigned int button = 0;

	switch (event->button()) 
	{
		case Qt::LeftButton: 	button = 1; leftButtonDown   = false; break;
		case Qt::MiddleButton:  button = 2; middleButtonDown = false; break;
		case Qt::RightButton:   button = 3; rightButtonDown  = false; break;
		default: break;
	}

	getEventQueue()->mouseButtonRelease(event->x() * scaleWidth, event->y() * scaleHeight, button);
}

void Viewer::leaveEvent(QEvent *event)
{
	if (graphicsWindow == nullptr) return;

	selectionHandler->setActive(false);
	model->clearHoverView();
}

void Viewer::enterEvent(QEnterEvent* event)
{
	if (graphicsWindow == nullptr) return;

	selectionHandler->setActive(true);
}

void Viewer::zoomAt(const QPointF& position, double scaleFactor)
{
	if (!osgCameraManipulator || !osgCamera || width() <= 0 || height() <= 0) return;

	// Qt positions and widget dimensions are both in logical pixels.
	const double x = 2.0 * position.x() / width() - 1.0;
	const double y = 1.0 - 2.0 * position.y() / height();
	osgCameraManipulator->zoomAt(scaleFactor, x, y, osgCamera->getProjectionMatrix());
}

void Viewer::wheelEvent(QWheelEvent* event)
{
	if (graphicsWindow == nullptr) return;
	if (middleButtonDown) return;

	const auto gesture = ot::TouchpadGesture::fromWheel(*event, lastTouchpadScrollTime);
	if (gesture.type == ot::TouchpadGesture::Zoom)
	{
		zoomAt(event->position(), gesture.scale);
		return;
	}

	if (gesture.type == ot::TouchpadGesture::Pan)
	{
		if (width() <= 0 || height() <= 0) return;
		const QPointF& movement = gesture.movement;
		getEventQueue()->mouseScroll2D(2.0f * movement.x() / width(), -2.0f * movement.y() / height());
		return;
	}

	const int delta = event->angleDelta().y();
	if (delta == 0 || !osgCameraManipulator) return;
	const double step = osgCameraManipulator->getWheelZoomFactor();
	zoomAt(event->position(), 1.0 / (delta > 0 ? 1.0 - step : 1.0 + step));
}

void Viewer::keyPressEvent(QKeyEvent *event)
{
	if (graphicsWindow == nullptr) return;

	if (event->text().isEmpty())
	{
		// Potentially modifier set
		if (event->modifiers() & Qt::ControlModifier)
		{
			getEventQueue()->keyPress(osgGA::GUIEventAdapter::KeySymbol::KEY_Control_L);
		}

		if (event->modifiers() & Qt::ShiftModifier)
		{
			showClipPlaneHandles();
		}
	}
	else
	{
		if (event->key() == Qt::Key_Escape)
		{
			cancelRubberband();
			model->escapeKeyPressed();
		}

		if (event->key() == Qt::Key_Backspace)
		{
			dropPointInRubberband();
		}

		if (event->key() == Qt::Key_Return)
		{
			model->returnKeyPressed();
		}

		if (event->key() == Qt::Key_X && clipPlaneActive)
		{
			updateClipPlane(osg::Vec3(1.0, 0.0, 0.0), clipPlanePoint);
		}

		if (event->key() == Qt::Key_Y && clipPlaneActive)
		{
			updateClipPlane(osg::Vec3(0.0, 1.0, 0.0), clipPlanePoint);
		}

		if (event->key() == Qt::Key_Z && clipPlaneActive)
		{
			updateClipPlane(osg::Vec3(0.0, 0.0, 1.0), clipPlanePoint);
		}

		getEventQueue()->keyPress(event->key());
	}
}

void Viewer::keyReleaseEvent(QKeyEvent *event)
{
	if (graphicsWindow == nullptr) return;

	if (event->key() == Qt::Key_Control)
	{
		getEventQueue()->keyRelease(osgGA::GUIEventAdapter::KeySymbol::KEY_Control_L);
	}
	else if (event->key() == Qt::Key_Shift)
	{
		hideClipPlaneHandles();	
	}
	else
	{
		getEventQueue()->keyRelease(event->key());
	}
}

bool Viewer::event(QEvent* e)
{
	bool handled = false;

	if (freezeViewFlag) return false;

	if (e->type() == QEvent::NativeGesture && graphicsWindow && osgCameraManipulator)
	{
		QNativeGestureEvent* gesture = static_cast<QNativeGestureEvent*>(e);
		if (gesture->gestureType() == Qt::ZoomNativeGesture)
		{
			zoomAt(gesture->position(), 1.0 + gesture->value());
			e->accept();
			update();
			return true;
		}
	}

	// Usually the QOpenGLWidget has special treatment for QEvent::WindowChangeInternal, QEvent::ScreenChangeInternal and QEvent::Show
	// The QEvent::WindowChangeInternal and QEvent::ScreenChangeInternal implementation change the rendering context which collides
	// with Open Scene Graph. Therefore we only perform the special handing for QEvent::Show. All other events are handled 
	// by the QWidget implementations
	if (e->type() == QEvent::Show)
	{
		handled = QOpenGLWidget::event(e);
	}
	else
	{
		handled = QWidget::event(e);
	}

	if (e->type() != QEvent::Paint) this->update();

	return handled;
}

osgGA::EventQueue* Viewer::getEventQueue() const
{
	if (graphicsWindow == nullptr) return nullptr;
	
	osgGA::EventQueue* eventQueue = graphicsWindow->getEventQueue();
	return eventQueue;
}

void Viewer::detachFromModel(void)
{
	// Delete the osgViewer
	if (osgViewer == nullptr) return;

	delete osgViewer;

	graphicsWindow			= nullptr;
	osgCamera				= nullptr;
	osgOverlayCamera		= nullptr;
	osgCameraManipulator	= nullptr;
	osgViewer				= nullptr;
	selectionHandler		= nullptr;

	model = nullptr;
}

void Viewer::setTabNames(const std::string & _osgViewTabName, const std::string & _versionGraphTabName) {
	osgViewerTabName = _osgViewTabName;
	m_versionGraphTabName = _versionGraphTabName;
}

void Viewer::createRubberband(ot::serviceID_t _senderId, std::string & _note, const std::string & _configurationJson)
{
	if (rubberband) 
	{
		std::string msg{"Current rubberband (Creator: "};
		msg.append(std::to_string(rubberband->creator())).append("; Note: ").append(rubberband->note()).append(") execution was stopped\n");
		FrontendAPI::instance()->displayText(msg);
		delete rubberband;
		rubberband = nullptr;
	}

	rubberband = new Rubberband(rubberbandGroup, _senderId, _note, _configurationJson);
	setOverlayTextTop("Double-click left mouse button to select next point or press ESC to cancel");

	setFocus();
}

void Viewer::finishRubberbandExecution(void) 
{
	if (rubberband) 
	{
		osg::Matrix transformMatrix = model->getCurrentWorkingPlaneTransform();

		// OpenSceneGraph uses row based transformation matrices whereas OpenCASCADE uses column based matrices. In our case, the working plane transform is an
		// OSG matrix, but the shape creation itself is based on OpenCASCADE. Therefore we need to transpose the matrix.
		transformMatrix.transpose(transformMatrix);

		std::vector<double> transform;
		transform.reserve(16);
		for (int i=0; i < 16; i++)
		{
			transform.push_back(transformMatrix.ptr()[i]);
		}

		FrontendAPI::instance()->rubberbandFinished(rubberband->creator(), rubberband->note(), rubberband->createPointDataJson(), transform);
		removeOverlayTop();

		//delete rubberband;		We do not delete the rubberband here to avoid flickerung. The rubberband will be removed, when the shape is added.
		//rubberband = nullptr;
	}
	else {
		OTAssert(0, "Finishing execution of not existing rubberband");
	}
}

void Viewer::cancelRubberband(void) {
	if (rubberband) 
	{
		removeOverlayTop();
		removeOverlayBottom();

		delete rubberband;
		rubberband = nullptr;
	}
}

void Viewer::dropPointInRubberband(void) {
	if (rubberband)
	{
		if (!rubberband->switchToPreviousStep())
		{
			cancelRubberband();
		}
	}
}

void Viewer::settingsItemChanged(const ot::Property* _item) {
	std::string logicalName = _item->getPropertyPath();
	bool updateRequired{ false };
	
	if (workingPlaneSettingsItemChanged(logicalName, _item, updateRequired)) {
		if (workingPlane->refreshAfterSettingsChange() && logicalName != "Working Plane/Grid Resolution") { 
			updateRequired = true; 
		}
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else if (snappingSettingsItemChanged(logicalName, _item, updateRequired)) {
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else if (axisCrossSettingsItemChanged(logicalName, _item, updateRequired)) {
		if (axisCross) { axisCross->refreshAfterSettingsChange(); }
		if (axisCenterCross) { axisCenterCross->refreshAfterSettingsChange(); }
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	} 
	else if (geometrySettingsItemChanged(logicalName, _item, updateRequired)) {
		// geometry has to get updated
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else if (meshSettingsItemChanged(logicalName, _item, updateRequired)) {
		// geometry has to get updated
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else if (cutplaneSettingsItemChanged(logicalName, _item, updateRequired)) {
		// cutplane has to get updated
		refreshCutplane();
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else if (displaySettingsItemChanged(logicalName, _item, updateRequired)) {
		// display has to get updated
		refresh(true);
		updateRequired = true;  // We always need to store these settings right away, since they will not be stored later.
	}
	else {
		OTAssert(0, "Unknown logical name");
	}
	if (updateRequired) {
		QMetaObject::invokeMethod(this, &Viewer::slotUpdateViewerSettings, Qt::QueuedConnection);
	}
}

bool Viewer::workingPlaneSettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings * settings = ViewerSettings::instance();

	// Check the name (Group:Subgroup:...:Item)
	if (_logicalName == "Working Plane/Grid Style") {
		const ot::PropertyStringList * actualItem = dynamic_cast<const ot::PropertyStringList *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneStyle = actualItem->getCurrent();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Working Plane/Default Size") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneDefaultSize = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Automatic Size") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneAutoSize = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Working Plane/Size") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneSize = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Plane Color") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlanePlaneColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Grid Color") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneGridLineColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Automatic Grid Resolution") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneAutoGridResolution = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Working Plane/Grid Resolution") {
		const ot::PropertyDouble * actualItem = dynamic_cast<const ot::PropertyDouble *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneGridResolution = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Highlight Grid Line") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneHighlightEveryStep = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Grid Line Width") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneGridLineWidth = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Working Plane/Wide Grid Line Width") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->workingPlaneWideGridLineWidth = actualItem->getValue();
		return true;
	}
	return false;
}

bool Viewer::axisCrossSettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings * settings = ViewerSettings::instance();

	// Check the name (Group:Subgroup:...:Item)
	if (_logicalName == "Axis Cross/Color X-Axis") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisXColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Color Y-Axis") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisYColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Color Z-Axis") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisZColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Center Point Color") {
		const ot::PropertyColor * actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisCenterColor = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Line Width") {
		const ot::PropertyInt * actualItem = dynamic_cast<const ot::PropertyInt *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisCenterCrossLineWidth = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Negative Visible") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisCenterCrossDashedLineVisible = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Axis Cross/Keep At Front") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->axisCenterCrossLineAtFront = actualItem->getValue();
		return true;
	}
	return false;
}

bool Viewer::snappingSettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings* settings = ViewerSettings::instance();

	// Check the name (Group:Subgroup:...:Item)
	if (_logicalName == "Snapping/Dimension Snapping") {
		const ot::PropertyBool* actualItem = dynamic_cast<const ot::PropertyBool*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->dimensionSnapping = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Snapping/Snap Size") {
		const ot::PropertyDouble* actualItem = dynamic_cast<const ot::PropertyDouble*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->snapSize = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Snapping/Angle Snapping") {
		const ot::PropertyBool* actualItem = dynamic_cast<const ot::PropertyBool*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->angleSnapping = actualItem->getValue();
		return true;
	}
	else if (_logicalName == "Snapping/Snap Angle") {
		const ot::PropertyDouble* actualItem = dynamic_cast<const ot::PropertyDouble*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->snapAngle = actualItem->getValue();
		return true;
	}
	return false;
}

bool Viewer::geometrySettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings *settings = ViewerSettings::instance();

	// Check the item (Group:Subgroup:...:Item)
		if (_logicalName == "Geometry/Selection Transparency") {
		const ot::PropertyDouble *actualItem = dynamic_cast<const ot::PropertyDouble*>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item fialed");
			return true;
		}
		settings->geometrySelectionTransparency = actualItem->getValue();
		getModel()->setTransparency(settings->geometrySelectionTransparency);
		refresh();
		return true;
	}
	else if (_logicalName == "Geometry/Highlight Color") {
		const ot::PropertyColor* actualItem = dynamic_cast<const ot::PropertyColor*>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item fialed");
			return true;
		}
		settings->geometryHighlightColor = actualItem->getValue();
		getModel()->setHighlightColor(settings->geometryHighlightColor);
		refresh();
		return true;
	}
	else if (_logicalName == "Geometry/Highlight Line Width") {
		const ot::PropertyDouble *actualItem = dynamic_cast<const ot::PropertyDouble *>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item fialed");
			return true;
		}
		settings->geometryHighlightLineWidth = actualItem->getValue();
		getModel()->setHighlightLineWidth(settings->geometryHighlightLineWidth);
		refresh();
		return true;
	}
	else if (_logicalName == "Geometry/Surface Label Scale") {
		const auto* actualItem = dynamic_cast<const ot::PropertyDouble*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->surfaceLabelScale = std::clamp(actualItem->getValue(), ViewerSettings::minSurfaceLabelScale, ViewerSettings::maxSurfaceLabelScale);
		getModel()->updateSurfaceLabelScale();
		getModel()->refreshAllViews();
		return true;
	}
	else if (_logicalName == "Geometry/Edge Color Mode") {
		const ot::PropertyStringList * actualItem = dynamic_cast<const ot::PropertyStringList *>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item failed");
			return true;
		}
		settings->geometryEdgeColorMode = actualItem->getCurrent();
		getModel()->updateEdgeColorMode();
		refresh();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Geometry/Edge Color") {
		const ot::PropertyColor* actualItem = dynamic_cast<const ot::PropertyColor*>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item fialed");
			return true;
		}
		settings->geometryEdgeColor = actualItem->getValue();
		getModel()->updateEdgeColorMode();
		refresh();
		return true;
	}
	else if (_logicalName == "Geometry/Light Source Distance") {
		const ot::PropertyStringList * actualItem = dynamic_cast<const ot::PropertyStringList *>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item failed");
			return true;
		}
		settings->geometryLightSourceDistance = actualItem->getCurrent();
		setLightSourceDistance(settings->geometryLightSourceDistance);
		return true;
	}
	else if (_logicalName == "Geometry/Automatic View Background Color") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->viewBackgroundColorAutomatic = actualItem->getValue();
		setClearColorAutomatic();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Geometry/View Background Color") {
		const ot::PropertyColor *actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item failed");
			return true;
		}
		settings->viewBackgroundColor = actualItem->getValue();
		setClearColorAutomatic();
		return true;
	}
	else if (_logicalName == "Geometry/View Foreground Color") {
		const ot::PropertyColor *actualItem = dynamic_cast<const ot::PropertyColor *>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item failed");
			return true;
		}
		settings->viewForegroundColor = actualItem->getValue();
		setClearColorAutomatic();
		return true;
	}
	return false;
}

bool Viewer::meshSettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings* settings = ViewerSettings::instance();

	// Check the item (Group:Subgroup:...:Item)
	if (_logicalName == "Mesh/Edge Color") {
		const ot::PropertyColor* actualItem = dynamic_cast<const ot::PropertyColor*>(_item);
		if (actualItem == nullptr) {
			OTAssert(0, "Cast item fialed");
			return true;
		}
		settings->meshEdgeColor = actualItem->getValue();
		getModel()->updateMeshEdgeColor();
		refresh();
		return true;
	}
	return false;
}

bool Viewer::displaySettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings *settings = ViewerSettings::instance();

	// Check the item (Group:Subgroup:...:Item)
	if (_logicalName == "Display/Enable Display Lists") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->useDisplayLists = actualItem->getValue();
		updateDisplaySettings(rootNode);
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Display/Enable Vertex Buffer") {
		const ot::PropertyBool * actualItem = dynamic_cast<const ot::PropertyBool *>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->useVertexBufferObjects = actualItem->getValue();
		updateDisplaySettings(rootNode);
		_settingsUpdateRequired = true;
		return true;
	}

	return false;
}

bool Viewer::cutplaneSettingsItemChanged(const std::string& _logicalName, const ot::Property* _item, bool& _settingsUpdateRequired) {
	ViewerSettings* settings = ViewerSettings::instance();

	// Check the item (Group:Subgroup:...:Item)
	if (_logicalName == "Cutplane/Solid Cutplane") {
		const ot::PropertyBool* actualItem = dynamic_cast<const ot::PropertyBool*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneDrawSolid = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Cutplane/Enable Hatching") {
		const ot::PropertyBool* actualItem = dynamic_cast<const ot::PropertyBool*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneTexture = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Cutplane/Use Object Color For Cutplane") {
		const ot::PropertyBool* actualItem = dynamic_cast<const ot::PropertyBool*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneColorFromObject = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Cutplane/Cutplane Color") {
		const ot::PropertyColor* actualItem = dynamic_cast<const ot::PropertyColor*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneFillColor = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Cutplane/Cutplane Outline Color") {
		const ot::PropertyColor* actualItem = dynamic_cast<const ot::PropertyColor*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneOutlineColor = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}
	else if (_logicalName == "Cutplane/Cutplane Outline Width") {
		const ot::PropertyDouble* actualItem = dynamic_cast<const ot::PropertyDouble*>(_item);
		if (actualItem == nullptr) { OTAssert(0, "Cast item failed"); return true; }
		settings->cutplaneOutlineWidth = actualItem->getValue();
		_settingsUpdateRequired = true;
		return true;
	}

	return false;
}

void Viewer::settingsSynchronized(const ot::PropertyGridCfg& _dataset) {
	ViewerSettings * settings = ViewerSettings::instance();

	using namespace ot;

	const ot::PropertyStringList * workingPlaneStyle = dynamic_cast<const ot::PropertyStringList *>(_dataset.findPropertyByPath("Working Plane/Grid Style"));
	const ot::PropertyInt * workingPlaneDefaultSize = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Working Plane/Default Size"));
	const ot::PropertyBool * workingPlaneAutoSize = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Working Plane/Automatic Size"));
	const ot::PropertyInt * workingPlaneSize = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Working Plane/Size"));
	const ot::PropertyColor * workingPlanePlaneColor = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Working Plane/Plane Color"));
	const ot::PropertyColor * workingPlaneGridColor = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Working Plane/Grid Color"));
	const ot::PropertyBool * workingPlaneGridAutoResolution = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Working Plane/Automatic Grid Resolution"));
	const ot::PropertyDouble * workingPlaneGridResolution = dynamic_cast<const ot::PropertyDouble *>(_dataset.findPropertyByPath("Working Plane/Grid Resolution"));
	const ot::PropertyInt * workingPlaneGridHighlightStep = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Working Plane/Highlight Grid Line"));
	const ot::PropertyInt * workingPlaneGridLineWidth = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Working Plane/Grid Line Width"));
	const ot::PropertyInt * workingPlaneGridWideLineWidth = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Working Plane/Wide Grid Line Width"));

	const ot::PropertyBool* snapDimensionFlag = dynamic_cast<const ot::PropertyBool*>(_dataset.findPropertyByPath("Snapping/Dimension Snapping"));
	const ot::PropertyDouble* snapDimensionValue = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Snapping/Snap Size"));
	const ot::PropertyBool* snapAngleFlag = dynamic_cast<const ot::PropertyBool*>(_dataset.findPropertyByPath("Snapping/Angle Snapping"));
	const ot::PropertyDouble* snapAngleValue = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Snapping/Snap Angle"));

	const ot::PropertyColor *axisCrossColorX = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Axis Cross/Color X-Axis"));
	const ot::PropertyColor *axisCrossColorY = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Axis Cross/Color Y-Axis"));
	const ot::PropertyColor *axisCrossColorZ = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Axis Cross/Color Z-Axis"));
	const ot::PropertyColor *axisCrossColorCenter = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Axis Cross/Center Point Color"));
	const ot::PropertyInt *axisCrossCenterCrossLineWidth = dynamic_cast<const ot::PropertyInt *>(_dataset.findPropertyByPath("Axis Cross/Line Width"));
	const ot::PropertyBool *axisCrossDashedLineVisible = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Axis Cross/Negative Visible"));
	const ot::PropertyBool *axisCrossCenterCrossAlswaysAtFront = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Axis Cross/Keep At Front"));

	const ot::PropertyDouble* geometrySelectionTransparency = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Geometry/Selection Transparency"));
	const ot::PropertyColor* geometryHighlightColor = dynamic_cast<const ot::PropertyColor*>(_dataset.findPropertyByPath("Geometry/Highlight Color"));
	const ot::PropertyDouble* geometryHighlightLineWidth = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Geometry/Highlight Line Width"));
	const auto* surfaceLabelScale = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Geometry/Surface Label Scale"));
	const ot::PropertyStringList *geometryEdgeColorMode = dynamic_cast<const ot::PropertyStringList *>(_dataset.findPropertyByPath("Geometry/Edge Color Mode"));
	const ot::PropertyColor* geometryEdgeColor = dynamic_cast<const ot::PropertyColor*>(_dataset.findPropertyByPath("Geometry/Edge Color"));
	const ot::PropertyStringList *geometryLightSourceDistance = dynamic_cast<const ot::PropertyStringList *>(_dataset.findPropertyByPath("Geometry/Light Source Distance"));
	const ot::PropertyBool *geometryViewBackgroundColorAutomatic = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Geometry/Automatic View Background Color"));
	const ot::PropertyColor *geometryViewBackgroundColor = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Geometry/View Background Color"));
	const ot::PropertyColor *geometryViewForegroundColor = dynamic_cast<const ot::PropertyColor *>(_dataset.findPropertyByPath("Geometry/View Foreground Color"));

	const ot::PropertyColor* meshEdgeColor = dynamic_cast<const ot::PropertyColor*>(_dataset.findPropertyByPath("Mesh/Edge Color"));

	const ot::PropertyBool* cutplaneDrawSolidProp = dynamic_cast<const ot::PropertyBool*>(_dataset.findPropertyByPath("Cutplane/Solid Cutplane"));
	const ot::PropertyBool* cutplaneTextureProp = dynamic_cast<const ot::PropertyBool*>(_dataset.findPropertyByPath("Cutplane/Enable Hatching"));
	const ot::PropertyBool* cutplaneColorFromObjProp = dynamic_cast<const ot::PropertyBool*>(_dataset.findPropertyByPath("Cutplane/Use Object Color For Cutplane"));
	const ot::PropertyColor* cutplaneFillColorProp = dynamic_cast<const ot::PropertyColor*>(_dataset.findPropertyByPath("Cutplane/Cutplane Color"));
	const ot::PropertyColor* cutplaneOutlineColorProp = dynamic_cast<const ot::PropertyColor*>(_dataset.findPropertyByPath("Cutplane/Cutplane Outline Color"));
	const ot::PropertyDouble* cutplaneOutlineWidthProp = dynamic_cast<const ot::PropertyDouble*>(_dataset.findPropertyByPath("Cutplane/Cutplane Outline Width"));

	const ot::PropertyBool *useDisplayLists = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Display/Enable Display Lists"));
	const ot::PropertyBool *useVertexBuffers = dynamic_cast<const ot::PropertyBool *>(_dataset.findPropertyByPath("Display/Enable Vertex Buffer"));

	if (workingPlaneStyle) { settings->workingPlaneStyle = workingPlaneStyle->getCurrent(); } 
	if (workingPlaneDefaultSize) { settings->workingPlaneDefaultSize = workingPlaneDefaultSize->getValue(); } 
	if (workingPlaneAutoSize) { settings->workingPlaneAutoSize = workingPlaneAutoSize->getValue(); }
	if (workingPlaneSize) { settings->workingPlaneSize = workingPlaneSize->getValue(); }
	if (workingPlanePlaneColor) { settings->workingPlanePlaneColor = workingPlanePlaneColor->getValue(); }
	if (workingPlaneGridColor) { settings->workingPlaneGridLineColor = workingPlaneGridColor->getValue(); }
	if (workingPlaneGridAutoResolution) { settings->workingPlaneAutoGridResolution = workingPlaneGridAutoResolution->getValue(); }
	if (workingPlaneGridResolution) { settings->workingPlaneGridResolution = workingPlaneGridResolution->getValue(); }
	if (workingPlaneGridHighlightStep) { settings->workingPlaneHighlightEveryStep = workingPlaneGridHighlightStep->getValue(); }
	if (workingPlaneGridLineWidth) { settings->workingPlaneGridLineWidth = workingPlaneGridLineWidth->getValue(); }
	if (workingPlaneGridWideLineWidth) { settings->workingPlaneWideGridLineWidth = workingPlaneGridWideLineWidth->getValue(); }

	if (snapDimensionFlag) { settings->dimensionSnapping = snapDimensionFlag->getValue(); }
	if (snapDimensionValue) { settings->snapSize = snapDimensionValue->getValue(); }
	if (snapAngleFlag) { settings->angleSnapping = snapAngleFlag->getValue(); }
	if (snapAngleValue) { settings->snapAngle = snapAngleValue->getValue(); }

	if (axisCrossColorX) { settings->axisXColor = axisCrossColorX->getValue(); }
	if (axisCrossColorY) { settings->axisYColor = axisCrossColorY->getValue(); }
	if (axisCrossColorZ) { settings->axisZColor = axisCrossColorZ->getValue(); }
	if (axisCrossColorCenter) { settings->axisCenterColor = axisCrossColorCenter->getValue(); }
	if (axisCrossCenterCrossLineWidth) { settings->axisCenterCrossLineWidth = axisCrossCenterCrossLineWidth->getValue(); }
	if (axisCrossDashedLineVisible) { settings->axisCenterCrossDashedLineVisible = axisCrossDashedLineVisible->getValue(); }
	if (axisCrossCenterCrossAlswaysAtFront) { settings->axisCenterCrossLineAtFront = axisCrossCenterCrossAlswaysAtFront->getValue(); }

	if (geometrySelectionTransparency) { settings->geometrySelectionTransparency = geometrySelectionTransparency->getValue(); }
	if (geometryHighlightColor) { settings->geometryHighlightColor = geometryHighlightColor->getValue(); }
	if (geometryHighlightLineWidth) { settings->geometryHighlightLineWidth = geometryHighlightLineWidth->getValue(); }
	if (surfaceLabelScale) {
		settings->surfaceLabelScale = std::clamp(surfaceLabelScale->getValue(), ViewerSettings::minSurfaceLabelScale, ViewerSettings::maxSurfaceLabelScale);
	}
	if (geometryEdgeColorMode) { settings->geometryEdgeColorMode = geometryEdgeColorMode->getCurrent(); }
	if (geometryEdgeColor) { settings->geometryEdgeColor = geometryEdgeColor->getValue(); }
	if (geometryLightSourceDistance) { settings->geometryLightSourceDistance = geometryLightSourceDistance->getCurrent(); }
	if (geometryViewBackgroundColorAutomatic) { settings->viewBackgroundColorAutomatic = geometryViewBackgroundColorAutomatic->getValue(); }
	if (geometryViewBackgroundColor) { settings->viewBackgroundColor = geometryViewBackgroundColor->getValue(); }
	if (geometryViewForegroundColor) { settings->viewForegroundColor = geometryViewForegroundColor->getValue(); }

	if (meshEdgeColor) { settings->meshEdgeColor = meshEdgeColor->getValue(); }

	if (cutplaneDrawSolidProp) { settings->cutplaneDrawSolid = cutplaneDrawSolidProp->getValue(); }
	if(cutplaneTextureProp) { settings->cutplaneTexture = cutplaneTextureProp->getValue(); }
	if (cutplaneColorFromObjProp) { settings->cutplaneColorFromObject = cutplaneColorFromObjProp->getValue(); }
	if (cutplaneFillColorProp) { settings->cutplaneFillColor = cutplaneFillColorProp->getValue(); }
	if (cutplaneOutlineColorProp) { settings->cutplaneOutlineColor = cutplaneOutlineColorProp->getValue(); }
	if (cutplaneOutlineWidthProp) { settings->cutplaneOutlineWidth = cutplaneOutlineWidthProp->getValue(); }

	if (useDisplayLists) { settings->useDisplayLists = useDisplayLists->getValue(); }
	if (useVertexBuffers) { settings->useVertexBufferObjects = useVertexBuffers->getValue(); }
}

void Viewer::toggleWorkingPlane(void) {
	if (workingPlane->setVisible(!workingPlane->isVisible())) {
		FrontendAPI::instance()->updateSettings(createSettings());
	}
}

void Viewer::setWorkingPlaneTransform(osg::Matrix matrix) {
	workingPlaneTransform = matrix;
	workingPlane->setTransformation(matrix);
	axisCenterCross->setTransformation(matrix);
	axisCross->setTransformation(matrix);
	rubberbandTransform->setMatrix(matrix);
}

osg::Matrix Viewer::getWorkingPlaneTransform(void)
{
	return workingPlaneTransform;
}

void Viewer::toggleAxisCross(void) {
	axisCross->setVisible(!axisCross->isVisible());
}

void Viewer::toggleCenterAxisCross(void) {
	axisCenterCross->setVisible(!axisCenterCross->isVisible());
}

void Viewer::refreshCutplane(void) 
{
	if (clipPlaneActive)
	{
		updateClipPlane(clipPlaneNormal, clipPlanePoint);
	}
}

void Viewer::toggleCutplane(void) {

	if (!clipPlaneActive)
	{
		if (clipPlaneNormal.length() == 0.0)
		{
			// The clip plane had not been activated yet -> initialize it to some defaults
			clipPlaneNormal = osg::Vec3d(0.0, 0.0, 1.0);
			clipPlanePoint = model->getOSGRootNode()->computeBound().center();
		}
		else
		{
			// Check whether the point is inside the bounding sphere
			if (!model->getOSGRootNode()->computeBound().contains(clipPlanePoint))
			{
				clipPlanePoint = model->getOSGRootNode()->computeBound().center();
			}
		}

		enableClipPlane(clipPlaneNormal, clipPlanePoint);
		clipPlaneActive = true;
		setFocus();
	}
	else
	{
		disableClipPlane();
		clipPlaneActive = false;
	}
}

ot::PropertyGridCfg Viewer::createSettings(void) {
	ViewerSettings * settings = ViewerSettings::instance();

	using namespace ot;

	PropertyGridCfg config;

	// ## Working plane ##
	{
		// Data
		PropertyGroup* workingPlane = new ot::PropertyGroup("Working Plane");
		PropertyStringList* workingPlaneGridStyle = new PropertyStringList("Grid Style", settings->workingPlaneStyle, std::list<std::string>({ settings->workingPlaneStyle_Grid, settings->workingPlaneStyle_Plane, settings->workingPlaneStyle_PlaneGrid }));
		PropertyInt* workingPlaneDefaultSize = new PropertyInt("Default Size", settings->workingPlaneDefaultSize, 1, 999999);
		PropertyBool* workingPlaneAutoSize = new PropertyBool("Automatic Size", settings->workingPlaneAutoSize);
		workingPlaneAutoSize->setPropertyTip("If enabled, the working plane will automatically adjust its size according to the current geometry");
		PropertyInt* workingPlaneSize = new PropertyInt("Size", settings->workingPlaneDefaultSize, 1, 999999);
		PropertyColor* workingPlaneColor = new PropertyColor("Plane Color", settings->workingPlanePlaneColor);
		PropertyColor* workingPlaneGridColor = new PropertyColor("Grid Color", settings->workingPlaneGridLineColor);
		PropertyBool* workingPlaneGridAutoResolution = new PropertyBool("Automatic Grid Resolution", settings->workingPlaneAutoGridResolution);
		PropertyDouble* workingPlaneGridResolution = new PropertyDouble("Grid Resolution", settings->workingPlaneGridResolution, 0.001, 999999);
		workingPlaneGridResolution->setPrecision(3);
		PropertyInt* workingPlaneGridHightlightStep = new PropertyInt("Highlight Grid Line", settings->workingPlaneHighlightEveryStep, 0, 100);
		PropertyInt* workingPlaneGridLineWidth = new PropertyInt("Grid Line Width", settings->workingPlaneGridLineWidth, 1, 20);
		PropertyInt* workingPlaneGridWideLineWidth = new PropertyInt("Wide Grid Line Width", settings->workingPlaneWideGridLineWidth, 1, 20);

		// Visibility
		workingPlaneSize->setPropertyFlag(Property::IsHidden, settings->workingPlaneAutoSize);
		workingPlaneColor->setPropertyFlag(Property::IsHidden, settings->workingPlaneStyle == settings->workingPlaneStyle_Grid);
		workingPlaneGridColor->setPropertyFlag(Property::IsHidden, settings->workingPlaneStyle == settings->workingPlaneStyle_Plane);
		workingPlaneGridResolution->setPropertyFlag(Property::IsHidden, settings->workingPlaneAutoGridResolution);

		// Add items
		workingPlane->addProperty(workingPlaneGridStyle);
		workingPlane->addProperty(workingPlaneDefaultSize);
		workingPlane->addProperty(workingPlaneAutoSize);
		workingPlane->addProperty(workingPlaneSize);
		workingPlane->addProperty(workingPlaneColor);
		workingPlane->addProperty(workingPlaneGridColor);
		workingPlane->addProperty(workingPlaneGridAutoResolution);
		workingPlane->addProperty(workingPlaneGridResolution);
		workingPlane->addProperty(workingPlaneGridHightlightStep);
		workingPlane->addProperty(workingPlaneGridLineWidth);
		workingPlane->addProperty(workingPlaneGridWideLineWidth);

		config.addRootGroup(workingPlane);
	}
	// Snapping
	{
		PropertyGroup* snapping = new ot::PropertyGroup("Snapping");

		PropertyBool* snapDimensionFlag = new PropertyBool("Dimension Snapping", settings->dimensionSnapping);
		PropertyDouble* snapDimensionValue = new PropertyDouble("Snap Size", settings->snapSize, 0, 99999999);
		PropertyBool* snapAngleFlag = new PropertyBool("Angle Snapping", settings->angleSnapping);
		PropertyDouble* snapAngleValue = new PropertyDouble("Snap Angle", settings->snapAngle, 0, 180);

		snapping->addProperty(snapDimensionFlag);
		snapping->addProperty(snapDimensionValue);
		snapping->addProperty(snapAngleFlag);
		snapping->addProperty(snapAngleValue);

		config.addRootGroup(snapping);
	}
	// Axis cross
	{
		PropertyGroup* axisCross = new ot::PropertyGroup("Axis Cross");
		PropertyColor* axisXColor = new PropertyColor("Color X-Axis", settings->axisXColor);
		PropertyColor* axisYColor = new PropertyColor("Color Y-Axis", settings->axisYColor);
		PropertyColor* axisZColor = new PropertyColor("Color Z-Axis", settings->axisZColor);
		PropertyColor* axisCenterColor = new PropertyColor("Center Point Color", settings->axisCenterColor);
		PropertyInt* axisCenterCrossLineWidth = new PropertyInt("Line Width", settings->axisCenterCrossLineWidth, 1, 50);
		PropertyBool* axisCenterCrossDashLineVisible = new PropertyBool("Negative Visible", settings->axisCenterCrossDashedLineVisible);
		PropertyBool* axisCenterCrossAlwaysFront = new PropertyBool("Keep At Front", settings->axisCenterCrossLineAtFront);
		
		axisCross->addProperty(axisXColor);
		axisCross->addProperty(axisYColor);
		axisCross->addProperty(axisZColor);
		axisCross->addProperty(axisCenterColor);
		axisCross->addProperty(axisCenterCrossLineWidth);
		axisCross->addProperty(axisCenterCrossDashLineVisible);
		axisCross->addProperty(axisCenterCrossAlwaysFront);

		config.addRootGroup(axisCross);
	}
	// ## Geometry ##
	{
		// Data#
		PropertyGroup* geometry = new ot::PropertyGroup("Geometry");
		PropertyDouble* geometrySelectionTransparency = new PropertyDouble("Selection Transparency", settings->geometrySelectionTransparency);
		PropertyColor* geometryHightlightColor = new PropertyColor("Highlight Color", settings->geometryHighlightColor);
		PropertyDouble* geometryHightlightLineWidth = new PropertyDouble("Highlight Line Width", settings->geometryHighlightLineWidth);
		PropertyStringList* geometryEdgeColorMode = new PropertyStringList("Edge Color Mode", settings->geometryEdgeColorMode, std::list<std::string>({ settings->geometryEdgeColorMode_custom, settings->geometryEdgeColorMode_geom, settings->geometryEdgeColorMode_noColor }));
		PropertyColor* geometryEdgeColor = new PropertyColor("Edge Color", settings->geometryEdgeColor);
		PropertyStringList* geometryLightSourceDistance = new PropertyStringList("Light Source Distance", settings->geometryLightSourceDistance, std::list<std::string>({ "Low", "Medium", "High", "Infinite" }));
		PropertyBool* viewBackgroundColorAutomatic = new PropertyBool("Automatic View Background Color", settings->viewBackgroundColorAutomatic);
		PropertyColor* viewBackgroundColor = new PropertyColor("View Background Color", settings->viewBackgroundColor);
		PropertyColor* viewForegroundColor = new PropertyColor("View Foreground Color", settings->viewForegroundColor);
	
		// Visibility
		viewBackgroundColor->setPropertyFlag(Property::IsHidden, settings->viewBackgroundColorAutomatic);
		viewForegroundColor->setPropertyFlag(Property::IsHidden, settings->viewBackgroundColorAutomatic);
		geometryEdgeColor->setPropertyFlag(Property::IsHidden, settings->geometryEdgeColorMode != settings->geometryEdgeColorMode_custom);

		// Add items
		geometry->addProperty(geometrySelectionTransparency);
		geometry->addProperty(geometryHightlightColor);
		geometry->addProperty(geometryHightlightLineWidth);
		geometry->addProperty(new PropertyDouble("Surface Label Scale", settings->surfaceLabelScale,
			ViewerSettings::minSurfaceLabelScale, ViewerSettings::maxSurfaceLabelScale));
		geometry->addProperty(geometryEdgeColorMode);
		geometry->addProperty(geometryEdgeColor);
		geometry->addProperty(geometryLightSourceDistance);
		geometry->addProperty(viewBackgroundColorAutomatic);
		geometry->addProperty(viewBackgroundColor);
		geometry->addProperty(viewForegroundColor);

		config.addRootGroup(geometry);
	}

	// ## Mesh ##
	{
		// Data#
		PropertyGroup* mesh = new ot::PropertyGroup("Mesh");
		PropertyColor* meshEdgeColor = new PropertyColor("Edge Color", settings->meshEdgeColor);

		// Add items
		mesh->addProperty(meshEdgeColor);

		config.addRootGroup(mesh);
	}

	// ## Cutplane ##
	{
		// Data#
		PropertyGroup* cutplane = new ot::PropertyGroup("Cutplane");
		PropertyBool* cutplaneDrawSolidProp = new PropertyBool("Solid Cutplane", settings->cutplaneDrawSolid);
		PropertyBool* cutplaneTextureProp = new PropertyBool("Enable Hatching", settings->cutplaneTexture);
		PropertyBool* cutplaneColorFromObjProp = new PropertyBool("Use Object Color For Cutplane", settings->cutplaneColorFromObject);
		PropertyColor* cutplaneFillColorProp = new PropertyColor("Cutplane Color", settings->cutplaneFillColor);
		PropertyColor* cutplaneOutlineColorProp = new PropertyColor("Cutplane Outline Color", settings->cutplaneOutlineColor);
		PropertyDouble* cutplaneOutlineWidthProp = new PropertyDouble("Cutplane Outline Width", settings->cutplaneOutlineWidth, 0, 99999999);

		// Add items
		cutplane->addProperty(cutplaneDrawSolidProp);
		cutplane->addProperty(cutplaneTextureProp);
		cutplane->addProperty(cutplaneColorFromObjProp);
		cutplane->addProperty(cutplaneFillColorProp);
		cutplane->addProperty(cutplaneOutlineColorProp);
		cutplane->addProperty(cutplaneOutlineWidthProp);

		config.addRootGroup(cutplane);
	}

	// ## Display settings ##
	{
		// Data
		PropertyGroup* display = new ot::PropertyGroup("Display");
		PropertyBool* useDisplayList = new PropertyBool("Enable Display Lists", settings->useDisplayLists);
		useDisplayList->setPropertyTip("Enables the usage of display lists");
		PropertyBool* useVertexBuffers = new PropertyBool("Enable Vertex Buffer", settings->useVertexBufferObjects);
		useVertexBuffers->setPropertyTip("Enables the usage of vertex buffer objects");

		// Add items
		display->addProperty(useDisplayList);
		display->addProperty(useVertexBuffers);

		config.addRootGroup(display);
	}

	return config;
}

void Viewer::addHandler(HandlerBase *handler)
{
	assert(handler != nullptr);
	assert(handler->getNode() != nullptr);

	handlerNode->addChild(handler->getNode());
	handlerList.push_back(handler);
}

void Viewer::removeHandler(HandlerBase *handler)
{
	assert(handler != nullptr);
	assert(handler->getNode() != nullptr);

	handlerList.remove(handler);
	handlerNode->removeChild(handler->getNode());

	if (currentHandler == handler)
	{
		currentHandler = nullptr;
		osgCameraManipulator->setHandleMouseMovement(true);
	}
}

void Viewer::processHoverViewHandlers(osgUtil::LineSegmentIntersector *intersector)
{
	currentHandler = nullptr;

	for (auto item : intersector->getIntersections())
	{
		int nNodes = item.nodePath.size();

		if (nNodes > 0)
		{
			for (int i = nNodes - 1; i >= 0; i--)
			{
				osg::Node *node = item.nodePath[i];

				for (auto handler : handlerList)
				{
					if (node == handler->getNode())
					{
						currentHandler = handler;
						break;
					}
				}

				if (currentHandler != nullptr) break;
			}
		}

		if (currentHandler != nullptr) break;
	}

	for (auto handler : handlerList)
	{
		handler->mouseOver(handler == currentHandler);
	}

	osgCameraManipulator->setHandleMouseMovement(currentHandler == nullptr);
}

bool Viewer::propertyGridValuesChanged(const std::list<const ot::Property*>& _properties)
{
	return model->propertyGridValuesChanged(_properties);
}

void Viewer::enableClipPlane(osg::Vec3d normal, osg::Vec3d point)
{
	clipPlaneNormal = normal;
	clipPlanePoint = point;

	osg::Plane plane(normal, clipPlanePoint);

	osg::ClipPlane *clipPlane = new osg::ClipPlane(0, plane);

	clipNode->addClipPlane(clipPlane);
	clipNode->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::OFF | osg::StateAttribute::OVERRIDE);

	double radius = model->getOSGRootNode()->computeBound().radius();

	createClipPlane(normal, point);
	updateCapGeometry(normal, point, radius);
}

void Viewer::createClipPlane(osg::Vec3d normal, osg::Vec3d point)
{
	osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array(4);
	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(4);
	osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array(4);

	for (int i{ 0 }; i < 4; i++) {
		colors->at(i).set(0.5, 0.5, 0.5, 0.2);
		normals->at(i).set(0.f, 0.f, 1.f);
	}

	double radius = model->getOSGRootNode()->computeBound().radius();

	vertices->at(0).set(-radius, -radius, 0.0);
	vertices->at(1).set(-radius,  radius, 0.0);
	vertices->at(2).set( radius,  radius, 0.0);
	vertices->at(3).set( radius, -radius, 0.0);

	// Create the geometry object to store the data
	osg::ref_ptr<osg::Geometry> newGeometry = new osg::Geometry;

	if (!ViewerSettings::instance()->useDisplayLists)
	{
		newGeometry->setUseDisplayList(false);
		newGeometry->setUseVertexBufferObjects(ViewerSettings::instance()->useVertexBufferObjects);
	}

	// Enable double sided display
	newGeometry->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::OFF | osg::StateAttribute::OVERRIDE);
	newGeometry->getOrCreateStateSet()->setAttributeAndModes(new osg::PolygonMode(osg::PolygonMode::FRONT_AND_BACK, osg::PolygonMode::FILL));

	osg::LightModel *p = new osg::LightModel;
	p->setTwoSided(true);
	newGeometry->getOrCreateStateSet()->setAttributeAndModes(p);

	// Enable polygon offset
	newGeometry->getOrCreateStateSet()->setAttributeAndModes(new osg::PolygonOffset(-1.0f, 1.0f));

	// Now set the vertices, the normal and the colors
	newGeometry->setVertexArray(vertices);

	newGeometry->setNormalArray(normals);
	newGeometry->setNormalBinding(osg::Geometry::BIND_OVERALL);

	newGeometry->setColorArray(colors);
	newGeometry->setColorBinding(osg::Geometry::BIND_OVERALL);

	newGeometry->addPrimitiveSet(new osg::DrawArrays(GL_QUADS, 0, 4));

	// Now create the geometry node and assign the drawable
	osg::Geode * nodePlane = new osg::Geode;
	nodePlane->addDrawable(newGeometry);

	osg::StateSet *ssPlane = nodePlane->getOrCreateStateSet();
	ssPlane->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
	ssPlane->setMode(GL_LINE_SMOOTH, osg::StateAttribute::ON);
	ssPlane->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);
	ssPlane->setMode(GL_CLIP_PLANE0, osg::StateAttribute::OFF | osg::StateAttribute::OVERRIDE);

	osg::ref_ptr<osg::BlendFunc> blendFuncPlane = new osg::BlendFunc;
	blendFuncPlane->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	ssPlane->setAttributeAndModes(blendFuncPlane);
	ssPlane->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

	osg::ref_ptr<osg::Depth> depth = new osg::Depth;
	depth->setWriteMask(false);
	ssPlane->setAttributeAndModes(depth, osg::StateAttribute::ON);
	ssPlane->setMode(GL_DEPTH_TEST, osg::StateAttribute::ON);

	ssPlane->setRenderBinDetails(99, "RenderBin"); // draw after everything else

	clipPlaneTransform = new osg::MatrixTransform();
	clipPlaneTransform->addChild(nodePlane);

	osg::Matrix rotateM = osg::Matrix::rotate(osg::Vec3d(0.0, 0.0, 1.0), normal);
	osg::Matrix rotateT = osg::Matrix::translate(clipPlanePoint);

	clipPlaneTransform->setMatrix(rotateM * rotateT);

	clipNode->addChild(clipPlaneTransform);
}

void Viewer::updateClipPlane(osg::Vec3d normal, osg::Vec3d point)
{
	clipPlaneNormal = normal;
	clipPlanePoint = point;

	osg::Plane plane(normal, clipPlanePoint);

	osg::ClipPlane *clipPlane = new osg::ClipPlane(0, plane);

	clipNode->removeClipPlane((unsigned int) 0);
	clipNode->addClipPlane(clipPlane);

	if (clipPlaneTransform != nullptr)
	{
		osg::Matrix rotateM = osg::Matrix::rotate(osg::Vec3d(0.0, 0.0, 1.0), normal);
		osg::Matrix rotateT = osg::Matrix::translate(clipPlanePoint);

		clipPlaneTransform->setMatrix(rotateM * rotateT);
	}

	double radius = model->getOSGRootNode()->computeBound().radius();

	updateCapGeometry(normal, point, radius);
}

void Viewer::updateCapGeometry(osg::Vec3d normal, osg::Vec3d point, double radius)
{
	assert(getModel() != nullptr);

	getModel()->updateCapGeometry(normal, point, radius);
}

void Viewer::disableClipPlane(void)
{
	hideClipPlaneHandles();

	clipNode->removeClipPlane((unsigned int) 0);
	clipNode->getOrCreateStateSet()->removeMode(GL_CULL_FACE);
	clipNode->removeChild(clipPlaneTransform);

	assert(getModel() != nullptr);
	getModel()->deleteCapGeometry();
}

void Viewer::showClipPlaneHandles(void)
{
	if (clipPlaneManipulator != nullptr) return;

	clipPlaneManipulator = new ClipPlaneManipulator(this, clipPlanePoint, clipPlaneNormal);
}
 
void Viewer::hideClipPlaneHandles(void)
{
	if (clipPlaneManipulator != nullptr)
	{
		delete clipPlaneManipulator;
		clipPlaneManipulator = nullptr;
	}
}

void Viewer::updateDisplaySettings(osg::Node *node)
{
	osg::Group *groupNode = dynamic_cast<osg::Group *>(node);
	osg::Geometry *geometryNode = dynamic_cast<osg::Geometry *>(node);

	if (geometryNode != nullptr)
	{
		if (!ViewerSettings::instance()->useDisplayLists)
		{
			geometryNode->setUseDisplayList(false);
			geometryNode->setUseVertexBufferObjects(ViewerSettings::instance()->useVertexBufferObjects);
		}
		else
		{
			geometryNode->setUseDisplayList(true);
			geometryNode->setUseVertexBufferObjects(false);
			geometryNode->dirtyGLObjects();
		}
	}

	if (groupNode != nullptr)
	{
		// Traverse the children
		for (unsigned int index = 0; index < groupNode->getNumChildren(); index++)
		{
			updateDisplaySettings(groupNode->getChild(index));
		}
	}
}

void Viewer::setCursorText(const std::string& text)
{
	if (text == cursorText) return;
	cursorText = text;

	if (osgOverlayCamera == nullptr) return;

	while (osgOverlayCamera->removeChild(cursorTextNode));

	cursorTextNode = nullptr;
	mouseCursorBox = nullptr;

	if (!text.empty())
	{
		cursorTextNode = new osg::Geode;

		osg::ref_ptr<osg::BlendFunc> blendFunc = new osg::BlendFunc;
		blendFunc->setFunction(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		const int textHeight = 15;

		float centerX = mouseCursorX / scaleWidth;
		float centerY = this->height() - mouseCursorY / scaleHeight - 1.3 * textHeight;

		mouseCursorText = createText(osg::Vec2(centerX, centerY), osg::Vec4(0.0, 0.0, 0.0, 1.0), text, 1.0f * textHeight);

		osg::BoundingBox textBox = mouseCursorText->computeBoundingBox();

		mouseCursorBox = new osg::ShapeDrawable;
		mouseCursorBox->setShape(new osg::Box(osg::Vec3(centerX, centerY, -1.0), 1.2 * (textBox.xMax() - textBox.xMin()), 1.2 * textHeight, 0.0));
		mouseCursorBox->setColor(osg::Vec4(1.0, 1.0, 1.0, 0.6));

		cursorTextNode->addDrawable(mouseCursorBox);
		cursorTextNode->addDrawable(mouseCursorText);
		cursorTextNode->getOrCreateStateSet()->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
		cursorTextNode->getOrCreateStateSet()->setAttributeAndModes(blendFunc);

		osgOverlayCamera->addChild(cursorTextNode);

		refresh();
	}
}

double Viewer::snapDimension(double value)
{
	ViewerSettings* settings = ViewerSettings::instance();

	if (!settings->dimensionSnapping) return value;

	if (settings->snapSize <= 0.0) return value;

	if (value >= 0.0)
	{
		return (int)(value / settings->snapSize + 0.5) * settings->snapSize;
	}
	else
	{
		return (int)(value / settings->snapSize - 0.5) * settings->snapSize;
	}

	return value;
}

double Viewer::snapAngle(double value)
{
	ViewerSettings* settings = ViewerSettings::instance();

	if (!settings->angleSnapping) return value;

	if (settings->snapAngle <= 0.0) return value;

	if (value >= 0.0)
	{
		return (int)(value / settings->snapAngle + 0.5) * settings->snapAngle;
	}
	else
	{
		return (int)(value / settings->snapAngle - 0.5) * settings->snapAngle;
	}

	return value;
}

void Viewer::setActiveColorRamp(ColorRamp* activeColorRamp)
{
	if (osgOverlayCamera == nullptr) return;

	// Remove any current color ramp
	while (osgOverlayCamera->removeChild(overlayColorRampNode));

	if (activeColorRamp == nullptr)
	{
		currentColorRamp.setActive(false);
		return;
	}

	if (&currentColorRamp != activeColorRamp)
	{
		// We are getting a new color ramp
		currentColorRamp = *activeColorRamp;
	}

	if (!activeColorRamp->isActive()) return;

	// Determine color ramp properties
	int numberSegments = activeColorRamp->getValues().size() - 1;
	if (numberSegments < 1) return;

	float widthBox = 120.0f;
	float heightBox = 300.0f;
	float barWidth = 45.0f;
	float labelOffset = 5.0f;
	int precision = 3;
	float maxTextHeight = 15.0f;
	float minTextHeight = 12.0f;

	osg::Vec3 origin(1.0 * this->width() - widthBox, 1.0 * this->height() - heightBox - 60.0, 0.0);

	// Create the new color ramp node
	overlayColorRampNode = new osg::Geode;

	osg::StateSet* ss = overlayColorRampNode->getOrCreateStateSet();
	ss->setMode(GL_LIGHTING, osg::StateAttribute::OFF);

	// Add the color bar to the node
	float segmentHeight = heightBox / numberSegments;

	for (std::size_t i = 0; i < numberSegments; ++i)
	{
		osg::Vec3 bl = origin + osg::Vec3(0.0f, static_cast<float>(i) * segmentHeight, 0.0f);

		osg::Vec4 color(activeColorRamp->getColorR()[i], activeColorRamp->getColorG()[i], activeColorRamp->getColorB()[i], 1.0);

		overlayColorRampNode->addDrawable(createFilledRect(bl, barWidth, segmentHeight, color));
	}

	// Add the text to the node
	float textHeight = segmentHeight / 2.0f;

	int tickInterval = 1;
	if (textHeight < minTextHeight)
	{
		// Determine how many labels need to be skipped
		int maxNumberTextLines = (int)(heightBox / minTextHeight / 2.0f);
		tickInterval = ceil(1.0f * activeColorRamp->getValues().size() / maxNumberTextLines);
	}

	textHeight = segmentHeight / 2.0f * tickInterval;
	if (textHeight > maxTextHeight) textHeight = maxTextHeight;

	int numberOfTicksBothSides = ((activeColorRamp->getValues().size() - 1) / tickInterval + 1) / 2;

	bool showCenterLabel = (2 * numberOfTicksBothSides * tickInterval < activeColorRamp->getValues().size());

	osg::Vec4 textColor(overlayTextColor[0], overlayTextColor[1], overlayTextColor[2], 1.0);

	// Lower half of the label set
	for (std::size_t i = 0; i < numberOfTicksBothSides; i++)
	{
		float y = origin.y() + static_cast<float>(i * tickInterval) * segmentHeight;
		osg::Vec2 textPos(origin.x() - labelOffset, y);

		overlayColorRampNode->addDrawable(createText(textPos, textColor, formatValue(activeColorRamp->getValues()[i * tickInterval], precision), textHeight, osgText::TextBase::AlignmentType::RIGHT_CENTER));
	}

	// Upper half of the label set
	for (std::size_t i = 0; i < numberOfTicksBothSides; i++)
	{
		int index = activeColorRamp->getValues().size() - 1 - i * tickInterval;
		float y = origin.y() + static_cast<float>(index) * segmentHeight;
		osg::Vec2 textPos(origin.x() - labelOffset, y);

		overlayColorRampNode->addDrawable(createText(textPos, textColor, formatValue(activeColorRamp->getValues()[index], precision), textHeight, osgText::TextBase::AlignmentType::RIGHT_CENTER));
	}

	// Center label if necessary
	if (showCenterLabel)
	{
		float y = origin.y() + heightBox / 2.0f;
		osg::Vec2 textPos(origin.x() - labelOffset, y);

		double centerValue = 0.0;
		if ((activeColorRamp->getValues().size() / 2) * 2 == activeColorRamp->getValues().size())
		{
			// Even number of samples -> we need to take the average of the middle segement
			centerValue = 0.5 * (activeColorRamp->getValues()[activeColorRamp->getValues().size() / 2] + activeColorRamp->getValues()[activeColorRamp->getValues().size() / 2 - 1]);
		}
		else
		{
			// Odd number  of samples -> we can take the value of the middle segment
			centerValue = activeColorRamp->getValues()[activeColorRamp->getValues().size() / 2];
		}

		overlayColorRampNode->addDrawable(createText(textPos, textColor, formatValue(centerValue, precision), textHeight, osgText::TextBase::AlignmentType::RIGHT_CENTER));
	}

	// Add the label to the node
	if (!activeColorRamp->getLabel().empty())
	{
		overlayColorRampNode->addDrawable(createText(osg::Vec2(origin.x() + barWidth / 2.0f, origin.y() + heightBox + 2.0f * labelOffset), textColor, activeColorRamp->getLabel(), maxTextHeight, osgText::TextBase::AlignmentType::CENTER_BOTTOM));
	}

	// Add a transparent box around the color ramp
	const osg::BoundingBox bb = overlayColorRampNode->getBoundingBox();
	double dx = 0.1 * (bb.xMax() - bb.xMin());
	double dy = dx;
	osg::Vec4 backgroundColor = osgViewer->getCamera()->getClearColor();
	backgroundColor.a() = 0.5f;
	osg::Geometry* backgroundGeometry = createFilledRect(osg::Vec3(bb.xMin() - dx, bb.yMin() - dy, -1.0), bb.xMax() - bb.xMin() + 2 * dx, bb.yMax() - bb.yMin() + 2 * dy, backgroundColor);
	osg::StateSet* bgss = backgroundGeometry->getOrCreateStateSet();
	bgss->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA), osg::StateAttribute::ON);
	bgss->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
	bgss->setMode(GL_LIGHTING, osg::StateAttribute::OFF);

	overlayColorRampNode->addDrawable(backgroundGeometry);

	// Add the node to the scene
	osgOverlayCamera->addChild(overlayColorRampNode);
}

bool Viewer::requestVisualizationIfNeeded(ot::UID _modelEntityID)
{
	OTAssertNullptr(model);
	SceneNodeBase* node = model->getSceneNodeByEntityID(_modelEntityID);
	if (node)
	{
		return node->requestVisualizationIfNeeded();
	}
	else
	{
		return false;
	}
}

osg::Geometry* Viewer::createFilledRect(const osg::Vec3& bottomLeft, float width, float height, const osg::Vec4& color)
{
	auto* geom = new osg::Geometry();

	auto* verts = new osg::Vec3Array();
	verts->push_back(bottomLeft);                                      // 0 bottom left
	verts->push_back(bottomLeft + osg::Vec3(width, 0.0f, 0.0f));      // 1 bottom right
	verts->push_back(bottomLeft + osg::Vec3(width, height, 0.0f));    // 2 top right
	verts->push_back(bottomLeft + osg::Vec3(0.0f, height, 0.0f));     // 3 top left
	geom->setVertexArray(verts);

	auto* cols = new osg::Vec4Array();
	cols->push_back(color);
	geom->setColorArray(cols, osg::Array::BIND_OVERALL);

	geom->addPrimitiveSet(new osg::DrawArrays(GL_QUADS, 0, 4));

	return geom;
}

std::string Viewer::formatValue(double v, int precision)
{
	std::ostringstream os;
	os << std::setprecision(precision) << std::defaultfloat << v;
	return os.str();
}

osg::Geometry* Viewer::createRectOutline(const osg::Vec3& bottomLeft, float width, float height, const osg::Vec4& color)
{
	auto* geom = new osg::Geometry();

	auto* verts = new osg::Vec3Array();
	verts->push_back(bottomLeft);
	verts->push_back(bottomLeft + osg::Vec3(width, 0.0f, 0.0f));
	verts->push_back(bottomLeft + osg::Vec3(width, height, 0.0f));
	verts->push_back(bottomLeft + osg::Vec3(0.0f, height, 0.0f));
	geom->setVertexArray(verts);

	auto* cols = new osg::Vec4Array();
	cols->push_back(color);
	geom->setColorArray(cols, osg::Array::BIND_OVERALL);

	geom->addPrimitiveSet(new osg::DrawArrays(GL_LINE_LOOP, 0, 4));

	return geom;
}
