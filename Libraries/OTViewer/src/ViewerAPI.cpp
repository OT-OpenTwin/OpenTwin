// @otlicense
// File: ViewerAPI.cpp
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
#include "OTCore/Logging/Logger.h"
#include "OTCore/Variable/VariableToStringConverter.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityBase.h"
#include "OTViewer/Viewer.h"
#include "OTViewer/ViewerAPI.h"
#include "OTViewer/ViewerView.h"
#include "OTViewer/Rubberband.h"
#include "OTViewer/GlobalModel.h"
#include "OTViewer/Node/SceneNodeVTK.h"
#include "OTViewer/FrontendAPI.h"
#include "OTViewer/PlotManager.h"
#include "OTViewer/ViewerToolBar.h"
#include "OTViewer/GlobalFontPath.h"
#include "OTViewer/PlotManagerView.h"
#include "OTViewer/Debugging/ViewerDebug.h"

namespace ViewerAPI
{
	namespace intern
	{
		class OsgModelManager
		{
			OT_DECL_STATICONLY(OsgModelManager)
		public:
			static std::map<ot::UID, Model*>& uidToModelMap()
			{
				static std::map<ot::UID, Model*> g_instance;
				return g_instance;
			}

			static ot::UID& modelCount()
			{
				static ot::UID g_instance;
				return g_instance;
			}
		};

		class ViewerManager
		{
			OT_DECL_STATICONLY(ViewerManager)
		public:
			static std::map<ot::UID, ot::ViewerView*>& uidToViewerMap()
			{
				static std::map<ot::UID, ot::ViewerView*> g_instance;
				return g_instance;
			}

			static ot::UID& viewerCount()
			{
				static ot::UID g_instance;
				return g_instance;
			}
		};
	}
}

void ViewerAPI::setFontPath(const std::string& _fontPath)
{
	GlobalFontPath::instance() = _fontPath;
}

void ViewerAPI::setFrontendAPI(FrontendAPI* _api)
{
	FrontendAPI::setInstance(_api);
}

void ViewerAPI::getDebugInformation(ot::JsonObject& _object, ot::JsonAllocator& _allocator)
{
	ot::JsonArray modelArr;
	for (const auto& it : intern::OsgModelManager::uidToModelMap())
	{
		ot::JsonObject modelObj;
		it.second->getDebugInformation(modelObj, _allocator);
		modelArr.PushBack(modelObj, _allocator);
	}
	_object.AddMember("Models", modelArr, _allocator);

	ot::JsonArray viewerArr;
	for (const auto& it : intern::ViewerManager::uidToViewerMap())
	{
		ot::JsonObject viewerObj;
		it.second->getViewer()->getDebugInformation(viewerObj, _allocator);
		viewerArr.PushBack(viewerObj, _allocator);
	}
	_object.AddMember("Viewers", viewerArr, _allocator);
}

ot::UID ViewerAPI::createModel()
{
	intern::OsgModelManager::modelCount()++;

	Model* model = new Model;
	intern::OsgModelManager::uidToModelMap()[intern::OsgModelManager::modelCount()] = model;
	model->setID(intern::OsgModelManager::modelCount());

	if (FrontendAPI::instance() != nullptr)
	{
		FrontendAPI::instance()->createTree();
	}

	return intern::OsgModelManager::modelCount();
}

void ViewerAPI::activateModel(ot::UID osgModelID)
{
	Model* newActiveModel = intern::OsgModelManager::uidToModelMap()[osgModelID];
	if (newActiveModel == GlobalModel::instance()) return;

	if (GlobalModel::instance() != nullptr) GlobalModel::instance()->deactivateModel();
	newActiveModel->activateModel();

	GlobalModel::setInstance(newActiveModel);
}

void ViewerAPI::deactivateCurrentlyActiveModel()
{
	if (GlobalModel::instance() != nullptr)
	{
		GlobalModel::instance()->deactivateModel();
	}

	GlobalModel::setInstance(nullptr);
}

