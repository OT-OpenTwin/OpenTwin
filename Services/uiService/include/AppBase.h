// @otlicense
// File: AppBase.h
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

// Qt Meta Types header
#include "QtMetaTypes.h"

// Frontend header
#include "uiServiceTypes.h"
#include "NavigationSelectionManager.h"
#include "Component/UIContextMenuManager.h"
#include "Component/QueueableObjectHandler.h"
#include "Login/LoginData.h"
#include "ProjectOverview/ProjectOverviewWidget.h"

// OpenTwin Core header
#include "OTCore/Geometry/Point2D.h"
#include "OTCore/ServiceBase.h"
#include "OTCore/OwnerService.h"
#include "OTCore/ProjectInformation.h"
#include "OTCore/Logging/AbstractLogNotifier.h"

// OpenTwin Gui header
#include "OTGui/GuiTypes.h"
#include "OTGui/EntityTreeItem.h"
#include "OTGui/CopyInformation.h"
#include "OTGui/VisualisationCfg.h"
#include "OTGui/ExtendedProjectInformation.h"
#include "OTGui/Dialog/MessageDialogCfg.h"
#include "OTGui/Event/GraphicsChangeEvent.h"
#include "OTGui/Event/MenuRequestEvent.h"
#include "OTGui/Graphics/GraphicsPackage.h"
#include "OTGui/Plot/Plot1DCfg.h"
#include "OTGui/Properties/Property.h"
#include "OTGui/Properties/PropertyGridCfg.h"
#include "OTGui/Widgets/TableCfg.h"
#include "OTGui/Widgets/TextEditorCfg.h"
#include "OTGui/Widgets/ToolBarButtonCfg.h"

// OpenTwin Widgets header
#include "OTWidgets/WidgetTypes.h"
#include "OTWidgets/Dialog/MessageBoxHandler.h"
#include "OTWidgets/Graphics/GraphicsPickerManager.h"
#include "OTWidgets/WidgetView/WidgetView.h"

// OpenTwin Frontend API header
#include "OTFrontendConnectorAPI/WindowAPI.h"
#include "OTFrontendConnectorAPI/CommunicationAPI.h"
#include "OTFrontendConnectorAPI/CurrentProjectAPI.h"

// uiCore header
#include <akCore/aException.h>
#include <akCore/globalDataTypes.h>
#include <akWidgets/aWindow.h>
#include <akGui/aWindowEventHandler.h>
#include <akCore/aNotifier.h>

// Qt header
#include <qobject.h>
#include <qstring.h>
#include <qicon.h>
#include <QtCore/qsettings.h>

// std header
#include <map>
#include <vector>

// Forward declaration
class QWidget;
class LogInDialog;
class LockManager;
class ScriptEngine;
class QTreeWidgetItem;
class ViewerComponent;
class ControlsManager;
class ShortcutManager;
class StatusBarManager;
class ProjectManagement;
class ExternalServicesComponent;
class UIRunUserSelectionHandlingRequest;

// Forward declaration
class ToolBar;
class WelcomeWidget;
namespace ak { class aNotifier; class aWindow; }
namespace ak { class aTreeWidget; }

namespace ot { class Label; }
namespace ot { class Property; }
namespace ot { class PlotView; }
namespace ot { class TableView; }
namespace ot { class WidgetView; }
namespace ot { class PlotDataset; }
namespace ot { class GraphicsItem; }
namespace ot { class GraphicsPicker; }
namespace ot { class TextEditorView; }
namespace ot { class GraphicsItemCfg; }
namespace ot { class PlotManagerView; }
namespace ot { class GraphicsViewView; }
namespace ot { class PropertyGridView; }
namespace ot { class PropertyGridItem; }
namespace ot { class HeaderFilterState; }
namespace ot { class PlainTextEditView; }
namespace ot { class GraphicsPickerView; }
namespace ot { class NavigationTreeView; }
namespace ot { class AbstractSettingsItem; }
namespace ot { class GraphicsConnectionCfg; }
namespace ot { class VersionGraphManagerView; }

struct structModelViewInfo {
	ViewerUIDtype	view;
	ModelUIDtype	model;
};

