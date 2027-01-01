// @otlicense
// File: ViewerToolBar.cpp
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

// Viewer header
#include "OTViewer/FrontendAPI.h"
#include "OTViewer/ViewerToolBar.h"
#include "OTViewer/Model.h"
#include "OTViewer/Node/SceneNodeMesh.h"
#include "OTViewer/Node/SceneNodeCartesianMesh.h"

// OpenTwin header
#include "OTCore/Logging/Logger.h"

ViewerToolBar& ViewerToolBar::instance() {
	static ViewerToolBar g_instance;
	return g_instance;
}

ViewerToolBar::ButtonType ViewerToolBar::getButtonTypeFromUID(ot::UID _uid) const {
	if (_uid == m_resetView3DButtonID) return ButtonType::Reset3DViewButton;
	else if (_uid == m_fitView3DButtonID) return ButtonType::Fit3DViewButton;
	else if (_uid == m_rightView3DButtonID) return ButtonType::Right3DViewButton;
	else if (_uid == m_leftView3DButtonID) return ButtonType::Left3DViewButton;
	else if (_uid == m_topView3DButtonID) return ButtonType::Top3DViewButton;
	else if (_uid == m_showGeometryButtonID) return ButtonType::ShowGeometryButton;
	else if (_uid == m_showMeshButtonID) return ButtonType::ShowMeshButton;
	else if (_uid == m_showSelectedButtonID) return ButtonType::ShowSelectedButton;
	else if (_uid == m_hideSelectedButtonID) return ButtonType::HideSelectedButton;
	else if (_uid == m_hideUnselectedButtonID) return ButtonType::HideUnselectedButton;
	else if (_uid == m_wireframeButtonID) return ButtonType::WireframeButton;
	else if (_uid == m_workingPlaneButtonID) return ButtonType::WorkingPlaneButton;
	else if (_uid == m_axisCrossButtonID) return ButtonType::AxisCrossButton;
	else if (_uid == m_centerAxisCrossButtonID) return ButtonType::CenterAxisCrossButton;
	else if (_uid == m_cutplaneButtonID) return ButtonType::CutplaneButton;

	else if (_uid == m_textEditorSaveID) return ButtonType::TextEditorSaveButton;
	else if (_uid == m_textEditorExportID) return ButtonType::TextEditorExportButton;

	else if (_uid == m_tableSaveID) return ButtonType::TableSaveButton;
	//else if (_uid == m_tableExportCSVID) return ButtonType::TableExportCSVButton;
	else if (_uid == m_tableAddRowBeforeID) return ButtonType::TableAddRowBefore;
	else if (_uid == m_tableAddRowAfterID) return ButtonType::TableAddRowAfter;
	else if (_uid == m_tableRemoveRowID) return ButtonType::TableRemoveRow;
	else if (_uid == m_tableAddColumnBeforeID) return ButtonType::TableAddColumnBefore;
	else if (_uid == m_tableAddColumnAfterID) return ButtonType::TabbleAddColumnAfter;
	else if (_uid == m_tableRemoveColumnID) return ButtonType::TableRemoveColumn;

	else if (_uid == m_plotExportImage) return ButtonType::PlotExportImage;
	else if (_uid == m_plotExportPlotly) return ButtonType::PlotExportPlotly;
	else if (_uid == m_plotShowSelected) return ButtonType::PlotShowSelected;
	else if (_uid == m_plotHideSelected) return ButtonType::PlotHideSelected;

	else return ButtonType::NoButton;
}

void ViewerToolBar::viewDataModifiedHasChanged(ot::WidgetViewBase::ViewType _type, bool _hasChanges) {
	// The method is only called when changing from content unchanged->changed or content changed->unchanged

	switch (_type) {
	case ot::WidgetViewBase::ViewText:
		this->updateTextEditorSaveEnabledState();
		break;
	case ot::WidgetViewBase::ViewTable:
		this->updateTableSaveEnabledState();
		break;
	default:
		break;
	}
}