void ViewerAPI::deleteModel(ot::UID osgModelID)
{
	auto modelIt = intern::OsgModelManager::uidToModelMap().find(osgModelID);
	if (modelIt == intern::OsgModelManager::uidToModelMap().end())
	{
		throw std::exception("The specified model does not exist");
	}

	FrontendAPI* frontend = FrontendAPI::instance();
	OTAssertNullptr(frontend);

	Model* model = modelIt->second;
	intern::OsgModelManager::uidToModelMap().erase(modelIt);

	// Make sure that the to be deleted model is no longer active
	if (model == GlobalModel::instance())
	{
		GlobalModel::setInstance(nullptr);
	}

	// Get all viewers and delete them
	std::list<Viewer*> viewerList = model->getViewerList();

	for (auto viewer : viewerList)
	{
		OT_VIEWER_DBG_PTR(viewer, "Deleting viewer with ID " + std::to_string(viewer->getViewerID()));

		delete viewer;
		viewer = nullptr;
	}

	// Delete the model
	delete model;
	model = nullptr;
}

ot::UID ViewerAPI::getActiveDataModel()
{
	if (GlobalModel::instance() == nullptr) return 0;

	return GlobalModel::instance()->getDataModel();
}

ot::UID ViewerAPI::getActiveViewerModel()
{
	if (GlobalModel::instance() == nullptr) return 0;

	return GlobalModel::instance()->getID();
}

ot::UID ViewerAPI::createViewer(ot::UID osgModelID, double scaleWidth, double scaleHeight, int backgroundR, int backgroundG, int backgroundB, int overlayTextR, int overlayTextG, int overlayTextB, QWidget* _parent)
{
	intern::ViewerManager::viewerCount()++;

	ot::ViewerView* viewer = new ot::ViewerView(osgModelID, intern::ViewerManager::viewerCount(), scaleWidth, scaleHeight, backgroundR, backgroundG, backgroundB, overlayTextR, overlayTextG, overlayTextB, _parent);
	intern::ViewerManager::uidToViewerMap()[intern::ViewerManager::viewerCount()] = viewer;

	return intern::ViewerManager::viewerCount();
}

void ViewerAPI::viewerDestroyed(ot::UID _viewerID)
{
	auto viewerIt = intern::ViewerManager::uidToViewerMap().find(_viewerID);
	if (viewerIt != intern::ViewerManager::uidToViewerMap().end())
	{
		intern::ViewerManager::uidToViewerMap().erase(viewerIt);
	}
	FrontendAPI* ui = FrontendAPI::instance();
	if (ui)
	{
		ui->viewerDestroyed(_viewerID);
	}
}

ot::WidgetView* ViewerAPI::getViewerWidget(ot::UID viewerID)
{
	try
	{
		ot::WidgetView* viewer = intern::ViewerManager::uidToViewerMap().at(viewerID);

		return viewer;
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified viewer does not exist");
	}

	return nullptr;
}

void ViewerAPI::resetAllViews3D(ot::UID osgModelID)
{
	getModelFromID(osgModelID)->resetAllViews3D();
}

void ViewerAPI::refreshAllViews(ot::UID osgModelID)
{
	getModelFromID(osgModelID)->refreshAllViews();
}

void ViewerAPI::updateSurfaceLabelScale(ot::UID osgModelID)
{
	Model* model = getModelFromID(osgModelID);
	model->updateSurfaceLabelScale();
	model->refreshAllViews();
}

void ViewerAPI::clearSelection(ot::UID osgModelID)
{
	getModelFromID(osgModelID)->clearSelection();
}

void ViewerAPI::refreshSelection(ot::UID osgModelID)
{
	getModelFromID(osgModelID)->refreshSelection();
}

void ViewerAPI::selectObject(ot::UID osgModelID, const std::string& name)
{
	getModelFromID(osgModelID)->selectObject(name);
}

void ViewerAPI::selectObject(ot::UID osgModelID, ot::UID enttiyID)
{
	getModelFromID(osgModelID)->selectObject(enttiyID);
}

void ViewerAPI::selectObjects(ot::UID osgModelID, const std::list<ot::UID>& enttiyIDList)
{
	getModelFromID(osgModelID)->selectObjects(enttiyIDList);
}

void ViewerAPI::setTreeStateRecording(ot::UID osgModelID, bool flag)
{
	getModelFromID(osgModelID)->setTreeStateRecording(flag);
}

void ViewerAPI::freeze3DView(unsigned long long osgModelID, bool flag)
{
	getModelFromID(osgModelID)->freeze3DView(flag);
}