//! The API manager is used to manage the global objects required for this API to work
class AppBase : public QObject, public ot::ServiceBase, public ak::aWindowEventHandler, public ak::aNotifier,
	public ot::AbstractLogNotifier, public ot::MessageBoxHandler, 
	public ot::WindowAPI, public ot::CommunicationAPI, public ot::CurrentProjectAPI
{
	Q_OBJECT
public:	
	//! @brief Deconstructor
	virtual ~AppBase();

	// ###########################################################################################################################################################################################################################################################################################################################

	// Base functions

	//! @brief Will initialize the API
	//! Returns:
	//!		 0: OK
	//!		-1:	Was already initialized
	//!		 1: Exception catched
	//!		 2: Non exception catched
	//!		 3: Log-in failed
	bool initialize();

	bool logIn();

	//! @brief Returns true if the API was initialized
	bool isInitialized() const;

	std::shared_ptr<QSettings> createSettingsInstance() const;

	// ###########################################################################################################################################################################################################################################################################################################################

	// Component functions

	void setUiServiceUID(ot::UID _uid) { m_uid = _uid; };
	ot::UID getUiServiceUID() const { return m_uid; }

	void setViewerUID(ot::UID _uid) { m_viewerUid = _uid; };
	ot::UID getViewerUID() const { return m_viewerUid; };

	void setModelUID(ot::UID _uid) { m_modelUid = _uid; };
	ot::UID getModelUID() const { return m_modelUid; };

	ViewerComponent* getViewerComponent() const { return m_viewerComponent; };
	StatusBarManager* getStatusBarManager() const { return m_statusBar; };
	ExternalServicesComponent* getExternalServicesComponent() const { return m_ExternalServicesComponent; };
	QueueableObjectHandler& getQueueableObjectHandler() { return m_queueableObjectHandler; };

	//! @brief Will set the current project as modified and apply UI changes
	void setCurrentProjectIsModified(bool _isModified = true);

	//! @brief Will get the current project as modified state
	bool getCurrentProjectIsModified() const;

	//! @brief Will return the current username
	LoginData& getCurrentLoginData() { return m_loginData; };

	//! @brief Will return the current username
	std::string getCurrentUserCollection() const { return m_currentUserCollection; };

	ak::aWindow * mainWindow() const;

	ControlsManager * controlsManager();

	LockManager * lockManager();

	ot::NavigationTreeView* getProjectNavigation() const { return m_projectNavigation; };

	// ###########################################################################################################################################################################################################################################################################################################################

	// Scripting

	bool runJSScriptFromFile(const QString& _filePath);

	bool runJSScript(const QString& _scriptName, const QString& _scriptData);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Event handling

	//! @brief Called when the a log message was created.
	virtual void log(const ot::LogMessage& _message) override;

	virtual void userLog(const ot::LogMessage& _message) override;

	//! @brief Will call the callback function with the provided parameters
	//! @param _senderId The sender ID the message was send from
	//! @param _message The message
	//! @param _messageType The type of the messsage
	//! @param _info1 Message addition 1
	//! @param _info2 Message addition 2
	//! @throw sim::Exception to forward exceptions coming from the application core class
	virtual void notify(ot::UID _senderId, ak::eventType _eventType, int _info1, int _info2) override;

	virtual bool closeEvent() override;

	bool createNewProjectInDatabase(const QString& _projectName, const QString & _projectType);

	void initializeDefaultUserSettings();

	void frontendSettingsChanged(const ot::Property* _property);

	void viewerSettingsChanged(const ot::Property* _property);

	void settingsChanged(const std::string& _owner, const ot::Property* _property);

	void setWaitingAnimationVisible(bool flag) const;

	// ###########################################################################################################################################################################################################################################################################################################################

	// 

	void createUi();

	void setDebug(bool);

	bool debug() const;

	std::string getDebugInformation() const;

	ModelUIDtype createModel();

	ViewerUIDtype createView(ModelUIDtype _modelUID, const std::string& _projectName);

	//! @brief Sets the current visualization tab.
	//! @param _entityName Name of the entity to set the tab for.
	//! @param _viewType Type of the view to set the tab for.
	void setCurrentVisualizationTabFromEntityName(const std::string& _entityName, ot::WidgetViewBase::ViewType _viewType);

	//! @brief Sets the current visualization tab from the provided title.
	//! @param _tabTitle Title of the tab to set as current.
	void setCurrentVisualizationTabFromTitle(const std::string& _tabTitle);

	std::string getCurrentVisualizationTabTitle();

	void importProject();
	void manageGroups();

	void exportLogs();

	// ###########################################################################################################################################################################################################################################################################################################################

	// Information setter

	//! @brief Will set the current site ID
	void setSiteID(int _id);

	//! @brief Will set the current Service URL of this service
	void setServiceURL(const std::string & _url);

	//! @brief Will set the session service URL
	void setSessionServiceURL(const std::string & _url);

	void startSessionRefreshTimer();

	void setViewHandlingFlag(ot::ViewHandlingFlag _flag, bool _active = true) { m_viewHandling.set(_flag, _active); };
	void setViewHandlingFlags(const ot::ViewHandlingFlags& _flags) { m_viewHandling = _flags; };
	const ot::ViewHandlingFlags& getViewHandlingFlags() const { return m_viewHandling; };

	void renameEntity(const std::string& _fromPath, const std::string& _toPath);

	void enableNonInteractiveMode() { m_state.set(AppState::NonInteractiveState); };
	bool isNonInteractive() const { return m_state.has(AppState::NonInteractiveState); };

	// ###########################################################################################################################################################################################################################################################################################################################

	// Information gathering

	//! @brief Will return the current site ID
	int getSiteID() const { return m_siteID; }

	ot::UID uiUID() const { return m_uid; }

	//! @brief Will set the Relay URLs
	void setRelayURLs(const std::string &);

	//! @brief Will return the current Relay URLs
	std::string getRelayURLs() const { return m_relayURLs; }

	//! @brief Will return the current Service URL
	const std::string & getServiceURL() const { return m_uiServiceURL; }

	//! @brief Will return the session service URL
	const std::string & getSessionServiceURL() const { return m_sessionServiceURL; }

	void setCurrentProjectInfo(const ot::ProjectInformation& _info) { m_currentProjectInfo = _info; }
	const ot::ProjectInformation& getCurrentProjectInfo() const { return m_currentProjectInfo; }

	void switchToViewMenuTabIfNeeded() const;

	void switchToMenuTab(const std::string& _menu);

	std::string getCurrentMenuTab();

	void closeAllViewerTabs();

	//! @brief Will clear the session information such as the project name, collection name and user name
	void clearSessionInformation();

	void restoreSessionState();
	void storeSessionState();

	bool storeSettingToDataBase(const ot::PropertyGridCfg& _config, const std::string& _subKey);

	ot::PropertyGridCfg getSettingsFromDataBase(const std::string& _subKey);

	void updateLogIntensityInfo();

	ot::ProjectOverviewWidget::ViewMode getWelcomeScreenViewMode() const;

	ToolBar * getToolBar() const { return m_ttb; }

	void setupPropertyGrid(const ot::PropertyGridCfg& _configuration);

	void clearModalPropertyGrid();

	void focusPropertyGridItem(const std::string& _group, const std::string& _name);

	//void fillPropertyGrid(const std::string &settings);

	void setVisible3D(bool visible3D) { m_visible3D = visible3D; }
	void setVisibleBlockPicker(bool visibleBlockPicker) { m_visibleBlockPicker = visibleBlockPicker; }

	bool getVisible3D() const { return m_visible3D; }
	bool getVisibleBlockPicker() const { return m_visibleBlockPicker; }

	QString getDefaultWindowTitle() const;

	// Info text output

	//! @brief Append a log message to the output.
	//! The following information will be used from the log message:
	//! - Message Type
	//! - Service Name
	//! - Text
	//! @param _message The log message to append.
	void appendLogMessage(const ot::LogMessage& _message);

	ot::VersionGraphManagerView* getVersionGraph() { return m_versionGraph; };

	//! @brief Returns the active project version if available. If no project is active, std::nullopt is returned.
	std::optional<std::string> getActiveProjectVersion() const;

	void autoCloseUnpinnedViews(bool _ignoreCurrent);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Property grid

	ot::PropertyGridItem* findProperty(const std::string& _groupName, const std::string& _itemName);
	ot::PropertyGridItem* findProperty(const std::list<std::string>& _groupPath, const std::string& _itemName);

	std::string getPropertyType(const std::string& _groupName, const std::string& _itemName);

	bool getPropertyIsDeletable(const std::string& _groupName, const std::string& _itemName);

	ShortcutManager * shortcutManager() { return m_shortcutManager; }

	void clearPropertyGrid();

	void lockPropertyGrid(bool flag);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Graphics

	void addGraphicsPickerPackage(const ot::GraphicsPickerCollectionPackage& _pckg);

	//! \brief Clears the graphics picker and stored service picker data.
	void clearGraphicsPickerData();

	ot::GraphicsViewView* createNewGraphicsEditor(const std::string& _entityName, const QString& _title, const std::string& _pickerKey, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::VisualisationCfg& _visualizationConfig);

	ot::GraphicsViewView* findGraphicsEditor(const std::string& _entityName, const ot::UIDList& _visualizingEntities);

	ot::GraphicsViewView* findOrCreateGraphicsEditor(const std::string& _entityName, const QString& _title, const std::string& _pickerKey, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::VisualisationCfg& _visualizationConfig);

	std::list<ot::GraphicsViewView*> getAllGraphicsEditors();

	void closeGraphicsEditor(const std::string& _entityName);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Text Editor

	ot::TextEditorView* createNewTextEditor(const ot::TextEditorCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	ot::TextEditorView* findTextEditor(const std::string& _entityName, const ot::UIDList& _visualizingEntities);

	ot::TextEditorView* findOrCreateTextEditor(const ot::TextEditorCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	void closeTextEditor(const std::string& _entityName);

	void closeAllTextEditors(const ot::BasicServiceInformation& _serviceInfo);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Table

	ot::TableView* createNewTable(const ot::TableCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	ot::TableView* findTable(const std::string& _entityName, const ot::UIDList& _visualizingEntities);

	ot::TableView* findOrCreateTable(const ot::TableCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	void closeTable(const std::string& _name);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Plot

	ot::PlotView* createNewPlot(const ot::Plot1DCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	ot::PlotView* findPlot(const std::string& _entityName, const ot::UIDList& _visualizingEntities);

	ot::PlotView* findOrCreatePlot(const ot::Plot1DCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities);

	void closePlot(const std::string& _name);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Prompt

	virtual ot::MessageDialogCfg::BasicButton showPrompt(const ot::MessageDialogCfg& _config, QWidget* _parent) override;

	ot::MessageDialogCfg::BasicButton showPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage, ot::MessageDialogCfg::BasicIcon _icon, const ot::MessageDialogCfg::BasicButtons& _buttons);

	// ###########################################################################################################################################################################################################################################################################################################################

	// General

	void destroyObjects(const std::vector<ot::UID>& _objects);

	void makeWidgetViewCurrentWithoutInputFocus(ot::WidgetView* _view, bool _ignoreEntitySelect);

	static AppBase* instance();

	bool openNewInstance(const ot::ProjectInformation& _projectInfo, const std::string& _customVersion);

	void editProjectInformation(const std::string& _senderUrl, const std::string& _callbackAction);

public Q_SLOTS:

	// ###########################################################################################################################################################################################################################################################################################################################

	// General slots

	void slotCopyRequested(const ot::CopyInformation& _info);
	void slotPasteRequested(const ot::CopyInformation& _info);
	void slotColorStyleChanged();

	void slotLockUI(bool _flag);
	void slotLockSelectionAndModification(bool _flag);

	void slotRunCustomTimer(const QString& _timerId, int _intervalMs);
	void queueCustomCallback(const QString& _callbackId);

	void requestTokenCreation();

private Q_SLOTS:
	void slotCustomQueueCallback(const QString& _callbackId);

public Q_SLOTS:

	// ###########################################################################################################################################################################################################################################################################################################################

	// Output slots

	//! @brief Replace the current output window text with the provided one.
	//! @param _message The message to set.
	void replaceInfoMessage(const QString& _message);

	//! @brief Append a plain text message to the output.
	//! @param _message The message to append.
	void appendInfoMessage(const QString& _message);

	//! @brief Append an HTML formatted message to the output.
	//! @param _html The HTML formatted message to append.
	void appendHtmlInfoMessage(const QString& _html);

	void slotShowOutputContextMenu(QPoint _pos);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Status bar slots

	void slotSetProgressBarVisibility(QString _progressMessage, bool _progressBaseVisible, bool _continuous);
	void slotSetProgressBarValue(int _progressPercentage);
	void slotDisplayStateMessage(QString _message, int _timeoutMs);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Messaging slots

	//! @brief Sends an execute message to the specified service and wait for the response.
	//! @param _serviceName Name of the service to send the message to.
	//! @param _message Message to send.
	//! @return Map containing a boolean "success" indicating the success of the operation and a string "response" containing the response string.
	QVariantMap slotSendExecuteMessageToService(const QString& _serviceName, const QString& _message);

	//! @brief Sends an execute message to the specified service URL and wait for the response.
	//! @param _serviceUrl URL of the service to send the message to.
	//! @param _message Message to send.
	//! @return Map containing a boolean "success" indicating the success of the operation and a string "response" containing the response string.
	QVariantMap slotSendExecuteMessageToUrl(const QString& _serviceUrl, const QString& _message);

	//! @brief Sends a queue message to the specified service.
	//! @param _serviceName Name of the service to send the message to.
	//! @param _message Message to send.
	//! @return True on success, false on failure.
	bool slotSendQueueMessageToService(const QString& _serviceName, const QString& _message);

	//! @brief Sends a queue message to the specified service URL.
	//! @param _serviceUrl URL of the service to send the message to.
	//! @param _message Message to send.
	//! @return True on success, false on failure.
	bool slotSendQueueMessageToUrl(const QString& _serviceUrl, const QString& _message);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Prompt slots

	void slotShowInfoPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage);

	void slotShowWarningPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage);

	void slotShowErrorPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage);

	// ###########################################################################################################################################################################################################################################################################################################################

	// ToolBar slots

	void setTabToolBarTabOrder(const QStringList& _lst);
	void activateToolBarTab(const QString& _tab);

	void clickToolBarButton(const ot::ToolBarButtonCfg& _button);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Graphics slots
	
	void slotGraphicsItemRequested(const QString& _name, const QPointF& _pos);
	void slotGraphicsElementsChanged(const ot::GraphicsChangeEvent& _event);
	void slotGraphicsItemClicked(ot::GraphicsItem* _item);
	void slotGraphicsItemDoubleClicked(ot::GraphicsItem* _item);
	void slotGraphicsConnectionRequested(const ot::UID& _fromUid, const std::string& _fromConnector, const ot::UID& _toUid, const std::string& _toConnector);
	void slotGraphicsConnectionToConnectionRequested(const ot::UID& _fromItemUid, const std::string& _fromItemConnector, const ot::UID& _toConnectionUid, const ot::Point2DD& _newControlPoint);
	void slotGraphicsSelectionChanged();

	// ###########################################################################################################################################################################################################################################################################################################################

	// Text editor slots

	void slotTextEditorSaveRequested();
	void slotTextLoadNextRequested(size_t _nextChunkStartIndex);
	void slotTextLoadAllRequested(size_t _nextChunkStartIndex);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Table slots

	void slotTableSaveRequested();
	void slotTableColumnFilterChanged(const ot::HeaderFilterState& _filterState);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Version graph slots

	void slotVersionSelected(const std::string& _versionName);
	void slotVersionDeselected();
	void slotRequestVersion(const std::string& _versionName);

	// ###########################################################################################################################################################################################################################################################################################################################

	// View management slots

	QString determineAvailableViewTabText(const QString& _initialTabText);
	void slotViewAdded(ot::WidgetView* _newView);
	void slotViewFocusChanged(ot::WidgetView* _previousView, ot::WidgetView* _focusedView);
	void slotViewCloseRequested(ot::WidgetView* _view);
	void slotViewTabClicked(ot::WidgetView* _view);
	void slotViewDataModifiedChanged(ot::WidgetView* _view);
	bool focusLastAddedCentralView();
	void multicloseViewsCompleted();

	// ###########################################################################################################################################################################################################################################################################################################################

	// Project management slots

	//! @brief Create a new project.
	//! Will show the project creation dialog.
	void slotCreateProject();

	//! @brief Open the currently selected project in the welcome screen.
	void slotOpenProject();

	void slotOpenProjectFromIndex(int _index);
	void slotRefreshProjectOverivew();
	void slotOpenSpecificProject(const QString& _projectName, const QString& _projectVersion);
	void slotCopyProject();
	void slotRenameProject();
	void slotDeleteProject();
	void slotExportProject();
	void slotManageProjectAccess();
	void slotManageProjectOwner();

	//! @brief Refreshes the welcome screen content.
	//! This function can be used to update the project list after projects were created, deleted, or modified.
	void refreshWelcomeScreen();

	QStringList getAvailableProjectNames() const;

	//! @brief Downloads the installer from the provided GSS URL and runs it.
	void downloadInstaller(QString gssUrl);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Property grid slots

	void slotPropertyGridValuesChanged(const std::list<const ot::Property*> _properties);
	void slotPropertyGridTemporaryChangesCleared();
	void slotPropertyGridValueTemporarlyChanged(const ot::Property* _property);
	void slotPropertyGridValueDeleteRequested(const ot::Property* _property);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Tree slots

	void setNavigationTreeSortingEnabled(bool _enabled);
	void setNavigationTreeMultiselectionEnabled(bool _enabled);

	void clearNavigationTree();

	ot::UID findNavigationTreeItemByName(const QString& _itemName);

	ot::UID addNavigationTreeItem(const ot::EntityTreeItem& _itemInfo);

	void setNavigationTreeItemIcon(ot::UID _itemID, const QString& _iconName, const QString& _iconDefaultPath);

	void setNavigationTreeItemText(ot::UID _itemID, const QString& _itemName);

	void setNavigationTreeItemsSelected(const ot::UIDList& _itemIDs, bool _selected, bool _clearOtherSelection, bool _expandParents = false);

	void setNavigationTreeItemSelected(ot::UID _itemID, bool _isSelected);

	void setSingleNavigationTreeItemSelected(ot::UID _itemID, bool _isSelected);

	void expandSingleNavigationTreeItem(ot::UID _itemID, bool _isExpanded);

	bool isTreeItemExpanded(ot::UID _itemID);

	bool isTreeItemSelected(ot::UID _itemID);

	void toggleNavigationTreeItemSelection(ot::UID _itemID, bool _considerChilds);

	void removeNavigationTreeItems(const std::vector<ot::UID>& itemIds);

	void clearNavigationTreeSelection();

	QString getNavigationTreeItemText(ot::UID _itemID);

	const ot::SelectionInformation& getSelectedNavigationTreeItems();

	//! @brief Navigation tree item selection has changed.
	//! @callgraph
	void slotTreeItemSelectionChanged();
	void slotTreeItemTextChanged(QTreeWidgetItem* _item, int _column);
	void slotTreeItemFocused(QTreeWidgetItem* _item);

	void slotHandleSelectionHasChanged(ot::SelectionHandlingResult* _result, ot::SelectionOrigin _eventOrigin);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Plot slots

	void slotPlotResetItemSelectionRequest();
	void slotPlotCurveDoubleClicked(ot::PlotDataset* _dataset, bool _hasControlModifier);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Notifications

	//! @brief Is called when the log-in dialog is available.
	void servicesUiSetupCompleted();

	//! @brief Is called when the project open operation is completed.
	void projectOpenCompleted();

	//! @brief Is called when the project close operation is completed.
	void projectCloseCompleted();

Q_SIGNALS:

	//! @brief Is emitted when the log-in dialog is available.
	//! @param _dialog Pointer to the log-in dialog.
	void logInDialogAvailable(QObject* _dialog);

	//! @brief Is emitted when the tool bar is available.
	//! @param _toolBar Pointer to the tool bar.
	void toolBarAvailable(QObject* _toolBar);

	//! @brief Is emitted when the log-in was successful and the default ui was created.
	void loginSuccessful();

	//! @brief Is emitted when a project was opened.
	void projectOpened();

	//! @brief Is emitted when a project was closed.
	void projectClosed();

	//! @brief Is emitted when the services UI setup of all services in the session is complete.
	void servicesUiSetupComplete();

	void customTimerTimeout(const QString& _timerID);

	void customQueueCallback(const QString& _callbackID);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Protected: Connector API methods

protected:

	// Window API

	virtual QWidget* getRootWidgetAPI() override;

	virtual void lockUIAPI(bool _flag) override;
	virtual void lockSelectionAndModificationAPI(bool _flag) override;

	virtual void setProgressBarVisibilityAPI(QString _progressMessage, bool _progressBaseVisible, bool _continuous) override;
	virtual void setProgressBarValueAPI(int _progressPercentage) override;

	virtual void displayTemporaryStateMessageAPI(const std::string& _message, int _durationMs) override;

	virtual void showInfoPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage) override;
	virtual void showWarningPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage) override;
	virtual void showErrorPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage) override;

	virtual void appendOutputMessageAPI(const std::string& _message) override;
	virtual void appendOutputMessageAPI(const ot::StyledTextBuilder& _message) override;

	// Communication API

	virtual bool sendExecuteAPI(const std::string& _receiverUrl, const std::string& _message, std::string& _response) override;
	virtual bool sendQueueAPI(const std::string& _receiverUrl, const std::string& _message) override;
	virtual bool sendExecuteToServiceAPI(const ot::BasicServiceInformation& _serviceInfo, const std::string& _message, std::string& _response) override;
	virtual bool sendQueueToServiceAPI(const ot::BasicServiceInformation& _serviceInfo, const std::string& _message) override;

	// Current Project API

	virtual void activateModelVersionAPI(const std::string& _versionName) override;