void ViewerToolBar::setupDefaultControls() {
	assert(FrontendAPI::instance() != nullptr);
	if (FrontendAPI::instance() == nullptr) return;
	if (!m_removeItemIDList.empty()) return;

	m_removeItemIDList.push_front(m_viewPageID = FrontendAPI::instance()->addMenuPage("View"));

	m_removeItemIDList.push_front(m_visiblityGroupID = FrontendAPI::instance()->addMenuGroup(m_viewPageID, "Visibility"));

	m_removeItemIDList.push_front(m_showSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Show Selected", "ShowSelected", "Ctrl+S"));
	m_removeItemIDList.push_front(m_hideSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Hide Selected", "HideSelected", "Ctrl+H"));
}

void ViewerToolBar::setupUIControls3D(Model *model) {
	assert(FrontendAPI::instance() != nullptr);
	if (FrontendAPI::instance() == nullptr) return;
	if (!m_removeItemIDList.empty()) return;

	m_removeItemIDList.push_front(m_viewPageID = FrontendAPI::instance()->addMenuPage("View"));

	m_removeItemIDList.push_front(m_operationsGroupID = FrontendAPI::instance()->addMenuGroup(m_viewPageID, "Operations"));
	m_removeItemIDList.push_front(m_visiblityGroupID = FrontendAPI::instance()->addMenuGroup(m_viewPageID, "Visibility"));
	m_removeItemIDList.push_front(m_styleGroupID = FrontendAPI::instance()->addMenuGroup(m_viewPageID, "Display Style"));

	m_removeItemIDList.push_front(m_resetView3DButtonID = FrontendAPI::instance()->addMenuPushButton(m_operationsGroupID, "Reset View", "ResetView", "Space"));
	m_removeItemIDList.push_front(m_fitView3DButtonID = FrontendAPI::instance()->addMenuPushButton(m_operationsGroupID, "Fit View", "FitView", "F"));
	m_removeItemIDList.push_front(m_rightView3DButtonID = FrontendAPI::instance()->addMenuPushButton(m_operationsGroupID, "Right View", "RightView", "6"));
	m_removeItemIDList.push_front(m_leftView3DButtonID = FrontendAPI::instance()->addMenuPushButton(m_operationsGroupID, "Left View", "LeftView", "4"));
	m_removeItemIDList.push_front(m_topView3DButtonID = FrontendAPI::instance()->addMenuPushButton(m_operationsGroupID, "Top View", "TopView", "8"));

	m_removeItemIDList.push_front(m_showSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Show Selected", "ShowSelected", "Ctrl+S"));
	m_removeItemIDList.push_front(m_hideSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Hide Selected", "HideSelected", "Ctrl+H"));
	m_removeItemIDList.push_front(m_hideUnselectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Hide Unselected", "HideUnselected"));
	m_removeItemIDList.push_front(m_showGeometryButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Show Geometry Only", "ShowGeometry"));
	m_removeItemIDList.push_front(m_showMeshButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Show Mesh Only", "ShowMesh"));

	m_removeItemIDList.push_front(m_wireframeButtonID = FrontendAPI::instance()->addMenuPushButton(m_styleGroupID, "Wireframe", "Wireframe"));
	m_removeItemIDList.push_front(m_workingPlaneButtonID = FrontendAPI::instance()->addMenuPushButton(m_styleGroupID, "Working Plane", "WorkingPlane"));
	m_removeItemIDList.push_front(m_axisCrossButtonID = FrontendAPI::instance()->addMenuPushButton(m_styleGroupID, "Axis Cross", "AxisCross"));
	m_removeItemIDList.push_front(m_centerAxisCrossButtonID = FrontendAPI::instance()->addMenuPushButton(m_styleGroupID, "Center Axis Cross", "CenterAxisCross"));
	m_removeItemIDList.push_front(m_cutplaneButtonID = FrontendAPI::instance()->addMenuPushButton(m_styleGroupID, "Cutplane", "Cutplane"));

	// Send an initial notification to properly set the state of the new controls
	this->updateViewEnabledState(ot::UIDList(), model);
}

void ViewerToolBar::setupUIControlsText() {
	assert(FrontendAPI::instance() != nullptr);
	if (FrontendAPI::instance() == nullptr) return;
	if (!m_removeItemIDList.empty()) return;

	m_removeItemIDList.push_front(m_textEditorPageID = FrontendAPI::instance()->addMenuPage("Text Editor"));

	m_removeItemIDList.push_front(m_textEditorDataID = FrontendAPI::instance()->addMenuGroup(m_textEditorPageID, "Data"));

	m_removeItemIDList.push_front(m_textEditorSaveID = FrontendAPI::instance()->addMenuPushButton(m_textEditorDataID, "Save", "Save"));
	FrontendAPI::instance()->setMenuPushButtonToolTip(m_textEditorSaveID, "Save (Ctrl + S)");

	m_removeItemIDList.push_front(m_textEditorExportID = FrontendAPI::instance()->addMenuPushButton(m_textEditorDataID, "Save To File", "Export"));

	// Send an initial notification to properly set the state of the new controls
	this->updateTextEditorEnabledState();

	FrontendAPI::instance()->setCurrentMenuPage("Text Editor");
}

void ViewerToolBar::setupUIControlsTable() {
	assert(FrontendAPI::instance() != nullptr);
	if (FrontendAPI::instance() == nullptr) return;
	if (!m_removeItemIDList.empty()) return;
	
	ot::UID pageID = FrontendAPI::instance()->addMenuPage("Table");
	ot::UID dataGroupID = FrontendAPI::instance()->addMenuGroup(pageID, "Data");
	ot::UID modifyGroupID = FrontendAPI::instance()->addMenuGroup(pageID, "Modify");

	m_removeItemIDList.push_front(pageID);
	m_removeItemIDList.push_front(dataGroupID);
	m_removeItemIDList.push_front(modifyGroupID);

	m_removeItemIDList.push_front(m_tableSaveID = FrontendAPI::instance()->addMenuPushButton(dataGroupID, "Save", "Save"));
	FrontendAPI::instance()->setMenuPushButtonToolTip(m_tableSaveID, "Save (Ctrl + S)");

	ot::UID rowGroupID = FrontendAPI::instance()->addMenuSubGroup(modifyGroupID, "Row");
	m_removeItemIDList.push_front(rowGroupID);
	m_removeItemIDList.push_front(m_tableAddRowBeforeID = FrontendAPI::instance()->addMenuPushButton(rowGroupID, "Add Row Before", "TableInsertRowTop"));
	m_removeItemIDList.push_front(m_tableAddRowAfterID = FrontendAPI::instance()->addMenuPushButton(rowGroupID, "Add Row After", "TableInsertRowBottom"));
	m_removeItemIDList.push_front(m_tableRemoveRowID = FrontendAPI::instance()->addMenuPushButton(rowGroupID, "Remove Row", "TableDeleteRow"));

	ot::UID columnGroupID = FrontendAPI::instance()->addMenuSubGroup(modifyGroupID, "Column");
	m_removeItemIDList.push_front(columnGroupID);
	m_removeItemIDList.push_front(m_tableAddColumnBeforeID = FrontendAPI::instance()->addMenuPushButton(columnGroupID, "Add Column Before", "TableInsertColumnLeft"));
	m_removeItemIDList.push_front(m_tableAddColumnAfterID = FrontendAPI::instance()->addMenuPushButton(columnGroupID, "Add Column After", "TableInsertColumnRight"));
	m_removeItemIDList.push_front(m_tableRemoveColumnID = FrontendAPI::instance()->addMenuPushButton(columnGroupID, "Remove Column", "TableDeleteColumn"));

	//m_removeItemIDList.push_front(m_tableExportCSVID = FrontendAPI::instance()->addMenuPushButton(m_tableDataID, "Export As CSV", "Export"));

	// Send an initial notification to properly set the state of the new controls
	this->updateTableEnabledState();
	FrontendAPI::instance()->setCurrentMenuPage("Table");
}

void ViewerToolBar::setupUIControlsPlot()
{
	assert(FrontendAPI::instance() != nullptr);
	if (FrontendAPI::instance() == nullptr) return;
	if (!m_removeItemIDList.empty()) return;

	// Visibility
	m_removeItemIDList.push_front(m_viewPageID = FrontendAPI::instance()->addMenuPage("View"));
	m_removeItemIDList.push_front(m_visiblityGroupID = FrontendAPI::instance()->addMenuGroup(m_viewPageID, "Visibility"));
	m_removeItemIDList.push_front(m_showSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Show Selected", "ShowSelected", "Ctrl+S"));
	m_removeItemIDList.push_front(m_hideSelectedButtonID = FrontendAPI::instance()->addMenuPushButton(m_visiblityGroupID, "Hide Selected", "HideSelected", "Ctrl+H"));

	// Plot modal menu
	ot::UID pageID = FrontendAPI::instance()->addMenuPage("Plot");
	ot::UID visibilityID = FrontendAPI::instance()->addMenuGroup(pageID, "Curve Visibility");
	ot::UID exportID = FrontendAPI::instance()->addMenuGroup(pageID, "Export");

	m_removeItemIDList.push_front(pageID);
	m_removeItemIDList.push_front(visibilityID);
	m_removeItemIDList.push_front(exportID);

	m_removeItemIDList.push_front(m_plotShowSelected = FrontendAPI::instance()->addMenuPushButton(visibilityID, "Show Selected", "ShowSelected"));
	m_removeItemIDList.push_front(m_plotHideSelected = FrontendAPI::instance()->addMenuPushButton(visibilityID, "Hide Selected", "HideSelected"));

	m_removeItemIDList.push_front(m_plotExportImage = FrontendAPI::instance()->addMenuPushButton(exportID, "Export Image", "ImageSave"));
	m_removeItemIDList.push_front(m_plotExportPlotly = FrontendAPI::instance()->addMenuPushButton(exportID, "Export Plotly", "ImageSave"));

	FrontendAPI::instance()->setCurrentMenuPage("Plot");
}

void ViewerToolBar::removeUIControls() {
	if (m_removeItemIDList.empty()) {
		return;
	}

	OTAssert(FrontendAPI::instance() != nullptr, "No notifier found");
	if (FrontendAPI::instance() == nullptr) {
		return;
	}

	FrontendAPI::instance()->removeUIElements(m_removeItemIDList);
	m_removeItemIDList.clear();
	this->resetControlsData();
}

void ViewerToolBar::updateViewEnabledState(const ot::UIDList& _selectedTreeItems, Model *model) {
	if (!m_removeItemIDList.empty()) {
		std::list<unsigned long long> enabled;
		std::list<unsigned long long> disabled;

		if (_selectedTreeItems.empty()) {
			disabled.push_back(m_showSelectedButtonID);
			disabled.push_back(m_hideSelectedButtonID);
			disabled.push_back(m_hideUnselectedButtonID);
		}
		else {
			enabled.push_back(m_showSelectedButtonID);
			enabled.push_back(m_hideSelectedButtonID);
			enabled.push_back(m_hideUnselectedButtonID);
		}

		// Determine whether a mesh is selected
		bool meshItemSelected = false;
		for (auto treeItem : _selectedTreeItems)
		{
			SceneNodeBase* item = model->getSceneNodeByTreeItemID(treeItem);
			if (item != nullptr)
			{
				if (item->getParent() != nullptr)
				{
					if (item->getParent()->getName() == "Meshes")
					{
						meshItemSelected = true;
						break;
					}
				}
			}
		}

		if (meshItemSelected)
		{
			enabled.push_back(m_showMeshButtonID);
		}
		else
		{
			disabled.push_back(m_showMeshButtonID);
		}

		FrontendAPI::instance()->enableDisableControls(enabled, true, disabled);
	}
}

void ViewerToolBar::updateTextEditorEnabledState() {
	this->updateTextEditorSaveEnabledState();
}

void ViewerToolBar::updateTextEditorSaveEnabledState() {
	if (!m_removeItemIDList.empty()) {
		std::list<unsigned long long> enabled;
		std::list<unsigned long long> disabled;

		// The text editor tab is only visible when a text editor is currently focused
		if (FrontendAPI::instance()->getCurrentViewIsModified()) {
			enabled.push_back(m_textEditorSaveID);
		}
		else {
			disabled.push_back(m_textEditorSaveID);
		}

		FrontendAPI::instance()->enableDisableControls(enabled, true, disabled);
	}
}

void ViewerToolBar::updateTableEnabledState() {
	this->updateTableSaveEnabledState();
}

void ViewerToolBar::updateTableSaveEnabledState() {
	if (!m_removeItemIDList.empty()) {
		std::list<unsigned long long> enabled;
		std::list<unsigned long long> disabled;

		// The table tab is only visible when a table is currently focused
		if (FrontendAPI::instance()->getCurrentViewIsModified()) {
			enabled.push_back(m_tableSaveID);
		}
		else {
			disabled.push_back(m_tableSaveID);
		}

		FrontendAPI::instance()->enableDisableControls(enabled, true, disabled);
	}
}

void ViewerToolBar::resetControlsData() {
	m_viewPageID = 0;
	m_operationsGroupID = 0;
	m_visiblityGroupID = 0;
	m_styleGroupID = 0;
	m_resetView3DButtonID = 0;
	m_fitView3DButtonID = 0;
	m_rightView3DButtonID = 0;
	m_leftView3DButtonID = 0;
	m_topView3DButtonID = 0;
	m_showGeometryButtonID = 0;
	m_showMeshButtonID = 0;
	m_showSelectedButtonID = 0;
	m_hideSelectedButtonID = 0;
	m_hideUnselectedButtonID = 0;
	m_wireframeButtonID = 0;
	m_workingPlaneButtonID = 0;
	m_axisCrossButtonID = 0;
	m_centerAxisCrossButtonID = 0;
	m_cutplaneButtonID = 0;

	m_textEditorPageID = 0;
	m_textEditorDataID = 0;
	m_textEditorExportID = 0;
	m_textEditorSaveID = 0;

	m_tableSaveID = 0;
	m_tableAddColumnAfterID = 0;
	m_tableAddColumnBeforeID = 0;
	m_tableAddRowAfterID = 0;
	m_tableAddRowBeforeID = 0;
	m_tableRemoveColumnID = 0;
	m_tableRemoveRowID = 0;
	
	m_plotExportImage = 0;
	m_plotExportPlotly = 0;
	m_plotShowSelected = 0;
	m_plotHideSelected = 0;
}

ViewerToolBar::ViewerToolBar() {
	this->resetControlsData();
}

ViewerToolBar::~ViewerToolBar() {

}