void ViewerAPI::addNodeFromFacetData(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, double _surfaceColorRGB[3], double _edgeColorRGB[3], bool _backFaceCulling,
	double _offsetFactor, std::vector<Geometry::Node>& _nodes, std::list<Geometry::Triangle>& _triangles, std::list<Geometry::Edge>& _edges, std::map<ot::UID, std::string>& _faceNameMap, std::string& _errors,
	bool _manageParentVisibility, bool _manageChildVisibility, bool _showWhenSelected)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addNodeFromFacetData(_treeItem, false, _surfaceColorRGB, _edgeColorRGB, _backFaceCulling, _offsetFactor, _nodes, _triangles, _edges, _faceNameMap,
			_errors, _manageParentVisibility, _manageChildVisibility, _showWhenSelected);
		cancelAllRubberbands(_osgModelID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addNodeFromFacetDataBase(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, double _surfaceColorRGB[3], double _edgeColorRGB[3], const std::string& _materialType, const std::string& _textureType, bool _reflective, bool _backFaceCulling,
	double _offsetFactor, const std::string& _projectName, ot::UID _dataEntityID, ot::UID _dataEntityVersion,
	bool _manageParentVisibility, bool _manageChildVisibility, bool _showWhenSelected, std::vector<double>& _transformation,
	const std::string& _textString, const std::vector<double>& _textPosition, const std::vector<double>& _textNormal, const std::vector<double>& _textDirU)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addNodeFromFacetDataBase(_treeItem, _isHidden, _surfaceColorRGB, _edgeColorRGB, _materialType, _textureType, _reflective, _backFaceCulling, _offsetFactor,
			_projectName, _dataEntityID, _dataEntityVersion, _manageParentVisibility, _manageChildVisibility, _showWhenSelected, _transformation,
			_textString, _textPosition, _textNormal, _textDirU);
		cancelAllRubberbands(_osgModelID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationContainerNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, const ot::VisualisationTypes& _visualisationTypes, bool _requiresGlobalTransformationMatrix)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationContainerNode(_treeItem, _visualisationTypes, _requiresGlobalTransformationMatrix);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addCoordinateSystemNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, const ot::VisualisationTypes& _visualisationTypes, std::vector<double>& coordinateSettings, bool isActive)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addCoordinateSystemNode(_treeItem, _visualisationTypes, coordinateSettings, isActive);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::updateCoordinateSystemNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, std::vector<double>& coordinateSettings, bool isActive)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->updateCoordinateSystemNode(_treeItem, coordinateSettings, isActive);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, ot::VisualisationTypes _visualisationTypes)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addSceneNode(_treeItem, _visualisationTypes);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVTKNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, const std::string& _projectName, ot::UID _dataEntityID, ot::UID _dataEntityVersion, const std::string& colorRampData)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVTKNode(_treeItem, _isHidden, _projectName, _dataEntityID, _dataEntityVersion, colorRampData);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::setPlotLoading(ot::UID _entityID, bool _loading)
{
	if (auto model = GlobalModel::instance())
	{
		if (auto plot = dynamic_cast<SceneNodeVTK*>(model->getSceneNodeByEntityID(_entityID)))
		{
			plot->setPlotLoading(_loading && plot->isVisible());
		}
	}
}