private:
	enum class AppState {
		NoState                = 0 << 0,
		RestoringSettingsState = 1 << 0,
		LoggedInState          = 1 << 1,
		ProjectOpenState       = 1 << 2,
		NonInteractiveState    = 1 << 3
	};
	typedef ot::Flags<AppState> AppStateFlags;

	friend class ToolBar;
	friend class KeyboardCommandHandler;
	friend class UIRunUserSelectionHandlingRequest;

	//! @brief Constructor
	AppBase();

	void exportProjectWorker(std::string selectedProjectName, std::string exportFileName);
	void importProjectWorker(std::string projectName, std::string currentUser, std::string importFileName);

	void sessionRefreshTimer(const std::string _sessionUserName, const std::string _authorizationUrl);

	bool checkForContinue(const std::string& _title);

	void cleanupWidgetViewInfo(ot::WidgetView* _view);

	void addVisualizingEntityInfoToView(ot::WidgetView* _view, const ot::UIDList& _visualizingEntities);

	void runSelectionHandling(ot::SelectionOrigin _eventOrigin);

	//! @brief Resolves the navigation tree item ID for a given model entity ID without throwing.
	//! @param _modelID Model entity UID to look up.
	//! @return Associated tree item ID, or ot::invalidUID if no tree entry exists.
	ot::UID tryGetTreeIDFromModelEntityID(ot::UID _modelID) const;

	AppStateFlags               m_state;
	ot::ViewHandlingFlags       m_viewHandling;

	std::string					m_uiServiceURL;
	int							m_siteID;
	std::string					m_relayURLs;
	ot::ProjectInformation		m_currentProjectInfo;

	std::string					m_currentUserCollection;
	std::string					m_sessionServiceURL;

	bool						m_appIsRunning;				//! If true, the application is already running
	bool						m_isInitialized;				//! If true, then the API was initialized
	bool						m_isDebug;
	bool						m_widgetIsWelcome;

	bool						m_projectStateIsModified;

	ViewerComponent *			m_viewerComponent;
	ExternalServicesComponent *	m_ExternalServicesComponent;
	QueueableObjectHandler      m_queueableObjectHandler;

	WelcomeWidget*      m_welcomeScreen;

	ShortcutManager *			m_shortcutManager;
	
	UIContextMenuManager        m_contextMenuManager;

	ot::NavigationTreeView* m_projectNavigation;
	ot::NavigationSelectionManager m_navigationManager;

	LogInDialog* m_loginDialog;
	LoginData m_loginData;

	std::unique_ptr<ScriptEngine> m_scriptEngine;

	// Default UI

	ToolBar *					m_ttb;
	ot::PropertyGridView*  m_propertyGrid;
	bool m_outputWasHtml;
	ot::PlainTextEditView* m_output;
	ot::GraphicsPickerView* m_graphicsPicker;
	ot::GraphicsPickerManager m_graphicsPickerManager;
	ot::UID						m_uid;							//! The UID of the wrapper
	ot::UID						m_mainWindow;
	ot::UID						m_viewerUid;					//! The UID of the viewer
	ot::UID						m_modelUid;					//! The UID of the model
	
	StatusBarManager* m_statusBar;

	struct StateInformation {
		bool viewShown;
		std::string window;
		std::string view;
	};
	StateInformation			m_currentStateWindow;
	
	ot::WidgetView* m_defaultView;
	ot::WidgetView* m_lastFocusedView;
	ot::WidgetView* m_lastFocusedCentralView;

	ot::VersionGraphManagerView* m_versionGraph;
	std::map<std::string, ot::GraphicsViewView*> m_graphicsViews;
	std::map<std::string, ot::TextEditorView*> m_textEditors;
	std::map<std::string, ot::TableView*> m_tables;
	std::map<std::string, ot::PlotView*> m_plots;
	
	bool m_visible3D;
	bool m_visibleBlockPicker;

	AppBase(AppBase&) = delete;
	AppBase& operator = (AppBase&) = delete;

	OT_ADD_FRIEND_FLAG_FUNCTIONS(AppBase::AppState, AppBase::AppStateFlags)
};