void ViewerAPI::updateVTKNode(ot::UID _osgModelID, ot::UID _entityID, const std::string& _projectName, ot::UID _dataEntityID, ot::UID _dataEntityVersion, const std::string& colorRampData)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->updateVTKNode(_entityID, _projectName, _dataEntityID, _dataEntityVersion, colorRampData);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationAnnotationNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem,
	bool _isHidden, const double _edgeColorRGB[3],
	const std::vector<std::array<double, 3>>& _points,
	const std::vector<std::array<double, 3>>& _pointsRgb,
	const std::vector<std::array<double, 3>>& _triangleP1,
	const std::vector<std::array<double, 3>>& _triangleP2,
	const std::vector<std::array<double, 3>>& _triangleP3,
	const std::vector<std::array<double, 3>>& _triangleRgb)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationAnnotationNode(_treeItem, _isHidden, _edgeColorRGB, _points, _pointsRgb, _triangleP1, _triangleP2, _triangleP3, _triangleRgb);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationAnnotationNodeDataBase(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, const std::string& _projectName, ot::UID _dataEntityID, ot::UID _dataEntityVersion)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationAnnotationNodeDataBase(_treeItem, _isHidden, _projectName, _dataEntityID, _dataEntityVersion);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationMeshNodeFromFacetDataBase(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, double _edgeColorRGB[3], bool _displayTetEdges, const std::string& _projectName, ot::UID _dataEntityID, ot::UID _dataEntityVersion)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationMeshNodeFromFacetDataBase(_treeItem, _edgeColorRGB, _displayTetEdges, _projectName, _dataEntityID, _dataEntityVersion);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationCartesianMeshNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, double _edgeColorRGB[3], double _meshLineColorRGB[3], bool _showMeshLines, const std::vector<double>& _meshCoordsX, const std::vector<double>& _meshCoordsY, const std::vector<double>& _meshCoordsZ,
	const std::string& _projectName, ot::UID _faceListEntityID, ot::UID _faceListEntityVersion, ot::UID _nodeListEntityID, ot::UID _nodeListEntityVersion)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationCartesianMeshNode(_treeItem, _isHidden, _edgeColorRGB, _meshLineColorRGB, _showMeshLines, _meshCoordsX, _meshCoordsY, _meshCoordsZ, _projectName, _faceListEntityID, _faceListEntityVersion, _nodeListEntityID, _nodeListEntityVersion);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::visualizationCartesianMeshNodeShowLines(ot::UID osgModelID, unsigned long long modelEntityID, bool showMeshLines)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->visualizationCartesianMeshNodeShowLines(modelEntityID, showMeshLines);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::visualizationTetMeshNodeTetEdges(ot::UID osgModelID, unsigned long long modelEntityID, bool displayTetEdges)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->visualizationTetMeshNodeTetEdges(modelEntityID, displayTetEdges);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::notifySceneNodeAboutViewChange(ot::UID osgModelID, const std::string& _sceneNodeName, const ot::ViewChangedState& _state, const ot::WidgetViewBase::ViewType& _viewType)
{
	try
	{
		Model* model = nullptr;
		if (osgModelID == -1)
		{
			model = GlobalModel::instance();
		}
		else
		{
			model = intern::OsgModelManager::uidToModelMap().at(osgModelID);
		}

		if (model)
		{
			model->notifySceneNodeAboutViewChange(_sceneNodeName, _state, _viewType);
		}
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationCartesianMeshItemNode(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, const std::vector<int>& _facesList, double _color[3])
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationCartesianMeshItemNode(_treeItem, _isHidden, _facesList, _color);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::addVisualizationMeshItemNodeFromFacetDataBase(ot::UID _osgModelID, const ot::EntityTreeItem& _treeItem, bool _isHidden, const std::string& _projectName, ot::UID _tetEdgesID, ot::UID _tetEdgesVersion)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(_osgModelID);

		model->addVisualizationMeshItemNodeFromFacetDataBase(_treeItem, _isHidden, _projectName, _tetEdgesID, _tetEdgesVersion);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}


void ViewerAPI::updateObjectColor(ot::UID osgModelID, unsigned long long modelEntityID, double surfaceColorRGB[3], double edgeColorRGB[3], const std::string& materialType, const std::string& textureType, bool reflective)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->updateObjectColor(modelEntityID, surfaceColorRGB, edgeColorRGB, materialType, textureType, reflective);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::updateMeshColor(ot::UID osgModelID, unsigned long long modelEntityID, double colorRGB[3])
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->updateMeshColor(modelEntityID, colorRGB);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::updateObjectFacetsFromDataBase(ot::UID osgModelID, unsigned long long modelEntityID, unsigned long long entityID, unsigned long long entityVersion)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->updateObjectFacetsFromDataBase(modelEntityID, entityID, entityVersion);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::setClearColor(ot::UID viewerID, int backgroundR, int backgroundG, int backgroundB, int overlayTextR, int overlayTextG, int overlayTextB)
{
	ot::ViewerView* v = intern::ViewerManager::uidToViewerMap()[viewerID];
	if (v != nullptr)
	{
		v->getViewer()->setClearColorAutomatic(backgroundR, backgroundG, backgroundB, overlayTextR, overlayTextG, overlayTextB);
	}
}

Model* ViewerAPI::getModelFromID(ot::UID osgModelID)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);
		return model;
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}

	return nullptr;
}

ot::SelectionHandlingResult ViewerAPI::setSelectedTreeItems(const ot::SelectionData& _selectionData, std::list<unsigned long long>& _selectedModelItems, std::list<unsigned long long>& _selectedVisibleModelItems)
{
	ot::SelectionHandlingResult result;

	Model* model = GlobalModel::instance();

	if (model)
	{
		result = model->setSelectedTreeItems(_selectionData, _selectedModelItems, _selectedVisibleModelItems);
	}

	return result;
}

void ViewerAPI::executeAction(ot::UID _buttonID)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->executeAction(_buttonID);
}

void ViewerAPI::setHoverTreeItem(ot::UID hoverItemID)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->setHoverTreeItem(hoverItemID);
}

void ViewerAPI::setEntityName(unsigned long long _modelEntityID, const std::string& _newName)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->setEntityName(_modelEntityID, _newName);
}

std::string ViewerAPI::getEntityName(ot::UID _modelEntityID)
{
	if (GlobalModel::instance() == nullptr)
	{
		return "";
	}

	return GlobalModel::instance()->getEntityName(_modelEntityID);
}

ot::UID ViewerAPI::getEntityID(const std::string& _entityName)
{
	if (GlobalModel::instance() == nullptr)
	{
		return ot::invalidUID;
	}

	return GlobalModel::instance()->getEntityID(_entityName);
}

void ViewerAPI::renameEntityPath(const std::string& oldPath, const std::string& newPath)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->renameEntityPath(oldPath, newPath);
}

void ViewerAPI::setDataModel(ot::UID osgModelID, ot::UID dataModelID)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->setDataModel(dataModelID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::getSelectedModelEntityIDs(std::list<unsigned long long>& selected)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->getSelectedModelEntityIDs(selected);
}

void ViewerAPI::getSelectedVisibleModelEntityIDs(std::list<unsigned long long>& selected)
{
	if (GlobalModel::instance() == nullptr) return;

	GlobalModel::instance()->getSelectedVisibleModelEntityIDs(selected);
}

ot::UID ViewerAPI::getModelEntityIDFromTreeID(ot::UID uid)
{
	if (GlobalModel::instance() == nullptr) return 0;

	return GlobalModel::instance()->getModelEntityIDFromTreeID(uid);
}

ot::UID ViewerAPI::getTreeIDFromModelEntityID(ot::UID modelID)
{
	if (GlobalModel::instance() == nullptr) return 0;

	return GlobalModel::instance()->getTreeIDFromModelID(modelID);
}

ot::EntityTreeItem ViewerAPI::getEntityTreeItem(ot::UID _modelEntityID)
{
	if (GlobalModel::instance() == nullptr)
	{
		OT_LOG_E("Modl not created yet");
		return ot::EntityTreeItem();
	}
	else
	{
		auto node = GlobalModel::instance()->getSceneNodeByEntityID(_modelEntityID);
		if (!node)
		{
			OT_LOG_W("Scene node not found { \"EntityID\": " + std::to_string(_modelEntityID) + " }");
			return ot::EntityTreeItem();
		}
		else
		{
			return node->getTreeItem();
		}
	}
}

void ViewerAPI::removeShapes(ot::UID osgModelID, std::list<unsigned long long> modelEntityID)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->removeShapes(modelEntityID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::setShapeVisibility(ot::UID osgModelID, std::list<unsigned long long> visibleID, std::list<unsigned long long> hiddenID)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->setShapeVisibility(visibleID, hiddenID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::hideEntities(ot::UID osgModelID, std::list<unsigned long long> hiddenID)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->hideEntities(hiddenID);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::showBranch(ot::UID osgModelID, const std::string& branchName)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->showBranch(branchName);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::hideBranch(ot::UID osgModelID, const std::string& branchName)
{
	try
	{
		Model* model = intern::OsgModelManager::uidToModelMap().at(osgModelID);

		model->hideBranch(branchName);
	}
	catch (std::out_of_range)
	{
		throw std::exception("The specified model does not exist");
	}
}

void ViewerAPI::enterEntitySelectionMode(ot::UID osgModelID, ot::serviceID_t replyTo, const std::string& selectionType, bool allowMultipleSelection, const std::string& selectionFilter, const std::string& selectionAction, const std::string& selectionMessage,
	std::list<std::string>& optionNames, std::list<std::string>& optionValues)
{
	getModelFromID(osgModelID)->enterEntitySelectionMode(replyTo, selectionType, allowMultipleSelection, selectionFilter, selectionAction, selectionMessage, optionNames, optionValues);
}

void ViewerAPI::setDataBaseConnection(const std::string& databaseURL, const std::string& userName, const std::string& password)
{

	DataBase::instance().setDataBaseServerURL(databaseURL);
	DataBase::instance().setUserCredentials(userName, password);
}

void ViewerAPI::prefetchDocumentsFromStorage(const std::string& projectName, std::list<std::pair<unsigned long long, unsigned long long>>& prefetchIDs)
{
	DataBase::instance().prefetchDocumentsFromStorage(prefetchIDs);
}

void ViewerAPI::setTabNames(ot::UID _viewerID, const std::string& _osgViewTabName, const std::string& _versionGraphTabName)
{
	ot::ViewerView* v = intern::ViewerManager::uidToViewerMap()[_viewerID];
	if (v != nullptr)
	{
		v->getViewer()->setTabNames(_osgViewTabName, _versionGraphTabName);
	}
}

bool ViewerAPI::requestVisualizationIfNeeded(ot::UID _viewerID, ot::UID _modelEntityID)
{
	ot::ViewerView* v = intern::ViewerManager::uidToViewerMap()[_viewerID];
	if (v != nullptr)
	{
		return v->getViewer()->requestVisualizationIfNeeded(_modelEntityID);
	}
	else
	{
		return false;
	}
}

void ViewerAPI::viewerTabChanged(const ot::WidgetViewBase& _viewInfo)
{
	if (GlobalModel::instance() != nullptr)
	{
		GlobalModel::instance()->viewerTabChanged(_viewInfo);
	}
}

void ViewerAPI::loadNextDataChunk(const std::string& _entityName, ot::WidgetViewBase::ViewType _type, size_t _nextChunkStartIndex)
{
	if (GlobalModel::instance() != nullptr)
	{
		GlobalModel::instance()->loadNextDataChunk(_entityName, _type, _nextChunkStartIndex);
	}
}

void ViewerAPI::loadRemainingData(const std::string& _entityName, ot::WidgetViewBase::ViewType _type, size_t _nextChunkStartIndex)
{
	if (GlobalModel::instance() != nullptr)
	{
		GlobalModel::instance()->loadRemainingData(_entityName, _type, _nextChunkStartIndex);
	}
}

void ViewerAPI::viewDataModifiedChanged(const std::string& _entityName, ot::WidgetViewBase::ViewType _type, bool _isModified)
{
	ViewerToolBar::instance().viewDataModifiedHasChanged(_type, _isModified);
}

void ViewerAPI::shortcutActivated(const std::string& _keySequence)
{
	if (GlobalModel::instance() != nullptr)
	{

	}
}

void ViewerAPI::createRubberband(ot::UID _viewerID, ot::serviceID_t _senderId, std::string& _note, const std::string& _configurationJson)
{
	auto viewer = intern::ViewerManager::uidToViewerMap().find(_viewerID);
	if (viewer == intern::ViewerManager::uidToViewerMap().end())
	{
		assert(0);
		return;
	}

	Rubberband* rubberband = viewer->second->getViewer()->getRubberband();
	if (rubberband)
	{
		viewer->second->getViewer()->cancelRubberband();
	}

	viewer->second->getViewer()->createRubberband(_senderId, _note, _configurationJson);
}

void ViewerAPI::cancelAllRubberbands(ot::UID osgModelID)
{
	Model* model = intern::OsgModelManager::uidToModelMap()[osgModelID];
	if (model == nullptr) return;

	// Get all viewers and delete the rubberbands
	std::list<Viewer*> viewerList = model->getViewerList();

	for (auto viewer : viewerList)
	{
		viewer->cancelRubberband();
	}
}

void ViewerAPI::settingsItemChanged(ot::UID _viewerID, const ot::Property* _item)
{
	auto viewer = intern::ViewerManager::uidToViewerMap().find(_viewerID);
	if (viewer == intern::ViewerManager::uidToViewerMap().end())
	{
		assert(0);
		return;
	}
	viewer->second->getViewer()->settingsItemChanged(_item);
}

bool ViewerAPI::propertyGridValuesChanged(ot::UID _viewerID, const std::list<const ot::Property*> _properties)
{
	auto viewer = intern::ViewerManager::uidToViewerMap().find(_viewerID);
	if (viewer == intern::ViewerManager::uidToViewerMap().end())
	{
		assert(0);
		return false;
	}

	return viewer->second->getViewer()->propertyGridValuesChanged(_properties);
}
