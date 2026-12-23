// @otlicense
// File: AppBase.cpp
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

// Frontend header
#include "AppBase.h"
#include "ToolBar.h"
#include "ManageOwner.h"
#include "ScriptEngine.h"
#include "ManageAccess.h"
#include "ManageGroups.h"
#include "UserSettings.h"
#include "DownloadFile.h"
#include "ViewStateCfg.h"
#include "ServiceDataUi.h"
#include "UserManagement.h"
#include "ControlsManager.h"
#include "ShortcutManager.h"
#include "StatusBarManager.h"
#include "ProjectManagement.h"
#include "NavigationTreeView.h"
#include "Debugging/UIDebug.h"
#include "Component/DevLogger.h"
#include "Component/ExternalServicesComponent.h"
#include "Component/ViewerComponent.h"
#include "CustomWidgets/WelcomeWidget.h"
#include "CustomWidgets/CopyProjectDialog.h"
#include "CustomWidgets/RenameProjectDialog.h"
#include "CustomWidgets/TokenGenerationDialog.h"
#include "CustomWidgets/EditProjectInformationDialog.h"
#include "Helper/StartArgumentParser.h"
#include "Login/Authentication.h"
#include "Login/LogInDialog.h"
#include "QueueableRequests/UIRunUserSelectionHandlingRequest.h"

// uiCore header
#include "akAPI/uiAPI.h"
#include "akCore/aException.h"
#include "akWidgets/aWindow.h"
#include "akWidgets/aWindowManager.h"
#include "akWidgets/aTreeWidget.h"

// OpenTwin System header
#include "OTSystem/Flags.h"
#include "OTSystem/AppExitCodes.h"
#include "OTSystem/SystemProcess.h"
#include "OTSystem/OperatingSystem.h"

// OpenTwin Core header
#include "OTCore/String.h"
#include "OTCore/Geometry/Point2D.h"
#include "OTCore/Debugging/RuntimeTests.h"
#include "OTCore/Logging/Logger.h"
#include "OTCore/ReturnMessage.h"
#include "OTCore/ContainerHelper.h"

// OpenTwin Gui header
#include "OTGui/Dialog/MessageDialogCfg.h"
#include "OTGui/Graphics/GraphicsPackage.h"
#include "OTGui/Painter/FillPainter2D.h"
#include "OTGui/Painter/StyleRefPainter2D.h"
#include "OTGui/Properties/PropertyStringList.h"
#include "OTGui/Style/ColorStyleTypes.h"

// OpenTwin Gui API header
#include "OTGuiAPI/TableActionHandler.h"
#include "OTGuiAPI/GraphicsActionHandler.h"
#include "OTGuiAPI/TextEditorActionHandler.h"

// OpenTwin Widgets header
#include "OTWidgets/QtFactory.h"
#include "OTWidgets/BlockAndFilter/GlobalUserInputSignalBlocker.h"
#include "OTWidgets/Dialog/CreateProjectDialog.h"
#include "OTWidgets/Dialog/MessageDialog.h"
#include "OTWidgets/Dialog/MessageBoxManager.h"
#include "OTWidgets/Header/HeaderFilterState.h"
#include "OTWidgets/Style/IconManager.h"
#include "OTWidgets/Style/GlobalColorStyle.h"
#include "OTWidgets/Style/StyledTextConverter.h"
#include "OTWidgets/Plot/PlotDataset.h"
#include "OTWidgets/Widgets/WidgetProperties.h"
#include "OTWidgets/Version/VersionGraphManager.h"
#include "OTWidgets/Menu/Menu.h"
#include "OTWidgets/Properties/PropertyGrid.h"
#include "OTWidgets/Properties/PropertyInput.h"
#include "OTWidgets/Properties/PropertyGridItem.h"
#include "OTWidgets/Properties/PropertyGridGroup.h"
#include "OTWidgets/Properties/PropertyInputDouble.h"
#include "OTWidgets/Properties/PropertyInputStringList.h"
#include "OTWidgets/Graphics/GraphicsItem.h"
#include "OTWidgets/Graphics/GraphicsView.h"
#include "OTWidgets/Graphics/GraphicsScene.h"
#include "OTWidgets/Graphics/GraphicsPicker.h"
#include "OTWidgets/Graphics/GraphicsItemLoader.h"
#include "OTWidgets/Graphics/GraphicsConnectionItem.h"
#include "OTWidgets/Widgets/Label.h"
#include "OTWidgets/Widgets/Table.h"
#include "OTWidgets/Widgets/TreeWidget.h"
#include "OTWidgets/Widgets/TextEditor.h"
#include "OTWidgets/Widgets/StyledSvgWidget.h"
#include "OTWidgets/WidgetView/PlotView.h"
#include "OTWidgets/WidgetView/TableView.h"
#include "OTWidgets/WidgetView/WidgetView.h"
#include "OTWidgets/WidgetView/TextEditorView.h"
#include "OTWidgets/WidgetView/WidgetViewDock.h"
#include "OTWidgets/WidgetView/BasicWidgetView.h"
#include "OTWidgets/WidgetView/GraphicsViewView.h"
#include "OTWidgets/WidgetView/PropertyGridView.h"
#include "OTWidgets/WidgetView/PlainTextEditView.h"
#include "OTWidgets/WidgetView/GraphicsPickerView.h"
#include "OTWidgets/WidgetView/GlobalWidgetViewManager.h"
#include "OTWidgets/WidgetView/VersionGraphManagerView.h"

// OpenTwin Viewer header
#include "OTViewer/PlotManagerView.h"

// OpenTwin Communication header
#include "OTCommunication/msg.h"
#include "OTCommunication/ActionTypes.h"
#include "OTCommunication/ServiceLogNotifier.h"

// OpenTwin Model Entities header
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/Properties/EntityPropertiesItems.h"

#include "akWidgets/aToolButtonWidget.h"

// ADS header
#include <ads/DockAreaWidget.h>

// Qt header
#include <QtCore/qfile.h>
#include <QtCore/qthread.h>
#include <QtCore/qprocess.h>
#include <QtGui/qscreen.h>
#include <QtGui/qclipboard.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qshortcut.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qapplication.h>

// C++ header
#include <thread>

// Definitions

using namespace ak;

const QString c_promtIcoError = "DialogError";
const QString c_promtIcoWarning = "DialogWarning";
const QString c_promtIcoInfo = "DialogInformation";
const QString c_promtIcoPath = "Default";

#define OBJ_ALIAS_MainWindow "Window.Main"
#define OBJ_ALIAS_DockOutput "Dock.Output"
#define OBJ_ALIAS_DockDebug "Dock.Debug"
#define OBJ_ALIAS_DockProperties "Dock.Properties"
#define OBJ_ALIAS_DockTree "Dock.Tree"
#define OBJ_ALIAS_BlockPicker "Dock.BlockPicker"

#define LOG_IN_IMAGE_NAME "OpenTwin"

#define WELCOME_SCREEN_ID_RECENTS 0
#define WELCOME_SCREEN_ID_OPEN 1
#define WELCOME_SCREEN_ID_NEW 2

#define STATE_NAME_VERSIONVIEWMODE "VersionView"
#define STATE_NAME_WINDOW "UISettings"
#define STATE_NAME_VIEW "ViewSettings"
#define STATE_NAME_COLORSTYLE "ColorStyle"
#define STATE_POS_X "WindowPosX"
#define STATE_POS_Y "WindowPosY"

#define COLOR_STYLE_NAME_DARK "Default_Dark"
#define COLOR_STYLE_NAME_DEFAULT "Default"

#define TITLE_DOCK_OUTPUT "Output"
#define TITLE_DOCK_PROJECTNAVIGATION "Project navigation"
#define TITLE_DOCK_PROPERTIES "Properties"

#define APP_SETTINGS_VERSION "1.0"
#define BUILD_INFO "OpenTwin - Build " + QString(__DATE__) + " - " + QString(__TIME__) + "\n\n"

#define WAITING_ANIMATION_NAME "OpenTwinLoading"

static AppBase* g_app{ nullptr };	//! The API manager

// #####################################################################################################################################################

// #####################################################################################################################################################

// #####################################################################################################################################################

AppBase::AppBase() :
	ot::ServiceBase(OT_INFO_SERVICE_TYPE_UI, OT_INFO_SERVICE_TYPE_UI),
	m_isInitialized(false),
	m_appIsRunning(false),
	m_uid(invalidUID),
	m_modelUid(invalidUID),
	m_viewerUid(invalidUID),
	m_viewerComponent(nullptr),
	m_mainWindow(invalidUID),
	m_ExternalServicesComponent(nullptr),
	m_widgetIsWelcome(false),
	m_projectStateIsModified(false),
	m_siteID(0),
	m_isDebug(false),
	m_shortcutManager(nullptr),
	m_graphicsPicker(nullptr),
	m_visible3D(false),
	m_visibleBlockPicker(false),
	m_propertyGrid(nullptr),
	m_projectNavigation(nullptr),
	m_output(nullptr),
	m_versionGraph(nullptr),
	m_state(AppState::NoState),
	m_welcomeScreen(nullptr),
	m_ttb(nullptr),
	m_statusBar(nullptr),
	m_lastFocusedView(nullptr),
	m_lastFocusedCentralView(nullptr),
	m_defaultView(nullptr),
	m_loginDialog(nullptr),
	m_outputWasHtml(false)
{
	m_currentStateWindow.viewShown = false;

	m_ExternalServicesComponent = new ExternalServicesComponent(this);

	this->setCustomDeleteLogNotifier(true);
	ot::LogDispatcher::instance().addReceiver(this);

	ot::MessageBoxManager::instance().setHandler(this);
}

AppBase::~AppBase()
{
	if (m_viewerComponent != nullptr) { delete m_viewerComponent; m_viewerComponent = nullptr; }
	if (m_ExternalServicesComponent != nullptr) { delete m_ExternalServicesComponent; m_ExternalServicesComponent = nullptr; }
	if (m_welcomeScreen != nullptr) { delete m_welcomeScreen; m_welcomeScreen = nullptr; }
}

// ###########################################################################################################################################################################################################################################################################################################################

// Base functions

bool AppBase::initialize()
{
	try
	{
		OTAssert(!m_isInitialized, "Application was already initialized");
		m_isInitialized = true;

		OT_UISERVICE_DEV_LOGGER_INIT;

		// Create UIDs for the main components
		m_uid = uiAPI::createUid();
		m_modelUid = uiAPI::createUid();
		m_viewerUid = uiAPI::createUid();

		if (ot::IconManager::fileExists("ProjectTemplates/DefaultIcon.png"))
		{
			ot::IconManager::setDefaultProjectIcon(ot::IconManager::getIcon("ProjectTemplates/DefaultIcon.png"));
		}
		else
		{
			OT_LOG_E("Default project type icon not found in ProjectTemplates folder");
		}

		// Connect color style change signal
		this->connect(&ot::GlobalColorStyle::instance(), &ot::GlobalColorStyle::currentStyleChanged, this, &AppBase::slotColorStyleChanged);

		// Initialize startup data
		QStringList args = QApplication::instance()->arguments();

		return true;

	}
	catch (const std::exception& e)
	{
		OT_LOG_E(e.what());
		return false;
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
		return false;
	}
}

bool AppBase::logIn()
{
	LogInDialog loginDia;
	m_loginDialog = &loginDia;
	loginDia.initialize();
	loginDia.showNormal();

	Q_EMIT logInDialogAvailable(m_loginDialog);

	if (loginDia.showDialog() != ot::Dialog::Ok)
	{
		m_loginDialog = nullptr;
		return false;
	}
	m_loginDialog = nullptr;

	OTAssert(loginDia.getLoginData().isValid(), "Invalid login data...");

	m_loginData = loginDia.getLoginData();

	ot::LogDispatcher::instance().setUserName(m_loginData.getUserName());

	this->startSessionRefreshTimer();

	m_state |= AppState::LoggedInState;

	// Now retreive information about the user collection
	UserManagement uM(m_loginData);
	m_currentUserCollection = uM.getUserSettingsCollection();

	// Create default UI
	OT_LOG_D("Creating default GUI");
	m_mainWindow = uiAPI::createWindow(m_uid);
	uiAPI::window::setTitle(m_mainWindow, getDefaultWindowTitle());
	uiAPI::window::setWindowIcon(m_mainWindow, ot::IconManager::getApplicationIcon());

	if (isNonInteractive())
	{
		auto* window = mainWindow();
		auto* blocker = ot::GlobalUserInputSignalBlocker::instance().getBlocker();
		QWidget* widget = window;
		while (widget)
		{
			blocker->addToWhitelist(widget);
			widget = widget->parentWidget();
		}

		ot::GlobalUserInputSignalBlocker::install();
	}

	// Create UI
	this->createUi();

	{
		uM.initializeNewSession();

		m_state |= AppState::RestoringSettingsState;

		m_currentStateWindow.window = uM.restoreSetting(STATE_NAME_WINDOW);
		m_currentStateWindow.view = uM.restoreSetting(STATE_NAME_VIEW);

		// Restore color style
		std::string cs = uM.restoreSetting(STATE_NAME_COLORSTYLE);

		if (ot::GlobalColorStyle::instance().hasStyle(cs))
		{
			ot::GlobalColorStyle::instance().setCurrentStyle(cs);
		}
		else if (!cs.empty())
		{
			OT_LOG_W("ColorStyle \"" + cs + "\" does not exist");
		}
		else if (ot::GlobalColorStyle::instance().hasStyle(ot::toString(ot::ColorStyleName::BrightStyle)))
		{
			ot::GlobalColorStyle::instance().setCurrentStyle(ot::toString(ot::ColorStyleName::BrightStyle));
		}
		else
		{
			QMessageBox msg(QMessageBox::Critical, "Assets missing", "Bright style does not exist. Please check your installation!", QMessageBox::Ok);
			msg.exec();
		}

		// Restore window state
		if (!uiAPI::window::restoreState(m_mainWindow, m_currentStateWindow.window, true))
		{
			m_currentStateWindow.window = "";
			uiAPI::window::showMaximized(m_mainWindow);
		}

		// Restore view state
		ViewStateCfg viewStateCfg = ViewStateCfg::fromJson(m_currentStateWindow.view);
		if (!viewStateCfg.getViewConfig().empty())
		{
			ot::GlobalWidgetViewManager::instance().restoreState(viewStateCfg.getViewConfig());
		}

		this->initializeDefaultUserSettings();

		m_state &= (~AppState::RestoringSettingsState);
	}

	// Create shortcut manager
	if (m_shortcutManager) delete m_shortcutManager;
	m_shortcutManager = new ShortcutManager;

	// Now check whether a project was specified in the start arguments
	StartArgumentParser args;
	if (args.parse())
	{
		if (args.getProjectNameToOpenSet())
		{
			std::string projName = args.getProjectNameToOpen();
			std::string projVersion = args.getProjectVersion();
			QMetaObject::invokeMethod(this, &AppBase::slotOpenSpecificProject, Qt::QueuedConnection, QString::fromStdString(projName), QString::fromStdString(projVersion));
		}
	}

	Q_EMIT loginSuccessful();

	return true;
}

bool AppBase::isInitialized() const { return m_isInitialized; }

std::shared_ptr<QSettings> AppBase::createSettingsInstance() const
{
	return std::shared_ptr<QSettings>(new QSettings("OpenTwin", "UserFrontend"));
}

// ###########################################################################################################################################################################################################################################################################################################################

// Component functions

void AppBase::setCurrentProjectIsModified(bool _isModified)
{
	assert(m_currentProjectInfo.getProjectName().length());	// No project is open
	QString title(m_currentProjectInfo.getProjectName().c_str());
	if (_isModified)
	{
		uiAPI::window::setTitle(m_mainWindow, title.append(" [modified] - " + getDefaultWindowTitle()));
	}
	else
	{
		uiAPI::window::setTitle(m_mainWindow, title.append(" - " + getDefaultWindowTitle()));
	}
	m_projectStateIsModified = _isModified;
}

bool AppBase::getCurrentProjectIsModified() const
{
	return m_projectStateIsModified || ot::GlobalWidgetViewManager::instance().getAnyViewContentModified();
}

aWindow* AppBase::mainWindow() const
{
	if (m_mainWindow == invalidUID)
	{
		OTAssert(0, "Window not created");
		return nullptr;
	}
	return uiAPI::object::get<aWindowManager>(m_mainWindow)->window();
}

ControlsManager* AppBase::controlsManager()
{
	OTAssertNullptr(m_ExternalServicesComponent);
	return m_ExternalServicesComponent->controlsManager();
}

LockManager* AppBase::lockManager()
{
	OTAssertNullptr(m_ExternalServicesComponent);
	return m_ExternalServicesComponent->lockManager();
}

// ###########################################################################################################################################################################################################################################################################################################################

// Scripting

bool AppBase::runJSScriptFromFile(const QString& _filePath)
{
	// Read file
	QFile scriptFile(_filePath);
	if (!scriptFile.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		OT_LOG_E("Failed to open script file: " + _filePath.toStdString());
		return false;
	}

	QByteArray data = scriptFile.readAll();
	scriptFile.close();

	return this->runJSScript(_filePath, data);
}

bool AppBase::runJSScript(const QString& _scriptName, const QString& _scriptData)
{
	if (m_scriptEngine == nullptr)
	{
		OT_LOG_D("Initializing script engine");
		m_scriptEngine = std::make_unique<ScriptEngine>(this);

		// Initialize script engine
		if (!m_scriptEngine->initialize(this))
		{
			return false;
		}
	}

	OT_LOG_D("Running script: " + _scriptName.toStdString());
	appendOutputMessageAPI("Running script: " + _scriptName.toStdString() + "\n");

	QJSValue result = m_scriptEngine->evaluate(_scriptData);
	if (result.isError())
	{
		OT_LOG_E("Script error at " + _scriptName.toStdString() + "::" + std::to_string(result.property("lineNumber").toInt()) + ": " + result.toString().toStdString());
		return false;
	}

	return true;
}

// ###########################################################################################################################################################################################################################################################################################################################

// Event handling

void AppBase::log(const ot::LogMessage& _message)
{
	static const ot::LogFlags flags = ot::ERROR_LOG | ot::WARNING_LOG | ot::TEST_LOG;
	if (_message.getFlags() & flags)
	{
		this->appendLogMessage(_message);
	}
}

void AppBase::userLog(const ot::LogMessage& _message)
{
	this->appendLogMessage(_message);
}

void AppBase::notify(UID _senderId, eventType _eventType, int _info1, int _info2)
{
	try
	{
		// Main window
		if (_senderId == m_mainWindow)
		{
			if (_eventType & etTabToolbarChanged)
			{
				// The clicked event occurs before the tabs are changed
				if (_info1 == 0 && !m_widgetIsWelcome)
				{
					uiAPI::window::setCentralWidget(m_mainWindow, m_welcomeScreen->getQWidget());
					m_widgetIsWelcome = true;
					m_welcomeScreen->slotRefreshProjectList();
				}
				else if (m_widgetIsWelcome)
				{
					// Changing from welcome screen to other tabView
					uiAPI::window::setCentralWidget(m_mainWindow, ot::GlobalWidgetViewManager::instance().getDockManager());
					m_currentStateWindow.viewShown = true;
					m_widgetIsWelcome = false;
				}
			}
		}
	}
	catch (const aException& e)
	{
		OT_LOG_E(e.getWhat());
		throw aException(e, "AppBase::eventCallback()");
	}
	catch (const std::exception& e)
	{
		OT_LOG_E(e.what());
		throw aException(e.what(), "AppBase::eventCallback()");
	}
	catch (...)
	{
		OT_LOG_E("Unknown error");
		throw aException("Unknown error", "AppBase::eventCallback()");
	}
}

bool AppBase::closeEvent()
{
	if (m_mainWindow != invalidUID)
	{
		if (uiAPI::window::getCurrentTabToolBarTab(m_mainWindow) != 0)
		{
			m_currentStateWindow.window = uiAPI::window::saveState(m_mainWindow);
		}
		else
		{
			m_currentStateWindow.window = uiAPI::window::saveState(m_mainWindow, m_currentStateWindow.window);
		}

		if (m_currentStateWindow.viewShown)
		{
			ViewStateCfg viewStateCfg;
			viewStateCfg.setViewConfig(ot::GlobalWidgetViewManager::instance().saveState());
			m_currentStateWindow.view = viewStateCfg.toJson();
		}
	}

	if (this->getCurrentProjectIsModified())
	{
		std::string msg("You have unsaved changes at the project \"" +
			m_currentProjectInfo.getProjectName() +
			"\".\nDo you want to save them now?\nUnsaved changes will be lost.");

		ot::MessageDialogCfg::BasicButton result = this->showPrompt("Exit Application", msg, "", ot::MessageDialogCfg::Warning, ot::MessageDialogCfg::Yes | ot::MessageDialogCfg::No | ot::MessageDialogCfg::Cancel);

		if (result & ot::MessageDialogCfg::Cancel)
		{
			return false;
		}
		else if (result & ot::MessageDialogCfg::Yes)
		{
			m_ExternalServicesComponent->saveProject();
		}
	}

	// Store current UI settings
	{
		UserManagement uM(m_loginData);
		uM.storeSetting(STATE_NAME_WINDOW, m_currentStateWindow.window);
		uM.storeSetting(STATE_NAME_VIEW, m_currentStateWindow.view);

		m_welcomeScreen->storeViewModeSetting(uM);
	}

	// Close the project
	m_ExternalServicesComponent->closeProject(false);
	m_state &= (~AppState::ProjectOpenState);

	// Close all views to avoid dangling pointers in viewer
	m_versionGraph = nullptr;
	this->closeAllViewerTabs();
	ot::GlobalWidgetViewManager::instance().closeViews();

	return true;
}

bool AppBase::createNewProjectInDatabase(const QString& _projectName, const QString& _projectType)
{
	ProjectManagement pManager(m_loginData);

	assert(pManager.InitializeConnection()); // Failed to connect
	return pManager.createProject(_projectName.toStdString(), _projectType.toStdString(), m_loginData.getUserName(), "");
}

void AppBase::exportProjectWorker(std::string selectedProjectName, std::string exportFileName)
{
	ProjectManagement pManager(m_loginData);

	assert(pManager.InitializeConnection()); // Failed to connect

	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarVisibility, Qt::QueuedConnection, QString("Exporting project"), true, false);
	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarValue, Qt::QueuedConnection, 0);

	std::string error = pManager.exportProject(selectedProjectName, exportFileName, this);

	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarVisibility, Qt::QueuedConnection, QString("Exporting project"), false, false);

	QMetaObject::invokeMethod(this, &AppBase::slotLockUI, Qt::QueuedConnection, false);

	if (!error.empty())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotShowErrorPrompt, Qt::QueuedConnection, std::string("Export Project To File"), error, std::string());
	}
	else
	{
		std::string success = "Project exported successfully: " + exportFileName;

		QMetaObject::invokeMethod(this, &AppBase::slotShowInfoPrompt, Qt::QueuedConnection, std::string("Export Project To File"), success, std::string());
	}
}

void AppBase::importProject()
{
	slotLockUI(true);

	// Show the import file selector 
	QString importFileName = QFileDialog::getOpenFileName(
		nullptr,
		"Import Project From File",
		QDir::currentPath(),
		QString("*.otproj ;; All files (*.*)"));

	if (!importFileName.isEmpty())
	{
		// Now import the selected project from the file

		ProjectManagement pManager(m_loginData);

		assert(pManager.InitializeConnection()); // Failed to connect

		QFileInfo info(importFileName);
		std::string projName = info.baseName().toStdString();

		bool canBeDeleted = false;
		if (pManager.projectExists(projName, canBeDeleted))
		{
			std::string projNameBase = projName;
			int count = 1;

			do
			{
				projName = projNameBase + "_" + std::to_string(count);
				count++;

			}
			while (pManager.projectExists(projName, canBeDeleted));
		}

		std::thread workerThread(&AppBase::importProjectWorker, this, projName, m_loginData.getUserName(), importFileName.toStdString());
		workerThread.detach();
	}
	else
	{
		slotLockUI(false);
	}
}

void AppBase::manageGroups()
{
	slotLockUI(true);

	ManageGroups groupManager(m_loginData.getAuthorizationUrl(), m_welcomeScreen->getQWidget());

	groupManager.showDialog();

	slotLockUI(false);
}

void AppBase::exportLogs()
{
	if (m_loginData.getUserName().empty())
	{
		OT_LOG_E("User name empty");
		return;
	}

	if (ot::ServiceLogNotifier::instance().loggingServiceURL().empty())
	{
		OT_LOG_E("Logger service url empty");
		this->slotShowErrorPrompt("Export Log", "Logger service not found", "");
		return;
	}

	// Pull logs from logger
	ot::JsonDocument requestDoc;
	requestDoc.AddMember(OT_ACTION_MEMBER, OT_ACTION_CMD_GetUserLogs, requestDoc.GetAllocator());
	requestDoc.AddMember(OT_ACTION_PARAM_USER_NAME, ot::JsonString(m_loginData.getUserName(), requestDoc.GetAllocator()), requestDoc.GetAllocator());

	std::string response;
	if (!ot::msg::send("", ot::ServiceLogNotifier::instance().loggingServiceURL(), ot::EXECUTE_ONE_WAY_TLS, requestDoc.toJson(), response, ot::msg::defaultTimeout, ot::msg::NoRequestFlags))
	{
		this->slotShowErrorPrompt("Error", "Failed to send request to Logger Service.", "");
		return;
	}

	// Deserialize
	ot::ReturnMessage responseMessage = ot::ReturnMessage::fromJson(response);

	if (responseMessage != ot::ReturnMessage::Ok)
	{
		OT_LOG_E("Invalid response: " + responseMessage.getWhat());
		this->slotShowErrorPrompt("Export Log", "Invalid response from logger service", "Received response: " + response);
		return;
	}

	ot::JsonDocument messagesDoc;
	if (!messagesDoc.fromJson(responseMessage.getWhat()))
	{
		OT_LOG_E("Invalid response syntax");
		this->slotShowErrorPrompt("Export Log", "Invalid response syntax from logger service", "Received response: " + response);
		return;
	}

	std::list<ot::LogMessage> messages;
	for (ot::JsonSizeType i = 0; i < messagesDoc.Size(); i++)
	{
		ot::LogMessage msg;
		msg.setFromJsonObject(ot::json::getObject(messagesDoc.constRef(), i));
		messages.push_back(msg);
	}

	if (messages.empty())
	{
		this->slotShowInfoPrompt("Export Log", "No log messages to export", "");
		return;
	}

	std::string exportString = ot::exportLogMessagesToString(messages);

	std::shared_ptr<QSettings> settings = this->createSettingsInstance();
	QString exportName = settings->value("ExportLogPath", QString()).toString();
	exportName = QFileDialog::getSaveFileName(this->mainWindow(), "Export Log", exportName, "OpenTwin log file (*.otlog.json)");
	if (exportName.isEmpty())
	{
		return;
	}

	QFile file(exportName);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		OT_LOG_E("Failed to open file for writing");
		this->slotShowErrorPrompt("Export Log", "Failed to open log file for writing.", "File: \"" + exportName.toStdString() + "\"");
		return;
	}

	file.write(exportString.c_str());
	file.close();

	settings->setValue("ExportLogPath", exportName);

	this->slotShowInfoPrompt("Export Log", "Log files written to file \"" + exportName.toStdString() + "\"", "");
}

void AppBase::importProjectWorker(std::string projectName, std::string currentUser, std::string importFileName)
{
	ProjectManagement pManager(m_loginData);

	assert(pManager.InitializeConnection()); // Failed to connect

	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarVisibility, Qt::QueuedConnection, QString("Importing project"), true, false);
	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarValue, Qt::QueuedConnection, 0);

	std::string error = pManager.importProject(projectName, currentUser, importFileName, this);

	QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarVisibility, Qt::QueuedConnection, QString("Importing project"), false, false);

	QMetaObject::invokeMethod(this, &AppBase::slotLockUI, Qt::QueuedConnection, false);

	if (!error.empty())
	{
		pManager.deleteProject(projectName);

		QMetaObject::invokeMethod(this, &AppBase::slotShowErrorPrompt, Qt::QueuedConnection, std::string("Import Project From File"), error, std::string());
	}
	else
	{
		UserManagement manager(m_loginData);
		assert(manager.checkConnection()); // Failed to connect
		manager.addRecentProject(projectName);

		QMetaObject::invokeMethod(this, &AppBase::refreshWelcomeScreen, Qt::QueuedConnection);

		std::string success = "Project imported successfully: " + projectName;

		QMetaObject::invokeMethod(this, &AppBase::slotShowInfoPrompt, Qt::QueuedConnection, std::string("Import Project From File"), success, std::string());
	}
}

void AppBase::initializeDefaultUserSettings()
{
	ot::PropertyGridCfg frontendSettings;
	ot::PropertyGroup* appearance = new ot::PropertyGroup("Appearance");
	std::list<std::string> opt;
	opt.push_back(ot::toString(ot::ColorStyleName::BrightStyle));
	opt.push_back(ot::toString(ot::ColorStyleName::DarkStyle));
	opt.push_back(ot::toString(ot::ColorStyleName::BlueStyle));

	ot::PropertyStringList* colorStyle = new ot::PropertyStringList("Color Style", ot::GlobalColorStyle::instance().getCurrentStyleName(), opt);
	appearance->addProperty(colorStyle);

	frontendSettings.addRootGroup(appearance);
	UserSettings::instance().addSettings("General", frontendSettings);
}

void AppBase::frontendSettingsChanged(const ot::Property* _property)
{
	if (_property->getPropertyPath() == "Appearance/Color Style")
	{
		const ot::PropertyStringList* actualProperty = dynamic_cast<const ot::PropertyStringList*>(_property);
		if (!actualProperty)
		{
			OT_LOG_E("Property cast failed");
			return;
		}
		if (ot::GlobalColorStyle::instance().hasStyle(actualProperty->getCurrent()))
		{
			ot::GlobalColorStyle::instance().setCurrentStyle(actualProperty->getCurrent());
		}
	}
}

void AppBase::viewerSettingsChanged(const ot::Property* _property)
{
	if (m_viewerComponent)
	{
		m_viewerComponent->settingsItemChanged(_property);
	}
	else
	{
		OTAssert(0, "No viewer component found");
	}
}

void AppBase::settingsChanged(const std::string& _owner, const ot::Property* _property)
{
	if (_owner == "General")
	{
		this->frontendSettingsChanged(_property);
		this->initializeDefaultUserSettings();
		return;
	}
	else if (_owner == VIEWER_SETTINGS_NAME)
	{
		this->viewerSettingsChanged(_property);
		return;
	}

	ServiceDataUi* serviceInfo = m_ExternalServicesComponent->getServiceFromName(_owner);
	if (!serviceInfo)
	{
		OT_LOG_E("Service \"" + _owner + "\" not found");
		return;
	}

	ot::Property* newProperty = _property->createCopyWithParents();
	OTAssertNullptr(newProperty->getRootGroup());
	ot::PropertyGridCfg newConfig;
	newConfig.addRootGroup(newProperty->getRootGroup());

	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_SettingsItemChanged, doc.GetAllocator()), doc.GetAllocator());

	ot::JsonObject configObj;
	newConfig.addToJsonObject(configObj, doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Config, configObj, doc.GetAllocator());

	std::string responseStr;
	m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::QUEUE, serviceInfo->getServiceURL(), doc, responseStr);
	ot::ReturnMessage response = ot::ReturnMessage::fromJson(responseStr);
	if (response != ot::ReturnMessage::Ok)
	{
		OT_LOG_E("Sending settings change to service \"" + _owner + "\" failed: " + response.getWhat());
	}
}

void AppBase::setWaitingAnimationVisible(bool flag) const
{
	ak::uiAPI::window::setWaitingAnimationVisible(m_mainWindow, flag);
}

void AppBase::renameEntity(const std::string& _fromPath, const std::string& _toPath)
{
	// Ensure a change has occured
	if (_fromPath == _toPath)
	{
		return;
	}

	// Update views in view manager
	ot::GlobalWidgetViewManager::instance().renameView(_fromPath, _toPath);

	// Update views in local map

	// Graphics
	auto graphicsIt = m_graphicsViews.find(_fromPath);
	if (graphicsIt != m_graphicsViews.end())
	{
		auto check = m_graphicsViews.find(_toPath);
		if (check != m_graphicsViews.end())
		{
			OT_LOG_E("A graphics view with the new name already exists. Renaming entity partially failed { \"From\": \"" + _fromPath + "\", \"To\": \"" + _toPath + "\" }");
		}
		else
		{
			m_graphicsViews.insert_or_assign(_toPath, graphicsIt->second);
			m_graphicsViews.erase(_fromPath);
		}
	}

	// Items in graphics view
	for (auto& it : m_graphicsViews)
	{
		it.second->getGraphicsView()->renameItem(_fromPath, _toPath);
	}

	// TextEdit
	auto textIt = m_textEditors.find(_fromPath);
	if (textIt != m_textEditors.end())
	{
		auto check = m_textEditors.find(_toPath);
		if (check != m_textEditors.end())
		{
			OT_LOG_E("A text edit with the new name already exists. Renaming entity partially failed { \"From\": \"" + _fromPath + "\", \"To\": \"" + _toPath + "\" }");
		}
		else
		{
			m_textEditors.insert_or_assign(_toPath, textIt->second);
			m_textEditors.erase(_fromPath);
		}
	}

	// Tables
	auto tableIt = m_tables.find(_fromPath);
	if (tableIt != m_tables.end())
	{
		auto check = m_tables.find(_toPath);
		if (check != m_tables.end())
		{
			OT_LOG_E("A table with the new name already exists. Renaming entity partially failed { \"From\": \"" + _fromPath + "\", \"To\": \"" + _toPath + "\" }");
		}
		else
		{
			m_tables.insert_or_assign(_toPath, tableIt->second);
			m_tables.erase(_fromPath);
		}
	}

	// Plots
	auto plotIt = m_plots.find(_fromPath);
	if (plotIt != m_plots.end())
	{
		auto check = m_plots.find(_toPath);
		if (check != m_plots.end())
		{
			OT_LOG_E("A plot with the new name already exists. Renaming entity partially failed { \"From\": \"" + _fromPath + "\", \"To\": \"" + _toPath + "\" }");
		}
		else
		{
			m_plots.insert_or_assign(_toPath, plotIt->second);
			m_plots.erase(_fromPath);
		}
	}

	// Update curve names in plots
	for (auto& it : m_plots)
	{
		it.second->getPlot()->renameDataset(_fromPath, _toPath);
	}

	// Finally update entity path in viewer
	ViewerAPI::renameEntityPath(_fromPath, _toPath);

}

// ###########################################################################################################################################################################################################################################################################################################################

// 

void AppBase::createUi()
{
	// From this point on exceptions can be displayed in a message box since the UI is created
	try
	{
		try
		{
			m_statusBar = new StatusBarManager(this->mainWindow());

			OT_LOG_D("Creating UI");

			// ########################################################################

			// Setup UI

			uiAPI::window::addEventHandler(m_mainWindow, this);

			ak::aWindowManager* windowManager = uiAPI::object::get<ak::aWindowManager>(m_mainWindow);
			OTAssertNullptr(windowManager);

			// #######################################################################

			// Setup tab toolbar
			m_ttb = new ToolBar(this);

			if (m_scriptEngine)
			{
				m_scriptEngine->registerToolBar(m_ttb);
			}

			Q_EMIT toolBarAvailable(m_ttb);

			// #######################################################################

			// Create dock views
			OT_LOG_D("Creating views");

			QWidget* dockManagerWidget = ot::GlobalWidgetViewManager::instance().getDockManager();

			QWidget* defaultWidget = new QWidget;
			QGridLayout* defaultWidgetLayout = new QGridLayout(defaultWidget);
			ot::StyledSvgWidget* logoWidget = new ot::StyledSvgWidget("Application/OpenTwinBackground.svg", defaultWidget);
			logoWidget->setMaintainAspectRatio(true);
			logoWidget->setFixedSize(512, 512);
			defaultWidgetLayout->addWidget(logoWidget, 1, 1);
			defaultWidgetLayout->setColumnStretch(0, 1);
			defaultWidgetLayout->setColumnStretch(2, 1);
			defaultWidgetLayout->setRowStretch(0, 1);
			defaultWidgetLayout->setRowStretch(2, 1);

			m_defaultView = new ot::BasicWidgetView(defaultWidget, dockManagerWidget);
			m_defaultView->setViewData(ot::WidgetViewBase("Debug", "OpenTwin", ot::WidgetViewBase::Default, ot::WidgetViewBase::CustomView, ot::WidgetViewBase::ViewIsCentral));
			m_defaultView->setViewIsPermanent(true);
			m_defaultView->getViewDockWidget()->setFeature(ads::CDockWidget::NoTab, true);

			m_output = new ot::PlainTextEditView(dockManagerWidget);
			m_output->setViewData(ot::WidgetViewBase(TITLE_DOCK_OUTPUT, TITLE_DOCK_OUTPUT, ot::WidgetViewBase::Bottom, ot::WidgetViewBase::ViewText, ot::WidgetViewBase::ViewIsSide | ot::WidgetViewBase::ViewDefaultCloseHandling | ot::WidgetViewBase::ViewIsCloseable));
			m_output->setViewIsPermanent(true);
			m_output->getPlainTextEdit()->setContextMenuPolicy(Qt::CustomContextMenu);
			//m_output->getViewDockWidget()->setFeature(ads::CDockWidget::DockWidgetClosable, true);
			this->connect(m_output->getPlainTextEdit(), &ot::PlainTextEdit::customContextMenuRequested, this, &AppBase::slotShowOutputContextMenu);

			m_propertyGrid = new ot::PropertyGridView(dockManagerWidget);
			m_propertyGrid->setViewData(ot::WidgetViewBase(TITLE_DOCK_PROPERTIES, TITLE_DOCK_PROPERTIES, ot::WidgetViewBase::Left, ot::WidgetViewBase::ViewProperties, ot::WidgetViewBase::ViewIsSide | ot::WidgetViewBase::ViewDefaultCloseHandling | ot::WidgetViewBase::ViewIsCloseable));
			m_propertyGrid->setViewIsPermanent(true);
			//m_propertyGrid->getPropertyGrid()->getViewDockWidget()->setFeature(ads::CDockWidget::DockWidgetClosable, true);

			m_projectNavigation = new ot::NavigationTreeView(dockManagerWidget);
			m_projectNavigation->setViewData(ot::WidgetViewBase(TITLE_DOCK_PROJECTNAVIGATION, TITLE_DOCK_PROJECTNAVIGATION, ot::WidgetViewBase::Left, ot::WidgetViewBase::ViewNavigation, ot::WidgetViewBase::ViewIsSide | ot::WidgetViewBase::ViewDefaultCloseHandling | ot::WidgetViewBase::ViewIsCloseable));
			m_projectNavigation->setViewIsPermanent(true);

			this->connect(m_projectNavigation, &ot::NavigationTreeView::copyRequested, this, &AppBase::slotCopyRequested);
			this->connect(m_projectNavigation, &ot::NavigationTreeView::pasteRequested, this, &AppBase::slotPasteRequested);

			//m_projectNavigation->getTree()->getViewDockWidget()->setFeature(ads::CDockWidget::DockWidgetClosable, true);

			m_graphicsPicker = new ot::GraphicsPickerView(dockManagerWidget);
			m_graphicsPicker->setViewData(ot::WidgetViewBase("Block Picker", "Block Picker", ot::WidgetViewBase::Right, ot::WidgetViewBase::ViewGraphicsPicker, ot::WidgetViewBase::ViewIsSide | ot::WidgetViewBase::ViewDefaultCloseHandling | ot::WidgetViewBase::ViewIsCloseable));
			m_graphicsPicker->setViewIsPermanent(true);
			//m_graphicsPicker->getGraphicsPicker()->setInitialiDockLocation(ot::WidgetViewCfg::Left);
			//m_graphicsPicker->getGraphicsPicker()->getViewDockWidget()->setFeature(ads::CDockWidget::DockWidgetClosable, true);

			m_graphicsPickerManager.setPicker(m_graphicsPicker->getGraphicsPicker());

			// #######################################################################

			// Create widgets
			OT_LOG_D("Seting up widgets");

			{
				QFont f = m_output->getPlainTextEdit()->font();
				f.setFamily("Courier");
				f.setFixedPitch(true);
				m_output->getPlainTextEdit()->setFont(f);

				m_output->getPlainTextEdit()->appendPlainText(BUILD_INFO);
			}

			UserManagement uM(m_loginData);
			m_welcomeScreen = new WelcomeWidget(m_ttb->getStartPage(), uM, nullptr);

			this->connect(m_welcomeScreen, &WelcomeWidget::createProjectRequest, this, &AppBase::slotCreateProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::openProjectRequest, this, &AppBase::slotOpenProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::copyProjectRequest, this, &AppBase::slotCopyProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::renameProjectRequest, this, &AppBase::slotRenameProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::deleteProjectRequest, this, &AppBase::slotDeleteProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::exportProjectRequest, this, &AppBase::slotExportProject);
			this->connect(m_welcomeScreen, &WelcomeWidget::projectAccessRequest, this, &AppBase::slotManageProjectAccess);
			this->connect(m_welcomeScreen, &WelcomeWidget::projectOwnerRequest, this, &AppBase::slotManageProjectOwner);

			m_projectNavigation->getTree()->setChildItemsVisibleWhenApplyingFilter(true);
			m_projectNavigation->getTree()->setAutoSelectAndDeselectChildrenEnabled(true);
			m_projectNavigation->getTree()->setMultiSelectionEnabled(true);
			m_projectNavigation->getTree()->setFilterVisible(true);
			m_projectNavigation->getTree()->setSortingEnabled(true);

			m_output->getPlainTextEdit()->setReadOnly(true);
			m_output->getPlainTextEdit()->setAutoScrollToBottomEnabled(true);

			m_welcomeScreen->slotRefreshProjectList();

			// #######################################################################

			// Display docks
			OT_LOG_D("Settings up dock window visibility");

			ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_defaultView);
			m_defaultView->setAsCurrentViewTab();
			ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_output);
			ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_projectNavigation);
			ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_propertyGrid);

			ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_graphicsPicker);

			ot::GlobalWidgetViewManager::instance().setConfigFlags(
				ot::WidgetViewManager::InputFocusCentralViewOnFocusChange |
				ot::WidgetViewManager::IgnoreInputFocusOnViewInsert |
				ot::WidgetViewManager::UseBestAreaFinderOnViewInsert
			);

			m_projectNavigation->setAsCurrentViewTab();

			uiAPI::window::setCentralWidget(m_mainWindow, m_welcomeScreen->getQWidget());
			//uiAPI::window::setCentralWidget(m_mainWindow, m_oldWelcomeScreen->widget());
			//uiAPI::window::setCentralWidget(m_mainWindow, m_widgets.welcomeScreen);
			m_widgetIsWelcome = true;

			// #######################################################################

			// Set Alias
			uiAPI::object::get<aWindowManager>(m_mainWindow)->SetObjectName(OBJ_ALIAS_MainWindow);

			// #######################################################################

			// Register notifier
			this->connect(m_propertyGrid->getPropertyGrid(), &ot::PropertyGrid::propertiesChanged, this, &AppBase::slotPropertyGridValuesChanged);
			this->connect(m_propertyGrid->getPropertyGrid(), &ot::PropertyGrid::propertyTemporarlyChanged, this, &AppBase::slotPropertyGridValueTemporarlyChanged);
			this->connect(m_propertyGrid->getPropertyGrid(), &ot::PropertyGrid::temporaryChangesCleared, this, &AppBase::slotPropertyGridTemporaryChangesCleared);
			this->connect(m_propertyGrid->getPropertyGrid(), &ot::PropertyGrid::propertyDeleteRequested, this, &AppBase::slotPropertyGridValueDeleteRequested);

			this->connect(m_projectNavigation->getTree(), &ak::aTreeWidget::selectionChangeCompleted, this, &AppBase::slotTreeItemSelectionChanged);
			this->connect(m_projectNavigation->getTree(), &ak::aTreeWidget::itemTextChanged, this, &AppBase::slotTreeItemTextChanged);
			this->connect(m_projectNavigation->getTree(), &ak::aTreeWidget::itemFocused, this, &AppBase::slotTreeItemFocused);
			this->connect(&m_navigationManager, &ot::NavigationSelectionManager::selectionHasChanged, this, &AppBase::slotHandleSelectionHasChanged);

			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::viewAdded, this, &AppBase::slotViewAdded);
			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::viewFocusChanged, this, &AppBase::slotViewFocusChanged);
			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::viewCloseRequested, this, &AppBase::slotViewCloseRequested);
			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::viewTabClicked, this, &AppBase::slotViewTabClicked);
			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::viewDataModifiedChanged, this, &AppBase::slotViewDataModifiedChanged);
			this->connect(&ot::GlobalWidgetViewManager::instance(), &ot::WidgetViewManager::multiCloseViewsCompleted, this, &AppBase::multicloseViewsCompleted);

			uiAPI::registerUidNotifier(m_mainWindow, this);

			// #######################################################################

			// Create the viewer component
			OT_LOG_D("Creating viewer component");

			m_viewerComponent = new ViewerComponent();
			ViewerAPI::setFrontendAPI(m_viewerComponent);

			m_viewerComponent->setDataBaseConnectionInformation(m_loginData.getDatabaseUrl(), m_loginData.getSessionUser(), m_loginData.getSessionPassword());

			OT_LOG_D("Reading fonts");
			QString fontPath = QCoreApplication::applicationDirPath();
			fontPath.append("/fonts/Vera.ttf");
			if (!QFile::exists(fontPath))
			{
				fontPath = QString::fromStdString(ot::OperatingSystem::getEnvironmentVariableString("OPENTWIN_DEV_ROOT")) + "/Assets/Fonts/Vera.ttf";
				if (!QFile::exists(fontPath))
				{
					OT_LOG_E("Font does not exist: " + fontPath.toStdString());

					assert(0); // Environment path does not exist aswell
				}
			}

			m_viewerComponent->setFontPath(fontPath);

			m_contextMenuManager.initialize(this);

			// #######################################################################
			uiAPI::window::setWaitingAnimation(m_mainWindow, WAITING_ANIMATION_NAME);

			// Add default items to lock manager
			auto lockManager = m_ExternalServicesComponent->lockManager();

			ot::LockTypes f(ot::LockType::All);
			f.set(ot::LockType::ModelWrite);
			lockManager->registerLockable(this->getBasicServiceInformation(), m_welcomeScreen, f);

			f.set(ot::LockType::Properties);
			lockManager->uiElementCreated(this->getBasicServiceInformation(), m_propertyGrid->getPropertyGrid(), f);

			if (m_graphicsPicker)
			{
				lockManager->uiViewCreated(this->getBasicServiceInformation(), m_graphicsPicker, f);
			}

			f.remove(ot::LockType::Properties);
			f.set(ot::LockType::NavigationAll);
			f.set(ot::LockType::NavigationWrite);
			lockManager->uiElementCreated(this->getBasicServiceInformation(), m_projectNavigation->getTree(), f);

			// Update status
			uiAPI::setSurfaceFormatDefaultSamplesCount(4);
			OT_LOG_D("UI creation completed");

			// Display logged in user state
			m_statusBar->get()->showStateMessage("Logged in as: " + QString::fromStdString(m_loginData.getUserName()));
			m_statusBar->get()->hideStateMessageDelayed(10000);
			m_loginData.getUserName();
		}
		catch (const aException& e)
		{
			throw aException(e, "ini()");
		}
		catch (const std::exception& e)
		{
			throw aException(e.what(), "ini()");
		}
		catch (...)
		{
			throw aException("Unknown error", "ini()");
		}
	}
	catch (const std::exception& e)
	{
		this->slotShowErrorPrompt("Critical Error", "UI setup failed", e.what());
	}
}

void AppBase::setDebug(bool _debug) { m_isDebug = _debug; }

bool AppBase::debug() const { return m_isDebug; }

std::string AppBase::getDebugInformation() const
{
	using namespace ot;
	JsonDocument doc;

	// Add basic information

	JsonArray stateArr;
	if (m_state & AppState::RestoringSettingsState)
	{
		stateArr.PushBack(JsonString("RestoringSettingsState", doc.GetAllocator()), doc.GetAllocator());
	}
	if (m_state & AppState::LoggedInState)
	{
		stateArr.PushBack(JsonString("LoggedInState", doc.GetAllocator()), doc.GetAllocator());
	}
	if (m_state & AppState::ProjectOpenState)
	{
		stateArr.PushBack(JsonString("ProjectOpenState", doc.GetAllocator()), doc.GetAllocator());
	}
	doc.AddMember("State", stateArr, doc.GetAllocator());

	JsonArray viewHandlingArr;
	if (m_viewHandling & ViewHandlingFlag::SkipEntitySelection)
	{
		viewHandlingArr.PushBack(JsonString("SkipEntitySelection", doc.GetAllocator()), doc.GetAllocator());
	}
	if (m_viewHandling & ViewHandlingFlag::SkipViewHandling)
	{
		viewHandlingArr.PushBack(JsonString("SkipViewHandling", doc.GetAllocator()), doc.GetAllocator());
	}
	doc.AddMember("ViewHandling", viewHandlingArr, doc.GetAllocator());

	doc.AddMember("UIUrl", JsonString(m_uiServiceURL, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("SiteID", m_siteID, doc.GetAllocator());
	doc.AddMember("RelayUrl", JsonString(m_relayURLs, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("ProjectName", JsonString(m_currentProjectInfo.getProjectName(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("ProjectType", JsonString(m_currentProjectInfo.getProjectType(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("CollectionName", JsonString(m_currentProjectInfo.getCollectionName(), doc.GetAllocator()), doc.GetAllocator());

	doc.AddMember("UserCollection", JsonString(m_currentUserCollection, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("SessionServiceURL", JsonString(m_sessionServiceURL, doc.GetAllocator()), doc.GetAllocator());

	doc.AddMember("AppIsRunning", m_appIsRunning, doc.GetAllocator());
	doc.AddMember("IsInitialized", m_isInitialized, doc.GetAllocator());
	doc.AddMember("IsDebug", m_isDebug, doc.GetAllocator());
	doc.AddMember("IsWelcomeScreenVisible", m_widgetIsWelcome, doc.GetAllocator());

	doc.AddMember("ProjectStateModified", m_projectStateIsModified, doc.GetAllocator());

	JsonObject loginDataObj;
	loginDataObj.AddMember("GSSUrl", JsonString(m_loginData.getGss().getConnectionUrl().toStdString(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("DatabaseUrl", JsonString(m_loginData.getDatabaseUrl(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("AuthorizationUrl", JsonString(m_loginData.getAuthorizationUrl(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("UserName", JsonString(m_loginData.getUserName(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("UserPassword", JsonString(m_loginData.getUserPassword(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("EncryptedUserPassword", JsonString(m_loginData.getEncryptedUserPassword(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("SessionUser", JsonString(m_loginData.getSessionUser(), doc.GetAllocator()), doc.GetAllocator());
	loginDataObj.AddMember("SessionPassword", JsonString(m_loginData.getSessionPassword(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("LoginData", loginDataObj, doc.GetAllocator());

	JsonObject windowStateObj;
	windowStateObj.AddMember("ViewShown", m_currentStateWindow.viewShown, doc.GetAllocator());
	windowStateObj.AddMember("WindowState", JsonString(m_currentStateWindow.window, doc.GetAllocator()), doc.GetAllocator());
	windowStateObj.AddMember("ViewState", JsonString(m_currentStateWindow.view, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember("WindowState", windowStateObj, doc.GetAllocator());

	// Lock manager

	LockManager* lm = m_ExternalServicesComponent->lockManager();
	if (lm)
	{
		JsonObject lockManagerObj;
		lm->getDebugInformation(lockManagerObj, doc.GetAllocator());
		doc.AddMember("LockManager", lockManagerObj, doc.GetAllocator());
	}
	else
	{
		doc.AddMember("LockManager", ot::JsonNullValue(), doc.GetAllocator());
	}

	// Widget view manager

	JsonObject widgetViewManagerObj;
	ot::GlobalWidgetViewManager::instance().getDebugInformation(widgetViewManagerObj, doc.GetAllocator());
	doc.AddMember("WidgetViewManager", widgetViewManagerObj, doc.GetAllocator());

	// Viewer component

	JsonObject viewerComponentObj;
	if (m_viewerComponent)
	{
		m_viewerComponent->getDebugInformation(viewerComponentObj, doc.GetAllocator());
	}
	doc.AddMember("ViewerComponent", viewerComponentObj, doc.GetAllocator());

	return doc.toJson();
}

ModelUIDtype AppBase::createModel()
{
	ViewerUIDtype view = m_viewerComponent->createModel();
	//NOTE, modeIDs will not be used in the future
	m_viewerComponent->setDataModel(view, 1);
	return view;
}

ViewerUIDtype AppBase::createView(ModelUIDtype _modelUID, const std::string& _projectName)
{
	// Get DPI Ratio

	double DPIRatio = uiAPI::window::devicePixelRatio();

	ot::Color col(255, 255, 255);
	ot::Color overlayCol;

	QWidget* viewManagerWidget = ot::GlobalWidgetViewManager::instance().getDockManager();

	ViewerUIDtype viewID = m_viewerComponent->createViewer(_modelUID, DPIRatio, DPIRatio,
		col.r(), col.g(), col.b(), overlayCol.r(), overlayCol.g(), overlayCol.b(), viewManagerWidget);

	//NOTE, in future need to store tab information
	QString text3D = determineAvailableViewTabText("3D");
	QString textVersion = determineAvailableViewTabText("Versions");

	if (getVisible3D())
	{
		ot::WidgetView* wv = m_viewerComponent->getViewerWidget(viewID);
		wv->setViewData(ot::WidgetViewBase(text3D.toStdString(), text3D.toStdString(), ot::WidgetViewBase::View3D, ot::WidgetViewBase::ViewIsCentral));

		ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), wv, ot::WidgetView::KeepCurrentFocus);
	}
	else
	{
		m_viewerComponent->getViewerWidget(viewID)->getViewWidget()->setVisible(false);
	}

	{
		if (m_versionGraph)
		{
			OT_LOG_E("Version graph already exists");

			this->lockManager()->uiElementDestroyed(m_versionGraph->getVersionGraphManager()->getGraph());

			this->disconnect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionSelected, this, &AppBase::slotVersionSelected);
			this->disconnect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionDeselected, this, &AppBase::slotVersionDeselected);
			this->disconnect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionActivateRequest, this, &AppBase::slotRequestVersion);
			delete m_versionGraph;
		}
		m_versionGraph = new ot::VersionGraphManagerView(viewManagerWidget);
		m_versionGraph->getVersionGraphManager()->getGraph()->setVersionGraphConfigFlags(ot::VersionGraph::IgnoreActivateRequestOnReadOnly);
		m_versionGraph->setViewData(ot::WidgetViewBase(textVersion.toStdString(), textVersion.toStdString(), ot::WidgetViewBase::Bottom, ot::WidgetViewBase::ViewVersion, ot::WidgetViewBase::ViewFlag::ViewIsSide));
		this->connect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionSelected, this, &AppBase::slotVersionSelected);
		this->connect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionDeselected, this, &AppBase::slotVersionDeselected);
		this->connect(m_versionGraph->getVersionGraphManager()->getGraph(), &ot::VersionGraph::versionActivateRequest, this, &AppBase::slotRequestVersion);

		this->lockManager()->uiElementCreated(this->getViewerComponent()->getBasicServiceInformation(), m_versionGraph->getVersionGraphManager()->getGraph(), ot::LockType::All | ot::LockType::ModelWrite);

		ot::GlobalWidgetViewManager::instance().addView(this->getBasicServiceInformation(), m_versionGraph, ot::WidgetView::KeepCurrentFocus, m_output);
	}

	m_graphicsPicker->getGraphicsPicker()->getQWidget()->setVisible(getVisibleBlockPicker());

	// #######################################################################

	//Connect to DataBase

	/*m_sessionID = id;
	size_t index = m_sessionID.find(':');
	m_projectName = m_sessionID.substr(0, index);
	m_collectionName = m_sessionID.substr(index + 1);*/



	const std::string collectionName = AppBase::instance()->getCurrentProjectInfo().getCollectionName();
	DataBase& dataBase = DataBase::instance();

	dataBase.setCollectionName(collectionName);

	dataBase.setUserCredentials(m_loginData.getSessionUser(), m_loginData.getSessionPassword());
	bool success = dataBase.initializeConnection(m_loginData.getDatabaseUrl());

	assert(success);


	return viewID;
}

void AppBase::setCurrentVisualizationTabFromEntityName(const std::string& _entityName, ot::WidgetViewBase::ViewType _viewType)
{
	OT_UI_VIEWSEL_DBG("Set current visualization tab from name \"" + _entityName + "\" and type \"" + ot::WidgetViewBase::toString(_viewType) + "\"");

	ot::WidgetViewManager::ManagerConfigFlags managerFlags = ot::GlobalWidgetViewManager::instance().getConfigFlags();
	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags & ot::WidgetViewManager::InputFocusOnFocusChangeMask);

	ot::GlobalWidgetViewManager::instance().setCurrentView(_entityName, _viewType);

	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags);
}

void AppBase::setCurrentVisualizationTabFromTitle(const std::string& _tabTitle)
{
	OT_UI_VIEWSEL_DBG("Set current vis tab from title \"" + _tabTitle + "\"");

	ot::WidgetViewManager::ManagerConfigFlags managerFlags = ot::GlobalWidgetViewManager::instance().getConfigFlags();
	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags & ot::WidgetViewManager::InputFocusOnFocusChangeMask);

	ot::GlobalWidgetViewManager::instance().setCurrentViewFromTitle(_tabTitle);

	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags);
}

std::string AppBase::getCurrentVisualizationTabTitle()
{
	ot::WidgetView* view = ot::GlobalWidgetViewManager::instance().getLastFocusedCentralView();
	if (view) return view->getViewData().getTitle();
	else return "";
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private functions

void AppBase::startSessionRefreshTimer()
{
	std::thread workerThread(&AppBase::sessionRefreshTimer, this, m_loginData.getSessionUser(), m_loginData.getAuthorizationUrl());
	workerThread.detach();
}

void AppBase::sessionRefreshTimer(const std::string _sessionUserName, const std::string _authorizationUrl)
{
	std::string refreshAction;
	{
		ot::JsonDocument doc;
		doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_REFRESH_SESSION, doc.GetAllocator()), doc.GetAllocator());
		doc.AddMember(OT_ACTION_PARAM_SessionName, ot::JsonString(_sessionUserName, doc.GetAllocator()), doc.GetAllocator());
		ot::Authentication::addAuthenticationData(m_loginData, doc);
		refreshAction = doc.toJson();
	}

	while (1)
	{
		using namespace std::chrono_literals;
		std::this_thread::sleep_for(3600s); // Wait for one hour

		std::string response;
		ot::msg::send("", _authorizationUrl, ot::EXECUTE_ONE_WAY_TLS, refreshAction, response);

		OT_LOG_I("Session refresh sent: " + _sessionUserName);

		
	}
}

void AppBase::setSiteID(int _id)
{
	m_siteID = _id;
}

void AppBase::setServiceURL(const std::string& _url)
{
	m_uiServiceURL = _url;
	m_ExternalServicesComponent->setUiServiceURL(_url);
}

void AppBase::setSessionServiceURL(const std::string& _url)
{
	m_sessionServiceURL = _url;
	m_ExternalServicesComponent->setSessionServiceURL(m_sessionServiceURL);
}

void AppBase::setRelayURLs(const std::string& _url)
{
	m_relayURLs = _url;
	m_ExternalServicesComponent->setMessagingRelay(m_relayURLs);
	OT_LOG_D("Relay service URL set to \"" + _url + "\"");
}

void AppBase::switchToViewMenuTabIfNeeded() const
{
	if (uiAPI::window::getCurrentTabToolBarTab(m_mainWindow) == 0)
	{
		uiAPI::window::setCurrentTabToolBarTab(m_mainWindow, 1);
	}
}

void AppBase::switchToMenuTab(const std::string& _menu)
{
	uiAPI::window::setCurrentTabToolBarTab(m_mainWindow, QString::fromStdString(_menu));
}

std::string AppBase::getCurrentMenuTab()
{
	return uiAPI::window::getCurrentToolBarTabText(m_mainWindow);
}

void AppBase::closeAllViewerTabs()
{
	LockManager* manager = this->lockManager();

	for (const auto& element : m_graphicsViews)
	{
		manager->uiElementDestroyed(static_cast<ot::GraphicsView*>(element.second->getGraphicsView()));
	}
	for (const auto& element : m_textEditors)
	{
		manager->uiElementDestroyed(static_cast<ot::TextEditor*>(element.second->getTextEditor()));
	}
	for (const auto& element : m_tables)
	{
		manager->uiViewDestroyed(element.second);
	}
	for (const auto& element : m_plots)
	{
		manager->uiViewDestroyed(element.second);
	}
	if (m_versionGraph)
	{
		manager->uiElementDestroyed(m_versionGraph->getVersionGraphManager()->getGraph());
	}


	m_graphicsViews.clear();
	m_textEditors.clear();
	m_tables.clear();
	m_plots.clear();
	m_versionGraph = nullptr;
	m_lastFocusedCentralView = nullptr;
	ot::GlobalWidgetViewManager::instance().closeViews();

	QSignalBlocker sigBlock(&ot::GlobalWidgetViewManager::instance());
	ot::GlobalWidgetViewManager::instance().slotViewFocused(nullptr, m_defaultView->getViewDockWidget());
}

void AppBase::clearSessionInformation()
{
	m_currentProjectInfo = ot::ProjectInformation();
	uiAPI::window::setTitle(m_mainWindow, getDefaultWindowTitle());
}

void AppBase::restoreSessionState()
{
	if (m_currentProjectInfo.getProjectType().empty())
	{
		OT_LOG_W("No project type set. Ignoring");
		return;
	}
	OT_LOG_I("X: Restoring session state");

	UserManagement uM(m_loginData);

	if (m_versionGraph)
	{
		std::string mode = uM.restoreSetting(STATE_NAME_VERSIONVIEWMODE + std::string("_") + m_currentProjectInfo.getProjectType());
		if (!mode.empty())
		{
			m_versionGraph->getVersionGraphManager()->setCurrentViewMode(ot::VersionGraphManager::stringToViewMode(mode));
		}
	}

	std::string s = uM.restoreSetting(STATE_NAME_VIEW + std::string("_") + m_currentProjectInfo.getProjectType());
	if (s.empty())
	{
		return;
	}

	m_currentStateWindow.view = s;

	ViewStateCfg viewStateCfg = ViewStateCfg::fromJson(m_currentStateWindow.view);
	if (!viewStateCfg.getViewConfig().empty())
	{
		ot::GlobalWidgetViewManager::instance().restoreState(viewStateCfg.getViewConfig());
	}

	// Set first tab as current view in central view
	OTAssertNullptr(m_defaultView);
	OTAssertNullptr(m_defaultView->getViewDockWidget());
	ads::CDockAreaWidget* area = m_defaultView->getViewDockWidget()->dockAreaWidget();
	if (area)
	{
		for (ads::CDockWidget* dock : area->dockWidgets())
		{
			if (!dock->isClosed())
			{
				if (dock != m_defaultView->getViewDockWidget())
				{
					dock->setAsCurrentTab();
					break;
				}
			}
		}
	}
}

void AppBase::storeSessionState()
{
	if (!m_currentStateWindow.viewShown)
	{
		return;
	}

	if (m_currentProjectInfo.getProjectType().empty())
	{
		OT_LOG_D("No project type set. Ignoring");
		return;
	}

	UserManagement uM(m_loginData);

	ViewStateCfg viewStateCfg;
	viewStateCfg.setViewConfig(ot::GlobalWidgetViewManager::instance().saveState());
	m_currentStateWindow.view = viewStateCfg.toJson();
	uM.storeSetting(STATE_NAME_VIEW + std::string("_") + m_currentProjectInfo.getProjectType(), m_currentStateWindow.view);

	if (m_versionGraph)
	{
		std::string mode = ot::VersionGraphManager::viewModeToString(m_versionGraph->getVersionGraphManager()->getCurrentViewMode());
		uM.storeSetting(STATE_NAME_VERSIONVIEWMODE + std::string("_") + m_currentProjectInfo.getProjectType(), mode);
	}
}

bool AppBase::storeSettingToDataBase(const ot::PropertyGridCfg& _config, const std::string& _subKey)
{
	ot::JsonDocument doc;
	_config.addToJsonObject(doc, doc.GetAllocator());

	UserManagement settings(m_loginData);
	return settings.storeSetting(_subKey + "Settings", doc.toJson());
}

ot::PropertyGridCfg AppBase::getSettingsFromDataBase(const std::string& _subKey)
{
	ot::PropertyGridCfg config;

	UserManagement settings(m_loginData);
	std::string restoredSettings = settings.restoreSetting(_subKey + "Settings");

	if (!restoredSettings.empty())
	{
		ot::JsonDocument doc;
		doc.fromJson(restoredSettings);
		config.setFromJsonObject(doc.getConstObject());
	}

	return config;

}

void AppBase::updateLogIntensityInfo()
{
	if (m_statusBar)
	{
		m_statusBar->updateLogIntensityInfo();
	}
	else
	{
		OT_LOG_E("Status bar is not initialized, cannot update log intensity info");
	}
}

ot::ProjectOverviewWidget::ViewMode AppBase::getWelcomeScreenViewMode() const
{
	if (m_welcomeScreen)
	{
		return m_welcomeScreen->getViewMode();
	}
	else
	{
		return ot::ProjectOverviewWidget::ViewMode::Tree;
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private functions

bool AppBase::checkForContinue(const std::string& _title)
{
	if (m_ExternalServicesComponent->isCurrentModelModified())
	{
		std::string msg("Do you want to save the changes made to the project \"" +
			m_currentProjectInfo.getProjectName() +
			"\"?\nUnsaved changes will be lost.");

		ot::MessageDialogCfg::BasicButton result = this->showPrompt(_title, msg, "", ot::MessageDialogCfg::Warning, ot::MessageDialogCfg::Yes | ot::MessageDialogCfg::No | ot::MessageDialogCfg::Cancel);

		if (result & ot::MessageDialogCfg::Cancel)
		{
			return false;
		}
		else if (result & ot::MessageDialogCfg::Yes && m_ExternalServicesComponent->isCurrentModelModified())
		{
			m_ExternalServicesComponent->saveProject();
		}
	}

	uiAPI::window::setTitle(m_mainWindow, getDefaultWindowTitle());
	return true;
}

void AppBase::setupPropertyGrid(const ot::PropertyGridCfg& _configuration)
{
	OTAssertNullptr(m_propertyGrid);

	if (m_propertyGrid->getPropertyGrid()->getIsModal())
	{
		if (_configuration.getIsModal())
		{
			OT_LOG_W("Ignoring request for modal property grid since current property grid is modal");
		}

		return;
	}

	// Properties with the "ProjectList" special type need to get the project list set by the frontend
	bool projectsFetched = false;
	std::list<std::string> userProjectNames;

	std::list<ot::Property*> projListProps = _configuration.findPropertiesBySpecialType("ProjectList");
	for (ot::Property* p : projListProps)
	{
		ot::PropertyStringList* actualProp = dynamic_cast<ot::PropertyStringList*>(p);
		if (!p)
		{
			OT_LOG_E("Property cast failed");
			continue;
		}

		if (!projectsFetched)
		{
			ProjectManagement pm(m_loginData);
			std::list<ot::ProjectInformation> userProjects;
			bool tmp = false;
			if (pm.findProjects("", ProjectManagement::defaultMaxProjects(), userProjects, tmp))
			{
				for (const ot::ProjectInformation& pi : userProjects)
				{
					userProjectNames.push_back(pi.getProjectName());
				}
				projectsFetched = true;
			}
			else
			{
				OT_LOG_E("Failed to fetch user projects information");
			}
		}

		const std::string currentProjectName = m_currentProjectInfo.getProjectName();
		auto projectNameEntry = std::find(userProjectNames.begin(), userProjectNames.end(), currentProjectName);
		assert(projectNameEntry != userProjectNames.end());
		userProjectNames.remove(currentProjectName);

		userProjectNames.insert(userProjectNames.begin(), EntityPropertiesProjectList::getCurrentProjectPlaceholder());
		actualProp->setOptions(userProjectNames);
	}

	m_propertyGrid->getPropertyGrid()->setupGridFromConfig(_configuration);
}

void AppBase::clearModalPropertyGrid()
{
	if (!m_propertyGrid->getPropertyGrid()->getIsModal())
	{
		OT_LOG_W("Attempting to clear modal property grid while property grid is not modal. Ignoring...");
		return;
	}

	m_propertyGrid->getPropertyGrid()->clear();
}

void AppBase::focusPropertyGridItem(const std::string& _group, const std::string& _name)
{
	OTAssertNullptr(m_propertyGrid);

	m_propertyGrid->getPropertyGrid()->focusProperty(_group, _name);
}

QString AppBase::getDefaultWindowTitle() const
{
	if (isNonInteractive())
	{
		return "OpenTwin (Non-Interactive Mode)";
	}
	else
	{
		return "OpenTwin";
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Info text output

void AppBase::appendLogMessage(const ot::LogMessage& _message)
{
	using namespace ot;
	StyledTextBuilder message;

	if (_message.getFlags() & ERROR_LOG)
	{
		message << "[" << StyledText::Error << StyledText::Bold << "ERROR" << StyledText::ClearStyle << "]";
	}
	else if (_message.getFlags() & ot::WARNING_LOG)
	{
		message << "[" << StyledText::Warning << StyledText::Bold << "WARNING" << StyledText::ClearStyle << "]";
	}
	else if (_message.getFlags() & ot::TEST_LOG)
	{
		message << "[" << StyledText::Highlight << StyledText::Bold << "TEST" << StyledText::ClearStyle << "]";
	}
	message << " [" << _message.getServiceName() << "] " << _message.getText();
	appendOutputMessage(message);
}

std::optional<std::string> AppBase::getActiveProjectVersion() const
{
	if (m_state & AppState::ProjectOpenState && m_versionGraph)
	{
		auto graph = m_versionGraph->getVersionGraphManager()->getGraph();
		return graph->getActiveVersion();
	}
	else
	{
		return std::nullopt;
	}
}

void AppBase::autoCloseUnpinnedViews(bool _ignoreCurrent)
{
	auto raii = m_queueableObjectHandler.block(QueueableObjectHandler::MulticloseViews);

	OT_UI_VIEWSEL_DBG("Auto close unpinned views");

	ot::GlobalWidgetViewManager::instance().requestCloseUnpinnedViews(
		ot::WidgetViewBase::ViewIsCloseable | ot::WidgetViewBase::ViewIsPinnable,
		this->getSelectedNavigationTreeItems(),
		_ignoreCurrent
	);

	OT_UI_VIEWSEL_DBG(">> Auto close unpinned views completed");
}

// ###########################################################################################################################################################################################################################################################################################################################

// Property grid

void AppBase::lockPropertyGrid(bool flag)
{
	m_propertyGrid->getPropertyGrid()->getTreeWidget()->setEnabled(!flag);
}

void AppBase::addGraphicsPickerPackage(const ot::GraphicsPickerCollectionPackage& _pckg)
{
	if (_pckg.getCollections().empty())
	{
		return;
	}
	m_graphicsPickerManager.addCollections(_pckg.getCollections(), _pckg.getPickerKey());
}

ot::PropertyGridItem* AppBase::findProperty(const std::string& _groupName, const std::string& _itemName)
{
	return m_propertyGrid->getPropertyGrid()->findItem(_groupName, _itemName);
}

ot::PropertyGridItem* AppBase::findProperty(const std::list<std::string>& _groupPath, const std::string& _itemName)
{
	return m_propertyGrid->getPropertyGrid()->findItem(_groupPath, _itemName);
}

std::string AppBase::getPropertyType(const std::string& _groupName, const std::string& _itemName)
{
	const ot::PropertyGridItem* itm = m_propertyGrid->getPropertyGrid()->findItem(_groupName, _itemName);
	if (itm)
	{
		return itm->getPropertyType();
	}
	else
	{
		OT_LOG_E("Item not found: \"" + _itemName + "\"");
		return "";
	}
}

bool AppBase::getPropertyIsDeletable(const std::string& _groupName, const std::string& _itemName)
{
	const ot::PropertyGridItem* itm = m_propertyGrid->getPropertyGrid()->findItem(_groupName, _itemName);
	if (!itm)
	{
		OT_LOG_E("Property cast failed");
		return false;
	}
	return itm->getPropertyData().getPropertyFlags() & ot::PropertyBase::IsDeletable;
}

void AppBase::clearPropertyGrid()
{
	m_propertyGrid->getPropertyGrid()->clear();
}

// ###########################################################################################################################################################################################################################################################################################################################

// Graphics

void AppBase::clearGraphicsPickerData()
{
	m_graphicsPickerManager.clear();
}

ot::GraphicsViewView* AppBase::createNewGraphicsEditor(const std::string& _entityName, const QString& _title, const std::string& _pickerKey, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::VisualisationCfg& _visualizationConfig)
{
	OT_LOG_I("X: Creating graphics editor for entity: " + _entityName);
	ot::GraphicsViewView* newEditor = this->findGraphicsEditor(_entityName, _visualizationConfig.getVisualisingEntities());
	if (newEditor != nullptr)
	{
		OT_LOG_D("GraphicsEditor already exists { \"Editor.Name\": \"" + _entityName + "\" }. Skipping creation");
		return newEditor;
	}

	if (ot::GlobalWidgetViewManager::instance().findView(_entityName, ot::WidgetViewBase::ViewGraphics))
	{
		OT_LOG_E("GraphicsEditor managed data mismatch { \"Entity\": \"" + _entityName + "\" }");
		return nullptr;
	}

	newEditor = new ot::GraphicsViewView(ot::GlobalWidgetViewManager::instance().getDockManager());
	ot::WidgetViewBase baseData(_entityName, _title.toStdString(), ot::WidgetViewBase::ViewGraphics, ot::WidgetViewBase::ViewIsCentral | ot::WidgetViewBase::ViewNameAsTitle | ot::WidgetViewBase::ViewIsPinnable | ot::WidgetViewBase::ViewIsCloseable);

	if (_visualizationConfig.getCustomViewFlags().has_value())
	{
		baseData.setViewFlags(_visualizationConfig.getCustomViewFlags().value());
	}

	newEditor->setViewData(baseData);
	this->addVisualizingEntityInfoToView(newEditor, _visualizationConfig.getVisualisingEntities());

	ot::GraphicsView* graphics = newEditor->getGraphicsView();

	graphics->setPickerKey(_pickerKey);
	graphics->setGraphicsViewName(_entityName);
	graphics->setGraphicsViewFlag(ot::GraphicsView::ViewManagesSceneRect);
	graphics->setDropsEnabled(true);
	graphics->setSceneMargins(QMarginsF(200., 200., 200., 200.));
	graphics->getGraphicsScene()->setGridFlags(ot::Grid::ShowNormalLines | ot::Grid::AutoScaleGrid);
	graphics->getGraphicsScene()->setGridSnapMode(ot::Grid::SnapTopLeft);
	ot::PenFCfg newOutline;
	newOutline.setWidth(.8);
	newOutline.setCap(ot::LineCapStyle::RoundCap);
	newOutline.setStyle(ot::LineStyle::DotLine);
	graphics->getGraphicsScene()->setGridLineStyle(newOutline);

	ot::BasicServiceInformation modelInfo(OT_INFO_SERVICE_TYPE_MODEL);

	//m_ExternalServicesComponent->service
	this->lockManager()->uiElementCreated(modelInfo, graphics, ot::LockType::All | ot::LockType::ModelWrite);

	m_graphicsViews.insert_or_assign(_entityName, newEditor);

	connect(graphics, &ot::GraphicsView::copyRequested, this, &AppBase::slotCopyRequested);
	connect(graphics, &ot::GraphicsView::pasteRequested, this, &AppBase::slotPasteRequested);
	connect(graphics, &ot::GraphicsView::itemRequested, this, &AppBase::slotGraphicsItemRequested);
	connect(graphics, &ot::GraphicsView::elementsChanged, this, &AppBase::slotGraphicsElementsChanged);
	connect(graphics, &ot::GraphicsView::itemClicked, this, &AppBase::slotGraphicsItemClicked);
	connect(graphics, &ot::GraphicsView::itemDoubleClicked, this, &AppBase::slotGraphicsItemDoubleClicked);
	connect(graphics, &ot::GraphicsView::connectionRequested, this, &AppBase::slotGraphicsConnectionRequested);
	connect(graphics, &ot::GraphicsView::connectionToConnectionRequested, this, &AppBase::slotGraphicsConnectionToConnectionRequested);
	connect(graphics->getGraphicsScene(), &ot::GraphicsScene::selectionChangeFinished, this, &AppBase::slotGraphicsSelectionChanged);

	ot::GlobalWidgetViewManager::instance().addView(modelInfo, newEditor, _viewInsertFlags);

	OT_LOG_D("GraphicsEditor created { \"Editor.Name\": \"" + _entityName + "\" }");

	return newEditor;
}

ot::GraphicsViewView* AppBase::findGraphicsEditor(const std::string& _entityName, const ot::UIDList& _visualizingEntities)
{
	auto it = m_graphicsViews.find(_entityName);
	if (it == m_graphicsViews.end())
	{
		return nullptr;
	}
	else
	{
		this->addVisualizingEntityInfoToView(it->second, _visualizingEntities);
		return it->second;
	}
}

ot::GraphicsViewView* AppBase::findOrCreateGraphicsEditor(const std::string& _entityName, const QString& _title, const std::string& _pickerKey, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::VisualisationCfg& _visualizationConfig)
{
	ot::GraphicsViewView* v = this->findGraphicsEditor(_entityName, _visualizationConfig.getVisualisingEntities());
	if (v)
	{
		return v;
	}

	OT_LOG_D("Graphics Editor does not exist. Creating new empty editor. { \"Editor.Name\": \"" + _entityName + "\" }");

	return this->createNewGraphicsEditor(_entityName, _title, _pickerKey, _viewInsertFlags, _visualizationConfig);
}

std::list<ot::GraphicsViewView*> AppBase::getAllGraphicsEditors()
{
	return ot::ContainerHelper::getValues(m_graphicsViews);
}

void AppBase::closeGraphicsEditor(const std::string& _entityName)
{
	ot::GraphicsViewView* view = this->findGraphicsEditor(_entityName, {});
	if (!view)
	{
		return;
	}
	this->cleanupWidgetViewInfo(view);
	ot::GlobalWidgetViewManager::instance().closeView(view);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Text Editor

ot::TextEditorView* AppBase::createNewTextEditor(const ot::TextEditorCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::TextEditorView* newEditor = this->findTextEditor(_config.getEntityName(), _visualizingEntities);
	if (newEditor != nullptr)
	{
		OT_LOG_D("TextEditor already exists { \"Editor.Name\": \"" + _config.getEntityName() + "\" }. Skipping creation");
		return newEditor;
	}

	if (ot::GlobalWidgetViewManager::instance().findView(_config.getEntityName(), ot::WidgetViewBase::ViewText))
	{
		OT_LOG_E("TextEditor managed data mismatch { \"Entity\": \"" + _config.getEntityName() + "\" }");
		return nullptr;
	}

	newEditor = new ot::TextEditorView(ot::GlobalWidgetViewManager::instance().getDockManager());
	newEditor->setViewData(_config);
	this->addVisualizingEntityInfoToView(newEditor, _visualizingEntities);

	ot::TextEditor* textEdit = newEditor->getTextEditor();
	textEdit->setupFromConfig(_config, true);

	ot::BasicServiceInformation modelInfo(OT_INFO_SERVICE_TYPE_MODEL);

	this->lockManager()->uiElementCreated(modelInfo, textEdit, ot::LockType::All | ot::LockType::ModelWrite);

	m_textEditors.insert_or_assign(_config.getEntityName(), newEditor);

	this->connect(newEditor, &ot::TextEditorView::saveRequested, this, &AppBase::slotTextEditorSaveRequested);
	this->connect(newEditor->getTextEditor(), &ot::TextEditor::loadMoreRequested, this, &AppBase::slotTextLoadNextRequested);
	this->connect(newEditor->getTextEditor(), &ot::TextEditor::loadAllRequested, this, &AppBase::slotTextLoadAllRequested);

	ot::GlobalWidgetViewManager::instance().addView(modelInfo, newEditor, _viewInsertFlags);

	OT_LOG_D("TextEditor created { \"Editor.Name\": \"" + _config.getEntityName() + "\" }");

	return newEditor;
}

ot::TextEditorView* AppBase::findTextEditor(const std::string& _entityName, const ot::UIDList& _visualizingEntities)
{
	auto it = m_textEditors.find(_entityName);
	if (it == m_textEditors.end())
	{
		return nullptr;
	}
	else
	{
		this->addVisualizingEntityInfoToView(it->second, _visualizingEntities);
		return it->second;
	}
}

ot::TextEditorView* AppBase::findOrCreateTextEditor(const ot::TextEditorCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::TextEditorView* v = this->findTextEditor(_config.getEntityName(), _visualizingEntities);
	if (v)
	{
		return v;
	}

	OT_LOG_D("TextEditor does not exist. Creating new empty editor. { \"Editor.Name\": \"" + _config.getEntityName() + "\" }");
	return this->createNewTextEditor(_config, _viewInsertFlags, _visualizingEntities);
}

void AppBase::closeTextEditor(const std::string& _entityName)
{
	ot::TextEditorView* view = this->findTextEditor(_entityName, {});
	if (!view)
	{
		return;
	}

	this->cleanupWidgetViewInfo(view);
	ot::GlobalWidgetViewManager::instance().closeView(view);
}

void AppBase::closeAllTextEditors(const ot::BasicServiceInformation& _serviceInfo)
{
	for (const std::string& editorName : ot::GlobalWidgetViewManager::instance().getViewNamesFromOwner(_serviceInfo, ot::WidgetViewBase::ViewText))
	{
		this->closeTextEditor(editorName);
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Table

ot::TableView* AppBase::createNewTable(const ot::TableCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::TableView* newTableView = this->findTable(_config.getEntityName(), _visualizingEntities);
	if (newTableView != nullptr)
	{
		OT_LOG_D("Table already exists { \"Table.Name\": \"" + _config.getEntityName() + "\" }. Skipping creation");
		return newTableView;
	}

	if (ot::GlobalWidgetViewManager::instance().findView(_config.getEntityName(), ot::WidgetViewBase::ViewTable))
	{
		OT_LOG_E("TextEditor managed data mismatch { \"Entity\": \"" + _config.getEntityName() + "\" }");
		return nullptr;
	}

	newTableView = new ot::TableView(ot::GlobalWidgetViewManager::instance().getDockManager());
	newTableView->setViewData(_config);
	this->addVisualizingEntityInfoToView(newTableView, _visualizingEntities);

	ot::Table* table = newTableView->getTable();
	table->setMultilineCells(true);
	table->setupFromConfig(_config);

	ot::BasicServiceInformation modelInfo(OT_INFO_SERVICE_TYPE_MODEL);

	this->lockManager()->uiViewCreated(modelInfo, newTableView, ot::LockType::All | ot::LockType::ModelWrite);

	m_tables.insert_or_assign(_config.getEntityName(), newTableView);

	this->connect(table, &ot::Table::saveRequested, this, &AppBase::slotTableSaveRequested);
	this->connect(table, &ot::Table::columnFilterChanged, this, &AppBase::slotTableColumnFilterChanged);

	ot::GlobalWidgetViewManager::instance().addView(modelInfo, newTableView, _viewInsertFlags);

	OT_LOG_D("Table created { \"Editor.Name\": \"" + _config.getEntityName() + "\" }");

	return newTableView;
}

ot::TableView* AppBase::findTable(const std::string& _entityName, const ot::UIDList& _visualizingEntities)
{
	auto it = m_tables.find(_entityName);
	if (it == m_tables.end())
	{
		return nullptr;
	}
	else
	{
		this->addVisualizingEntityInfoToView(it->second, _visualizingEntities);
		return it->second;
	}
}

ot::TableView* AppBase::findOrCreateTable(const ot::TableCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::TableView* v = this->findTable(_config.getEntityName(), _visualizingEntities);
	if (v)
	{
		v->getTable()->setupFromConfig(_config);
		return v;
	}

	OT_LOG_D("Table does not exist. Creating new table. { \"Table.Name\": \"" + _config.getEntityName() + "\" }");
	return this->createNewTable(_config, _viewInsertFlags, _visualizingEntities);
}

void AppBase::closeTable(const std::string& _entityName)
{
	ot::TableView* view = this->findTable(_entityName, {});
	if (!view)
	{
		return;
	}

	this->cleanupWidgetViewInfo(view);
	ot::GlobalWidgetViewManager::instance().closeView(view);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Plot

ot::PlotView* AppBase::createNewPlot(const ot::Plot1DCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::PlotView* newPlot = this->findPlot(_config.getEntityName(), _visualizingEntities);
	if (newPlot != nullptr)
	{
		OT_LOG_D("Plot already exists { \"Plot.Name\": \"" + _config.getEntityName() + "\" }. Skipping creation");
		return newPlot;
	}

	if (ot::GlobalWidgetViewManager::instance().findView(_config.getEntityName(), ot::WidgetViewBase::View1D))
	{
		OT_LOG_E("Plot managed data mismatch { \"Entity\": \"" + _config.getEntityName() + "\" }");
		return nullptr;
	}

	newPlot = new ot::PlotView(ot::GlobalWidgetViewManager::instance().getDockManager());
	newPlot->setViewData(_config);
	this->addVisualizingEntityInfoToView(newPlot, _visualizingEntities);

	ot::BasicServiceInformation modelInfo(OT_INFO_SERVICE_TYPE_MODEL);

	this->lockManager()->uiViewCreated(modelInfo, newPlot, ot::LockType::All | ot::LockType::ModelWrite);

	m_plots.insert_or_assign(_config.getEntityName(), newPlot);

	this->connect(newPlot->getPlot(), &ot::Plot::resetItemSelectionRequest, this, &AppBase::slotPlotResetItemSelectionRequest);
	this->connect(newPlot->getPlot(), &ot::Plot::curveDoubleClicked, this, &AppBase::slotPlotCurveDoubleClicked);
	this->connect(newPlot->getPlot(), &ot::Plot::copyRequested, this, &AppBase::slotCopyRequested);
	this->connect(newPlot->getPlot(), &ot::Plot::pasteRequested, this, &AppBase::slotPasteRequested);
	ot::GlobalWidgetViewManager::instance().addView(modelInfo, newPlot, _viewInsertFlags);

	OT_LOG_D("Plot created { \"Plot.Name\": \"" + _config.getEntityName() + "\" }");

	return newPlot;
}

ot::PlotView* AppBase::findPlot(const std::string& _entityName, const ot::UIDList& _visualizingEntities)
{
	auto it = m_plots.find(_entityName);
	if (it == m_plots.end())
	{
		return nullptr;
	}
	else
	{
		this->addVisualizingEntityInfoToView(it->second, _visualizingEntities);
		return it->second;
	}
}

ot::PlotView* AppBase::findOrCreatePlot(const ot::Plot1DCfg& _config, const ot::WidgetView::InsertFlags& _viewInsertFlags, const ot::UIDList& _visualizingEntities)
{
	ot::PlotView* v = this->findPlot(_config.getEntityName(), _visualizingEntities);
	if (v)
	{
		return v;
	}

	OT_LOG_D("Plot does not exist. Creating new plot. { \"Plot.Name\": \"" + _config.getEntityName() + "\" }");
	return this->createNewPlot(_config, _viewInsertFlags, _visualizingEntities);
}

void AppBase::closePlot(const std::string& _name)
{
	ot::PlotView* view = this->findPlot(_name, {});
	if (!view)
	{
		return;
	}
	this->cleanupWidgetViewInfo(view);
	ot::GlobalWidgetViewManager::instance().closeView(view);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Prompt

ot::MessageDialogCfg::BasicButton AppBase::showPrompt(const ot::MessageDialogCfg& _config, QWidget* _parent)
{
	if (!_parent)
	{
		if (m_mainWindow != invalidUID)
		{
			_parent = this->mainWindow();
		}
	}
	return ot::MessageDialog::showDialog(_config, _parent);
}

ot::MessageDialogCfg::BasicButton AppBase::showPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage, ot::MessageDialogCfg::BasicIcon _icon, const ot::MessageDialogCfg::BasicButtons& _buttons)
{
	ot::MessageDialogCfg config;
	config.setText(_message);
	config.setDetailedText(_detailedMessage);
	config.setTitle(_title);
	config.setButtons(_buttons);
	config.setIcon(_icon);

	return this->showPrompt(config, nullptr);
}

// ###########################################################################################################################################################################################################################################################################################################################

// General

void AppBase::destroyObjects(const std::vector<ot::UID>& _objects)
{
	bool erased{ true };
	while (erased)
	{
		erased = false;
		// We use a loop to delete the objects to avoid collision with child items
		for (auto obj : _objects)
		{
			if (uiAPI::object::exists(obj))
			{
				uiAPI::object::destroy(obj, true);
				if (!uiAPI::object::exists(obj))
				{
					erased = true;
				}
			}
		}
	}
}

void AppBase::makeWidgetViewCurrentWithoutInputFocus(ot::WidgetView* _view, bool _ignoreEntitySelect)
{
	ot::WidgetViewManager::ManagerConfigFlags managerFlags = ot::GlobalWidgetViewManager::instance().getConfigFlags();
	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags & ot::WidgetViewManager::InputFocusOnFocusChangeMask);

	ot::ViewHandlingFlags viewFlags = m_viewHandling;
	if (_ignoreEntitySelect)
	{
		m_viewHandling |= ot::ViewHandlingFlag::SkipEntitySelection;
	}

	_view->setAsCurrentViewTab();

	m_viewHandling = viewFlags;

	ot::GlobalWidgetViewManager::instance().setConfigFlags(managerFlags);
}

AppBase* AppBase::instance()
{
	if (g_app == nullptr)
	{
		g_app = new AppBase;
	}
	return g_app;
}

bool AppBase::openNewInstance(const ot::ProjectInformation& _projectInfo, const std::string& _customVersion)
{
	if (!(m_state & AppState::LoggedInState))
	{
		OT_LOG_E("Can not open a new instance if not logged in");
		return false;
	}

	StartArgumentParser args;
	args.setLoginData(m_loginData);
	args.setProjectNameToOpen(_projectInfo.getProjectName());
	args.setProjectVersion(_customVersion);
	//args.setDebug();

	QString appPath = QCoreApplication::applicationFilePath();

	QStringList arguments = args.createCommandLineArgs();
	arguments.push_front(appPath);

	ot::StyledTextBuilder message;
	message << "Opening project \"" << ot::StyledText::Bold << _projectInfo.getProjectName() << ot::StyledText::NotBold << "\"";

	if (!_customVersion.empty())
	{
		message << " (version: \"" << ot::StyledText::Bold << _customVersion << ot::StyledText::NotBold << "\")";
	}
	message << " in a new OpenTwin instance...";
	this->appendOutputMessageAPI(message);

	// Start new instance
	HANDLE handle = nullptr;
	auto isOk = ot::SystemProcess::runApplication(appPath.toStdString(), arguments.join(' ').toStdString(), handle, ot::SystemProcess::AboveNormalPriority | ot::SystemProcess::DetachedProcess | ot::SystemProcess::UseUnicode).isOk();
	if (handle)
	{
		CloseHandle(handle);
	}

	return isOk;
}

void AppBase::editProjectInformation(const std::string& _senderUrl, const std::string& _callbackAction)
{
	EditProjectInformationDialog dia(_senderUrl, _callbackAction, m_loginData, m_currentProjectInfo.getProjectName(), mainWindow());
	dia.showDialog();
}

// ###########################################################################################################################################################################################################################################################################################################################

// General slots

void AppBase::slotCopyRequested(const ot::CopyInformation& _info)
{
	ot::CopyInformation info(_info);
	info.setOriginProjectName(m_currentProjectInfo.getProjectName());

	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_SelectedEntitiesSerialise, doc.GetAllocator()), doc.GetAllocator());

	ot::JsonObject infoObj;
	info.addToJsonObject(infoObj, doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Config, infoObj, doc.GetAllocator());

	std::string response;
	ot::BasicServiceInformation modelService(OT_INFO_SERVICE_TYPE_MODEL);
	if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, modelService, doc, response))
	{
		OT_LOG_E("Failed to send http request");
		return;
	}

	ot::ReturnMessage rMsg = ot::ReturnMessage::fromJson(response);
	if (rMsg != ot::ReturnMessage::Ok)
	{
		OT_LOG_E("Request failed: " + rMsg.getWhat());
		return;
	}

	if (rMsg.getWhat().empty())
	{
		OT_LOG_E("Invalid response");
		return;
	}

	// Copy serialized config to clipboard
	QClipboard* clip = QApplication::clipboard();
	clip->setText(QString::fromStdString(rMsg.getWhat()));
}

void AppBase::slotPasteRequested(const ot::CopyInformation& _info)
{
	// Get current copy info from clipboard
	QClipboard* clip = QApplication::clipboard();
	if (!clip)
	{
		OT_LOG_E("No clipboard found");
		return;
	}

	// Get clipboard text
	std::string importString = clip->text().toStdString();
	if (importString.empty())
	{
		return;
	}

	// Create copy information from raw string
	ot::CopyInformation info = ot::CopyInformation::fromRawString(importString);

	// Copy destination paste info
	if (_info.getDestinationScenePosSet())
	{
		info.setDestinationScenePos(_info.getDestinationScenePos());
	}
	info.setDestinationViewInfo(_info.getDestinationViewInfo());
	info.setDestinationProjectName(m_currentProjectInfo.getProjectName());

	// Create request
	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_PasteEntities, doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Raw, ot::JsonString(importString, doc.GetAllocator()), doc.GetAllocator());

	ot::JsonObject infoObj;
	info.addToJsonObject(infoObj, doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_Config, infoObj, doc.GetAllocator());

	// Send request
	std::string response;
	ot::BasicServiceInformation modelService(OT_INFO_SERVICE_TYPE_MODEL);
	if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, modelService, doc, response))
	{
		OT_LOG_E("Failed to send http request");
		return;
	}

	ot::ReturnMessage rMsg = ot::ReturnMessage::fromJson(response);
	if (rMsg != ot::ReturnMessage::Ok)
	{
		OT_LOG_E("Request failed: " + rMsg.getWhat());
		return;
	}
}

void AppBase::slotColorStyleChanged()
{
	if (m_state & AppState::RestoringSettingsState) return;
	if (!(m_state & AppState::LoggedInState)) return;

	UserManagement uM(m_loginData);

	const ot::ColorStyle& gStyle = ot::GlobalColorStyle::instance().getCurrentStyle();

	uM.storeSetting(STATE_NAME_COLORSTYLE, gStyle.colorStyleName());
}

void AppBase::slotLockUI(bool _flag)
{
	ot::LockTypes lockFlags(ot::LockType::All);

	if (_flag)
	{
		lockManager()->lock(this->getBasicServiceInformation(), lockFlags);
		uiAPI::window::enableTabToolBar(m_mainWindow, false);
	}
	else
	{
		lockManager()->unlock(this->getBasicServiceInformation(), lockFlags);
		uiAPI::window::enableTabToolBar(m_mainWindow, true);
	}
}

void AppBase::slotLockSelectionAndModification(bool _flag)
{
	ot::LockTypes lockFlags;
	lockFlags.set(ot::LockType::ModelWrite);
	lockFlags.set(ot::LockType::ModelRead);
	lockFlags.set(ot::LockType::ViewWrite);
	lockFlags.set(ot::LockType::NavigationWrite);

	if (_flag)
	{
		lockManager()->lock(this->getBasicServiceInformation(), lockFlags);
	}
	else
	{
		lockManager()->unlock(this->getBasicServiceInformation(), lockFlags);
	}

	m_projectNavigation->getTree()->setEnabled(!_flag);
}

void AppBase::slotRunCustomTimer(const QString& _timerId, int _intervalMs)
{
	QTimer::singleShot(_intervalMs, [=]()
		{
			Q_EMIT customTimerTimeout(_timerId);
		});
}

void AppBase::queueCustomCallback(const QString& _callbackId)
{
	QMetaObject::invokeMethod(this, &AppBase::slotCustomQueueCallback, Qt::QueuedConnection, _callbackId);
}

void AppBase::requestTokenCreation()
{
	ot::TokenGenerationDialog::Config cfg;
	ot::TokenGenerationDialog dialog(cfg, mainWindow());

	dialog.showDialog();
}

void AppBase::slotCustomQueueCallback(const QString& _callbackId)
{
	Q_EMIT customQueueCallback(_callbackId);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Output slots

void AppBase::replaceInfoMessage(const QString& _message)
{
	m_output->getPlainTextEdit()->setPlainText(_message);
	m_outputWasHtml = false;
}

void AppBase::appendInfoMessage(const QString& _message)
{
	if (m_output)
	{
		m_output->getPlainTextEdit()->moveCursor(QTextCursor::End);
		if (m_outputWasHtml)
		{
			m_output->getPlainTextEdit()->insertPlainText("\n");
			m_outputWasHtml = false;
		}
		m_output->getPlainTextEdit()->insertPlainText(_message);
		m_output->getPlainTextEdit()->moveCursor(QTextCursor::End);
	}
}

void AppBase::appendHtmlInfoMessage(const QString& _html)
{
	if (m_output)
	{
		m_output->getPlainTextEdit()->appendHtml(_html);
		m_outputWasHtml = true;
	}
}

void AppBase::slotShowOutputContextMenu(QPoint _pos)
{
	OTAssertNullptr(m_output);
	QMenu menu(m_output->getPlainTextEdit());
	menu.move(m_output->getPlainTextEdit()->mapToGlobal(_pos));

	QAction* copyAction = new QAction("Copy");
	copyAction->setShortcut(QKeySequence("Ctrl+C"));
	copyAction->setShortcutVisibleInContextMenu(true);
	menu.addAction(copyAction);

	QAction* pasteAction = new QAction("Paste");
	pasteAction->setShortcut(QKeySequence("Ctrl+V"));
	pasteAction->setShortcutVisibleInContextMenu(true);
	menu.addAction(pasteAction);

	QAction* clearAction = new QAction("Clear");
	menu.addAction(clearAction);

	QAction* action = menu.exec();
	if (action)
	{
		if (action->text() == "Copy")
		{
			m_output->getPlainTextEdit()->copy();
		}
		else if (action->text() == "Paste")
		{
			m_output->getPlainTextEdit()->paste();
		}
		else if (action->text() == "Clear")
		{
			m_output->getPlainTextEdit()->clear();
		}
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Status bar slots

void AppBase::slotSetProgressBarVisibility(QString _progressMessage, bool _progressBaseVisible, bool _continuous)
{
	m_statusBar->setAbortHandler({});
	if (_progressBaseVisible)
	{
		m_statusBar->get()->showProgress(_progressMessage, (_continuous ? -1 : 0));
	}
	else
	{
		m_statusBar->get()->hideProgressDelayed();
	}
}

void AppBase::slotSetProgressBarValue(int _progressPercentage)
{
	m_statusBar->get()->setProgressValue(_progressPercentage);
}

void AppBase::slotDisplayStateMessage(QString _message, int _timeoutMs)
{
	auto sb = m_statusBar->get();
	sb->showStateMessage(_message);
	sb->hideStateMessageDelayed(_timeoutMs);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Messaging slots

QVariantMap AppBase::slotSendExecuteMessageToService(const QString& _serviceName, const QString& _message)
{
	auto service = m_ExternalServicesComponent->getServiceFromName(_serviceName.toStdString());
	if (service)
	{
		return slotSendExecuteMessageToUrl(QString::fromStdString(service->getServiceURL()), _message);
	}
	else
	{
		QVariantMap result;
		result.insert("success", false);
		result.insert("response", "Service \"" + _serviceName + "\" not found");
		return result;
	}
}

QVariantMap AppBase::slotSendExecuteMessageToUrl(const QString& _serviceUrl, const QString& _message)
{
	QVariantMap result;
	std::string response;
	result.insert("success", sendExecuteAPI(_serviceUrl.toStdString(), _message.toStdString(), response));
	result.insert("response", QString::fromStdString(response));
	return result;
}

bool AppBase::slotSendQueueMessageToService(const QString& _serviceName, const QString& _message)
{
	auto service = m_ExternalServicesComponent->getServiceFromName(_serviceName.toStdString());
	if (service)
	{
		return slotSendQueueMessageToUrl(QString::fromStdString(service->getServiceURL()), _message);
	}
	else
	{
		return false;
	}
}

bool AppBase::slotSendQueueMessageToUrl(const QString& _serviceUrl, const QString& _message)
{
	return sendQueueAPI(_serviceUrl.toStdString(), _message.toStdString());
}

// ###########################################################################################################################################################################################################################################################################################################################

// Prompt slots

void AppBase::slotShowInfoPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	this->showPrompt(_title, _message, _detailedMessage, ot::MessageDialogCfg::Information, ot::MessageDialogCfg::Ok);
}

void AppBase::slotShowWarningPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	this->showPrompt(_title, _message, _detailedMessage, ot::MessageDialogCfg::Warning, ot::MessageDialogCfg::Ok);
}

void AppBase::slotShowErrorPrompt(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	this->showPrompt(_title, _message, _detailedMessage, ot::MessageDialogCfg::Critical, ot::MessageDialogCfg::Ok);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Tool bar slots

void AppBase::setTabToolBarTabOrder(const QStringList& _lst)
{
	uiAPI::window::setTabToolBarTabOrder(m_mainWindow, _lst);
}

void AppBase::activateToolBarTab(const QString& _tab)
{
	uiAPI::window::activateToolBarTab(m_mainWindow, _tab);
}

void AppBase::clickToolBarButton(const ot::ToolBarButtonCfg& _button)
{
	auto buttnID = uiAPI::object::getUidFromObjectUniqueName(QString::fromStdString(_button.getFullPath()));
	if (buttnID == ak::invalidUID)
	{
		OT_LOG_E("Tool bar button not found: " + _button.getFullPath());
		return;
	}

	ak::aToolButtonWidget* button = uiAPI::object::get<ak::aToolButtonWidget>(buttnID);
	if (!button)
	{
		OT_LOG_E("Tool bar button object not found: " + _button.getFullPath());
		return;
	}

	if (!button->isEnabled())
	{
		return;
	}

	button->click();
}

// ###########################################################################################################################################################################################################################################################################################################################

// Graphics slots

void AppBase::slotGraphicsItemRequested(const QString& _name, const QPointF& _pos)
{
	ot::GraphicsView* graphicsView = dynamic_cast<ot::GraphicsView*>(sender());
	if (graphicsView == nullptr)
	{
		OT_LOG_E("GraphicsView cast failed");
		return;
	}

	try
	{
		// Find the view from the graphics view widget
		ot::GraphicsViewView* view = dynamic_cast<ot::GraphicsViewView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(graphicsView->getQWidget()));
		if (!view)
		{
			OT_LOG_E("View not found");
			return;
		}

		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::GraphicsItemDropEvent eventData;
		eventData.setEditorName(view->getGraphicsView()->getGraphicsViewName());
		eventData.setItemName(_name.toStdString());
		eventData.setScenePos(ot::QtFactory::toPoint2D(_pos));
		ot::JsonDocument doc = ot::GraphicsActionHandler::createItemRequestedDocument(eventData);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}

	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsElementsChanged(const ot::GraphicsChangeEvent& _event)
{
	try
	{
		ot::BasicServiceInformation modelService(OT_INFO_SERVICE_TYPE_MODEL);

		ot::JsonDocument doc = ot::GraphicsActionHandler::createChangeEventDocument(_event);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, modelService, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}

	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsItemClicked(ot::GraphicsItem* _item)
{
	ot::GraphicsView* graphicsView = dynamic_cast<ot::GraphicsView*>(sender());
	if (graphicsView == nullptr)
	{
		OT_LOG_E("GraphicsView cast failed");
		return;
	}

	ot::GraphicsViewView* view = dynamic_cast<ot::GraphicsViewView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(graphicsView));
	if (!view)
	{
		OT_LOG_E("View not found");
		return;
	}

	try
	{
		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::GraphicsClickEvent eventData;
		eventData.setEditorName(view->getGraphicsView()->getGraphicsViewName());
		eventData.setElementName(_item->getGraphicsItemName());
		eventData.setItemUid(_item->getRootItem()->getGraphicsItemUid());
		ot::JsonDocument doc = ot::GraphicsActionHandler::createItemClickedDocument(eventData);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsItemDoubleClicked(ot::GraphicsItem* _item)
{
	ot::GraphicsView* graphicsView = dynamic_cast<ot::GraphicsView*>(sender());
	if (graphicsView == nullptr)
	{
		OT_LOG_E("GraphicsView cast failed");
		return;
	}

	ot::GraphicsViewView* view = dynamic_cast<ot::GraphicsViewView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(graphicsView));
	if (!view)
	{
		OT_LOG_E("View not found");
		return;
	}

	try
	{
		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::GraphicsDoubleClickEvent eventData;
		eventData.setEditorName(view->getGraphicsView()->getGraphicsViewName());
		eventData.setElementName(_item->getGraphicsItemName());
		eventData.setItemUid(_item->getRootItem()->getGraphicsItemUid());
		ot::JsonDocument doc = ot::GraphicsActionHandler::createItemDoubleClickedDocument(eventData);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsConnectionRequested(const ot::UID& _fromUid, const std::string& _fromConnector, const ot::UID& _toUid, const std::string& _toConnector)
{
	ot::GraphicsView* graphicsView = dynamic_cast<ot::GraphicsView*>(sender());
	if (graphicsView == nullptr)
	{
		OT_LOG_E("GraphicsView cast failed");
		return;
	}

	ot::GraphicsViewView* view = dynamic_cast<ot::GraphicsViewView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(graphicsView));
	if (!view)
	{
		OT_LOG_E("View not found");
		return;
	}

	ot::GraphicsConnectionDropEvent eventData;
	eventData.setEditorName(view->getGraphicsView()->getGraphicsViewName());
	ot::GraphicsConnectionCfg connectionConfig(_fromUid, _fromConnector, _toUid, _toConnector);
	connectionConfig.setLineStyle(ot::PenFCfg(2., new ot::StyleRefPainter2D(ot::ColorStyleValueEntry::GraphicsItemConnection)));
	eventData.setConnectionCfg(connectionConfig);

	try
	{
		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::JsonDocument doc = ot::GraphicsActionHandler::createConnectionRequestedDocument(eventData);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsConnectionToConnectionRequested(const ot::UID& _fromItemUid, const std::string& _fromItemConnector, const ot::UID& _toConnectionUid, const ot::Point2DD& _newControlPoint)
{
	ot::GraphicsView* graphicsView = dynamic_cast<ot::GraphicsView*>(sender());
	if (graphicsView == nullptr)
	{
		OT_LOG_E("GraphicsView cast failed");
		return;
	}

	ot::GraphicsViewView* view = dynamic_cast<ot::GraphicsViewView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(graphicsView));
	if (!view)
	{
		OT_LOG_E("View not found");
		return;
	}

	ot::GraphicsConnectionDropEvent eventData;
	eventData.setEditorName(view->getGraphicsView()->getGraphicsViewName());
	ot::GraphicsConnectionCfg connectionConfig(_fromItemUid, _fromItemConnector, _toConnectionUid, std::string());
	connectionConfig.setLineStyle(ot::PenFCfg(2., new ot::StyleRefPainter2D(ot::ColorStyleValueEntry::GraphicsItemConnection)));
	connectionConfig.setDestinationPos(_newControlPoint);
	eventData.setConnectionCfg(connectionConfig);

	try
	{
		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::JsonDocument doc = ot::GraphicsActionHandler::createConnectionRequestedDocument(eventData);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage responseObj = ot::ReturnMessage::fromJson(response);
		if (responseObj != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + responseObj.getWhat());
			return;
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotGraphicsSelectionChanged()
{
	try
	{
		OT_UI_VIEWSEL_DBG("Graphics selection changed");

		ot::GraphicsScene* scene = dynamic_cast<ot::GraphicsScene*>(sender());
		if (scene == nullptr)
		{
			OT_LOG_E("GraphicsScene cast failed");
			return;
		}
		ot::GraphicsViewView* graphicsView = nullptr;
		for (auto& v : m_graphicsViews)
		{
			if (v.second->getGraphicsView() == scene->getGraphicsView())
			{
				graphicsView = v.second;
				break;
			}
		}

		if (!graphicsView)
		{
			OT_LOG_E("Failed to determine graphics view for graphics selection event");
			return;
		}

		ot::UIDList selectedGraphicSceneItemIDs;
		auto selectedItems = scene->selectedItems();
		if (selectedItems.size() == 0)
		{
			//return;
		}

		ot::UIDList newVisualizingEntities;
		for (auto selectedItem : selectedItems)
		{
			ot::GraphicsItem* selectedGraphicsItem = dynamic_cast<ot::GraphicsItem*>(selectedItem);
			if (selectedGraphicsItem)
			{
				if (selectedGraphicsItem->getGraphicsItemUid() != ot::invalidUID)
				{
					selectedGraphicSceneItemIDs.push_back(selectedGraphicsItem->getGraphicsItemUid());
					const ot::UID treeID = this->tryGetTreeIDFromModelEntityID(selectedGraphicsItem->getGraphicsItemUid());
					if (treeID != 0 && treeID != ot::invalidUID) {
						newVisualizingEntities.push_back(treeID);
					}
				}

				continue;
			}

			ot::GraphicsConnectionItem* selectedConnection = dynamic_cast<ot::GraphicsConnectionItem*>(selectedItem);
			if (selectedConnection)
			{
				selectedGraphicSceneItemIDs.push_back(selectedConnection->getConfiguration().getUid());
				const ot::UID treeID = this->tryGetTreeIDFromModelEntityID(selectedConnection->getConfiguration().getUid());
				if (treeID != 0 && treeID != ot::invalidUID) {
					newVisualizingEntities.push_back(treeID);
				}
				continue;
			}

			OTAssert(0, "Unknown graphics element selected");
		}


		graphicsView->setVisualizingItems(newVisualizingEntities);
		m_navigationManager.setSelectedItems(m_projectNavigation->getTree()->selectedItems());

		{
			QSignalBlocker sigBlock(m_projectNavigation->getTree());
			clearNavigationTreeSelection();

			for (ot::UID selectedSceneItemID : selectedGraphicSceneItemIDs)
			{
				const ot::UID treeID = this->tryGetTreeIDFromModelEntityID(selectedSceneItemID);
				if (treeID != 0 && treeID != ot::invalidUID) {
					setNavigationTreeItemSelected(treeID, true);
				}
			}
		}

		OT_UI_VIEWSEL_DBG(">> Graphics selection change completed. Running selection handling");
		this->runSelectionHandling(ot::SelectionOrigin::User);
	}
	catch (const std::exception& _e)
	{
		OT_LOG_ES("Exception during selection handling: " << _e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error during selection handling");
	}
}

ot::UID AppBase::tryGetTreeIDFromModelEntityID(ot::UID _modelID) const
{
	try {
		return ViewerAPI::getTreeIDFromModelEntityID(_modelID);
	}
	catch (...) {
		return ot::invalidUID;
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Text editor slots

void AppBase::slotTextEditorSaveRequested()
{
	ot::TextEditorView* view = dynamic_cast<ot::TextEditorView*>(sender());
	if (!view)
	{
		OT_LOG_E("View not found");
		return;
	}

	try
	{
		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);
		ot::TextEditor* edit = view->getTextEditor();
		const std::string txt = edit->toPlainText().toStdString();
		ot::JsonDocument doc = ot::TextEditorActionHandler::createTextEditorSaveRequestDocument(
			view->getViewData().getEntityName(),
			txt,
			edit->hasMoreToLoad() ? edit->getNextChunkStartIndex() : 0
		);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage rMsg = ot::ReturnMessage::fromJson(response);
		if (rMsg != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + rMsg.getWhat());
			return;
		}
		else
		{
			edit->setContentSaved();
			edit->setNextChunkStartIndex(txt.size());
			ot::UID globalActiveViewModel = -1;
			ViewerAPI::notifySceneNodeAboutViewChange(globalActiveViewModel, view->getViewData().getEntityName(), ot::ViewChangedState::ChangesSaved, view->getViewData().getViewType());
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotTextLoadNextRequested(size_t _nextChunkStartIndex)
{
	ot::TextEditor* editor = dynamic_cast<ot::TextEditor*>(sender());
	if (!editor)
	{
		OT_LOG_E("Invalid sender");
		return;
	}

	for (const auto& viewPair : m_textEditors)
	{
		if (viewPair.second->getTextEditor() == editor)
		{
			ViewerAPI::loadNextDataChunk(viewPair.second->getViewData().getEntityName(), ot::WidgetViewBase::ViewText, _nextChunkStartIndex);
			break;
		}
	}
}

void AppBase::slotTextLoadAllRequested(size_t _nextChunkStartIndex)
{
	ot::TextEditor* editor = dynamic_cast<ot::TextEditor*>(sender());
	if (!editor)
	{
		OT_LOG_E("Invalid sender");
		return;
	}

	for (const auto& viewPair : m_textEditors)
	{
		if (viewPair.second->getTextEditor() == editor)
		{
			ViewerAPI::loadRemainingData(viewPair.second->getViewData().getEntityName(), ot::WidgetViewBase::ViewText, _nextChunkStartIndex);
			break;
		}
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Table slots

void AppBase::slotTableSaveRequested()
{
	ot::Table* table = dynamic_cast<ot::Table*>(sender());
	if (table == nullptr)
	{
		OT_LOG_E("Table cast failed");
		return;
	}

	try
	{
		ot::TableView* view = dynamic_cast<ot::TableView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(table));
		if (!view)
		{
			OT_LOG_W("View not found");
			return;
		}

		ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);

		ot::TableCfg cfg = table->createConfig();
		ot::BasicEntityInformation entityInfo(view->getViewData());
		cfg.setEntityInformation(entityInfo);

		ot::JsonDocument doc = ot::TableActionHandler::createTableSaveRequestDocument(cfg);

		std::string response;
		if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
		{
			OT_LOG_E("Failed to send http request");
			return;
		}

		ot::ReturnMessage rMsg = ot::ReturnMessage::fromJson(response);
		if (rMsg != ot::ReturnMessage::Ok)
		{
			OT_LOG_E("Request failed: " + rMsg.getWhat());
			return;
		}

		table->setContentChanged(false);

		const ot::UID globalActiveViewModel = -1;
		ViewerAPI::notifySceneNodeAboutViewChange(globalActiveViewModel, view->getViewData().getEntityName(), ot::ViewChangedState::ChangesSaved, view->getViewData().getViewType());

	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}
	catch (...)
	{
		OT_LOG_E("[FATAL] Unknown error");
	}
}

void AppBase::slotTableColumnFilterChanged(const ot::HeaderFilterState& _filterState)
{
	ot::Table* table = dynamic_cast<ot::Table*>(sender());
	if (table == nullptr)
	{
		OT_LOG_E("Table cast failed");
		return;
	}

	ot::TableView* view = dynamic_cast<ot::TableView*>(ot::GlobalWidgetViewManager::instance().findViewFromWidget(table));
	if (!view)
	{
		OT_LOG_W("View not found");
		return;
	}

	// Prepare event data
	ot::BasicServiceInformation info = ot::GlobalWidgetViewManager::instance().getOwnerFromView(view);
	ot::TableFilterChangeEvent eventData(view->getViewData());

	std::list<ot::ValueComparisonDescription> filterDescriptions;
	for (const auto& [logicalIndex, options] : _filterState.getActiveFilters())
	{
		// Get header item to determine column name
		auto headerItem = table->horizontalHeaderItem(logicalIndex);
		if (!headerItem)
		{
			OT_LOG_E("Failed to get header item for filter change event");
			return;
		}

		std::string columnName = headerItem->text().toStdString();

		// Create filter descriptions for all selected options
		QStringList selectedOptions = options;
		for (const auto& opt : selectedOptions)
		{
			ot::ValueComparisonDescription desc;
			desc.setName(columnName);
			desc.setComparator("=");
			desc.setValue(opt.toStdString());
			filterDescriptions.push_back(std::move(desc));
		}
	}

	eventData.setFilterDescriptions(std::move(filterDescriptions));

	// Notify
	ot::JsonDocument doc = ot::TableActionHandler::createTableColumnFilterChangeRequestDocument(eventData);

	std::string response;
	if (!m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, info, doc, response))
	{
		OT_LOG_E("Failed to send http request");
		return;
	}

	ot::ReturnMessage rMsg = ot::ReturnMessage::fromJson(response);
	if (rMsg != ot::ReturnMessage::Ok)
	{
		OT_LOG_E("Request failed: " + rMsg.getWhat());
		return;
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Version graph slots

void AppBase::slotVersionSelected(const std::string& _versionName)
{
	m_ExternalServicesComponent->versionSelected(_versionName);
}

void AppBase::slotVersionDeselected()
{
	if (m_propertyGrid) m_propertyGrid->getPropertyGrid()->clear();
	m_ExternalServicesComponent->versionDeselected();
}

void AppBase::slotRequestVersion(const std::string& _versionName)
{
	m_ExternalServicesComponent->activateVersion(_versionName);
}

// ###########################################################################################################################################################################################################################################################################################################################

// View management slots

QString AppBase::determineAvailableViewTabText(const QString& _initialTabText)
{
	if (!ot::GlobalWidgetViewManager::instance().getViewTitleExists(_initialTabText.toStdString()))
	{
		return _initialTabText;
	}

	int v = 1;
	QString nxt = _initialTabText + " [" + QString::number(v) + "]";
	while (ot::GlobalWidgetViewManager::instance().getViewTitleExists(nxt.toStdString()))
	{
		nxt = _initialTabText + " [" + QString::number(++v) + "]";
	}
	return nxt;
}

void AppBase::slotViewAdded(ot::WidgetView* _newView)
{
	OTAssertNullptr(_newView);
	if (_newView->getViewData().getViewFlags() & ot::WidgetViewBase::ViewIsCentral)
	{
		const auto& viewerType = _newView->getViewData().getViewType();
		const ot::UID globalActiveViewModel = -1;
		ViewerAPI::notifySceneNodeAboutViewChange(globalActiveViewModel, _newView->getViewData().getEntityName(), ot::ViewChangedState::ViewOpened, viewerType);
	}
}

void AppBase::slotViewFocusChanged(ot::WidgetView* _previousView, ot::WidgetView* _focusedView)
{
	OT_UI_VIEWSEL_DBG("View focus changed. { \"Previous\": \"" << (_previousView ? _previousView->getViewData().getEntityName() : "<None>") <<
		"\", \"Focused\": " << (_focusedView ? _focusedView->getViewData().getEntityName() : "<None>") << "\" }");

	if (_focusedView == _previousView)
	{
		OT_LOG_D("Focused view is the same as previous view... Ignoring focus change.");
		return;
	}

	if (_previousView)
	{
		m_navigationManager.slotViewDeselected();

		if (m_lastFocusedView == _previousView)
		{
			m_lastFocusedView = nullptr;
		}
		if (m_lastFocusedCentralView == _previousView)
		{
			m_lastFocusedCentralView = nullptr;
		}
	}

	// Newly focused (focus in)
	if (_focusedView)
	{

		// Avoid focus change to same view
		if (_focusedView == m_lastFocusedView)
		{
			return;
		}
		m_lastFocusedView = _focusedView;
		ot::WidgetViewBase focusedData = _focusedView->getViewData();

		m_navigationManager.slotViewSelected();

		// Forward focus events of central views to the viewer component
		if (focusedData.getViewFlags() & ot::WidgetViewBase::ViewIsCentral)
		{
			// Update graphics picker content
			ot::GraphicsViewView* graphicsView = dynamic_cast<ot::GraphicsViewView*>(_focusedView);

			if (graphicsView)
			{
				m_graphicsPickerManager.setCurrentKey(graphicsView->getGraphicsView()->getPickerKey());
			}
			else
			{
				m_graphicsPickerManager.clearPicker();
			}

			ak::aTreeWidget* tree = m_projectNavigation->getTree();

			if (!(m_viewHandling & (ot::ViewHandlingFlag::SkipEntitySelection | ot::ViewHandlingFlag::SkipViewHandling)))
			{
				// Skip entity selection if configured
				QSignalBlocker sigBlock(tree);

				OT_UI_VIEWSEL_DBG("+ View focus changed: Clearing selection");

				// Reset current selection
				tree->deselectAllItems(false);
			}
			{
				QSignalBlocker sigBlock(tree);

				OT_UI_VIEWSEL_DBG("+ View focus changed: Restoring selection");

				bool autoExpand = tree->getExpandParentsOnSelectionChange();
				tree->setExpandParentsOnSelectionChange(false);

				tree->setItemsSelected(_focusedView->getVisualizingItems().getSelectedNavigationItems(), true);

				tree->setExpandParentsOnSelectionChange(autoExpand);

				//m_navigationManager.setSelectedItems(tree->selectedItems());
			}

			// Update focus information
			m_lastFocusedCentralView = _focusedView;

			if (!m_navigationManager.isSelectionHandlingRunning())
			{
				OT_UI_VIEWSEL_DBG("+ View focus changed: Running selection handling");
				// Run selection handling if currently no selection handling is running
				//this->runSelectionHandling(ot::SelectionOrigin::View);
			}

			this->runSelectionHandling(ot::SelectionOrigin::View);

			if (!(m_viewHandling & ot::ViewHandlingFlag::SkipViewHandling))
			{
				OT_UI_VIEWSEL_DBG("+ View focus changed: Auto closing unpinned views");
				this->autoCloseUnpinnedViews(true);
			}
		}

		// Check if view still exists after selection handling and notify viewer component
		if (ot::GlobalWidgetViewManager::instance().findView(focusedData.getEntityName(), focusedData.getViewType()) != nullptr)
		{
			OT_UI_VIEWSEL_DBG("+ View focus changed: Notify viewer component");
			m_viewerComponent->viewerTabChanged(focusedData);
		}
	}
	else
	{
		// no view focused
	}

	OT_UI_VIEWSEL_DBG(">> View focus changed completed");
}

void AppBase::slotViewCloseRequested(ot::WidgetView* _view)
{
	if (!(_view->getViewData().getViewFlags() & ot::WidgetViewBase::ViewIsCloseable))
	{
		return;
	}

	OT_UI_VIEWSEL_DBG("Closing view request");

	if (_view->getViewContentModified())
	{
		ot::MessageDialogCfg msgCfg;
		msgCfg.setButtons(ot::MessageDialogCfg::Yes | ot::MessageDialogCfg::No);
		msgCfg.setTitle("Data Changed");
		msgCfg.setText("You have unsaved changes in \"" + _view->getViewData().getTitle() + "\". If you continue unsaved changes will be lost. Continue?");
		msgCfg.setIcon(ot::MessageDialogCfg::Warning);

		if (ot::MessageDialog::showDialog(msgCfg, this->mainWindow()) != ot::MessageDialogCfg::Yes)
		{
			return;
		}
	}

	// Cleanup data
	this->cleanupWidgetViewInfo(_view);
	std::string viewName = _view->getViewData().getEntityName();
	ot::WidgetViewBase::ViewType viewType = _view->getViewData().getViewType();
	ot::UID globalActiveViewModel = -1;
	ViewerAPI::notifySceneNodeAboutViewChange(globalActiveViewModel, viewName, ot::ViewChangedState::ViewClosed, viewType);

	auto& manager = ot::GlobalWidgetViewManager::instance();

	// Store current selection and view information
	ot::WidgetView* lastStoredView = manager.getCurrentlyFocusedView();

	// Deselect navigation item if exists
	auto tree = m_projectNavigation->getTree();
	{
		QSignalBlocker sigBlock(tree);
		const ot::SelectionInformation& viewSelectionInfo = _view->getVisualizingItems();
		ot::UIDList toDeselect = viewSelectionInfo.getSelectedNavigationItems();
		if (!toDeselect.empty())
		{
			OT_UI_VIEWSEL_DBG("+ Deselecting navigation items");
			tree->setItemsSelected(toDeselect, false);
		}
	}

	// Now close the view
	OT_UI_VIEWSEL_DBG("+ Closing actual view");
	manager.closeView(viewName, _view->getViewData().getViewType());
	
	if (lastStoredView && _view != lastStoredView && manager.getCurrentlyFocusedView() == lastStoredView)
	{
		QSignalBlocker sigBlock(tree);
		OT_UI_VIEWSEL_DBG("+ Restore view selection");
		tree->setItemsSelected(lastStoredView->getVisualizingItems().getSelectedNavigationItems(), true);
	}

	if (!manager.isMultiClosingViews())
	{
		this->runSelectionHandling(ot::SelectionOrigin::User);
	}

	OT_UI_VIEWSEL_DBG(">> Closing view request completed");
}

void AppBase::slotViewTabClicked(ot::WidgetView* _view)
{
	_view->setAsCurrentViewTab();
}

void AppBase::slotViewDataModifiedChanged(ot::WidgetView* _view)
{
	if (!_view)
	{
		return;
	}

	if (_view->getViewData().getViewFlags() & ot::WidgetViewBase::ViewIsCentral)
	{
		if (!m_viewerComponent)
		{
			OT_LOG_W("No viewer set");
			return;
		}

		m_viewerComponent->viewDataModifiedChanged(_view->getViewData().getEntityName(), _view->getViewData().getViewType(), _view->getViewContentModified());
	}
}

bool AppBase::focusLastAddedCentralView()
{
	const std::list<ot::WidgetView*> lst({  });
	//const std::list<ot::WidgetView*> lst({ m_defaultView });
	return ot::GlobalWidgetViewManager::instance().focusLastAddedCentralView(lst);
}

void AppBase::multicloseViewsCompleted()
{
	UIRunUserSelectionHandlingRequest::makeRequest(true);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Project management slots

void AppBase::slotCreateProject()
{
	ProjectManagement projectManager(m_loginData);

	if (!projectManager.InitializeConnection())
	{
		OT_LOG_E("Failed to initialize connection");
		return;
	}

	std::string currentName = m_welcomeScreen->getCurrentQuickFilter().toStdString();
	// Check if any changes were made to the current project. Will receive a false if the user presses cancel
	if (!checkForContinue("Create New Project")) { return; }

	// Check whether the project is currently opened in other instance of the ui
	if (currentName != m_currentProjectInfo.getProjectName())
	{
		// We have not currently opened this project, check if it is opened elsewhere
		std::string projectUser;
		if (m_ExternalServicesComponent->projectIsOpened(currentName, projectUser))
		{
			std::string msg("The project with the name \"");
			msg.append(currentName.c_str());
			msg.append("\" does already exist and is currently opened by user: \"");
			msg.append(projectUser.c_str());
			msg.append("\".");

			this->slotShowErrorPrompt("Create New Project", msg, "");
			return;
		}
	}

	UserManagement userManager(m_loginData);
	assert(userManager.checkConnection()); // Failed to connect

	// Create new project dialog
	ot::CreateProjectDialog newProjectDialog(this->mainWindow());

	// Initialize data
	newProjectDialog.setProjectTemplates(m_ExternalServicesComponent->getListOfProjectTemplates());
	newProjectDialog.setCurrentProjectName(m_welcomeScreen->getCurrentQuickFilter());

	newProjectDialog.selectProjectType(userManager.restoreSetting("CreateProject.Type"), userManager.restoreSetting("CreateProject.Template"));

	this->connect(&newProjectDialog, &ot::CreateProjectDialog::createProject, &newProjectDialog, &ot::CreateProjectDialog::closeOk);

	ot::Dialog::DialogResult result = newProjectDialog.showDialog();

	this->disconnect(&newProjectDialog, &ot::CreateProjectDialog::createProject, &newProjectDialog, &ot::CreateProjectDialog::closeOk);

	if (result != ot::Dialog::Ok)
	{
		return;
	}

	currentName = newProjectDialog.getProjectName();
	std::string projectType = newProjectDialog.getProjectType();
	std::string templateName = newProjectDialog.getTemplateName(true);

	bool canBeDeleted = false;
	if (projectManager.projectExists(currentName, canBeDeleted))
	{
		if (!canBeDeleted)
		{
			// Notify that the project already exists and can not be deleted
			this->slotShowErrorPrompt("Create New Project", "A project with the name \"" + currentName + "\" does already exist and belongs to another owner.", "");
			return;
		}

		std::string msg("A project with the name \"" + currentName + "\" does already exist. Do you want to overwrite it?\nThis cannot be undone.");

		if (this->showPrompt("Create New Project", msg, "", ot::MessageDialogCfg::Warning, ot::MessageDialogCfg::Yes | ot::MessageDialogCfg::No) != ot::MessageDialogCfg::Yes)
		{
			return;
		}

		// Check if the project it the same project as the currently open one
		if (currentName == m_currentProjectInfo.getProjectName())
		{
			m_ExternalServicesComponent->closeProject(false);
			m_state &= (~AppState::ProjectOpenState);
		}

		// Delete Project
		projectManager.deleteProject(currentName);
		m_welcomeScreen->slotRefreshProjectList();
	}

	projectManager.createProject(currentName, projectType, m_loginData.getUserName(), templateName);
	userManager.addRecentProject(currentName);
	userManager.storeSetting("CreateProject.Type", projectType);
	userManager.storeSetting("CreateProject.Template", templateName);

	// Close project
	if (m_currentProjectInfo.getProjectName().length() > 0)
	{
		m_ExternalServicesComponent->closeProject(false);
		m_state &= (~AppState::ProjectOpenState);
	}

	if (m_ExternalServicesComponent->openProject(currentName, projectType, projectManager.getProjectCollection(currentName), std::string()))
	{
		m_state |= AppState::ProjectOpenState;
	}
}

void AppBase::slotOpenProject()
{
	auto selectedProjects = m_welcomeScreen->getSelectedProjects();
	if (selectedProjects.empty())
	{
		return;
	}

	if (selectedProjects.size() != 1)
	{
		OT_LOG_E("Can not open multiple projects");
		return;
	}
	this->slotOpenSpecificProject(QString::fromStdString(selectedProjects.front().getProjectName()), QString());
}

void AppBase::slotOpenProjectFromIndex(int _index)
{
	if (!m_welcomeScreen)
	{
		OT_LOG_E("No welcome screen available");
		return;
	}

	auto projInfo = m_welcomeScreen->getProjectInformationAt(_index);
	if (projInfo.has_value())
	{
		this->slotOpenSpecificProject(QString::fromStdString(projInfo->getProjectName()), QString());
	}
}

void AppBase::slotRefreshProjectOverivew()
{
	if (!m_welcomeScreen)
	{
		OT_LOG_E("No welcome screen available");
		return;
	}

	m_welcomeScreen->slotRefreshProjectList();
}

void AppBase::slotOpenSpecificProject(const QString& _projectName, const QString& _projectVersion)
{
	// Check if any changes were made to the current project. Will receive a false if the user presses cancel
	if (!checkForContinue("Open Project"))
	{
		return;
	}

	const std::string cProjectName = _projectName.toStdString();
	const std::string cProjectVersion = _projectVersion.toStdString();

	bool canBeDeleted = false;
	ProjectManagement projectManager(m_loginData);

	if (projectManager.projectExists(cProjectName, canBeDeleted))
	{
		// Check whether the project is currently opened in this or another other instance of the ui
		if (cProjectName == m_currentProjectInfo.getProjectName())
		{
			this->slotShowInfoPrompt("Open Project", "The project with the name \"" + cProjectName + "\" is already opened in this instance.", "");
			return;
		}
		else
		{
			// We have not currently opened this project, check if it is opened elsewhere
			std::string projectUser;
			if (m_ExternalServicesComponent->projectIsOpened(cProjectName, projectUser))
			{
				this->slotShowErrorPrompt("Open Project", "The project with the name \"" + cProjectName + "\" is already opened by user: \"" + projectUser + "\".", "");
				return;
			}
		}

		// Now we need to check whether we are able to open this project
		std::string projectCollection = projectManager.getProjectCollection(cProjectName);
		std::string projectType = projectManager.getProjectType(cProjectName);

		UserManagement userManager(m_loginData);
		assert(userManager.checkConnection()); // Failed to connect

		if (!projectManager.canAccessProject(projectCollection))
		{
			this->slotShowErrorPrompt("Open Project", "Unable to access this project. The access permission might have been changed.", "");

			userManager.removeRecentProject(cProjectName);
			m_welcomeScreen->slotRefreshProjectList();
			return;
		}

		// Close already opened project
		if (m_currentProjectInfo.getProjectName().length() > 0)
		{
			m_ExternalServicesComponent->closeProject(false);
			m_state &= (~AppState::ProjectOpenState);
		}

		// Open project
		if (m_ExternalServicesComponent->openProject(cProjectName, projectType, projectCollection, cProjectVersion))
		{
			userManager.addRecentProject(cProjectName);
			m_state |= AppState::ProjectOpenState;
			m_welcomeScreen->slotRefreshProjectList();

			// Notify authorization service about project open to update last access time
			projectManager.notifyProjectOpened(cProjectName);
		}
	}
	else
	{

		UserManagement userManager(m_loginData);
		assert(userManager.checkConnection()); // Failed to connect

		this->slotShowErrorPrompt("Open Project", "Unable to access this project. The access permission might have been changed or the project has been deleted.", "");

		userManager.removeRecentProject(cProjectName);
		m_welcomeScreen->slotRefreshProjectList();
	}
}

void AppBase::slotCopyProject()
{
	auto lst = m_welcomeScreen->getSelectedProjects();
	if (lst.size() != 1)
	{
		OT_LOG_E("Invalid selection");
		return;
	}

	ProjectManagement projectManager(m_loginData);

	const std::string& selectedProjectName = lst.front().getProjectName();

	CopyProjectDialog dia(QString::fromStdString(selectedProjectName), projectManager, m_welcomeScreen->getQWidget());
	if (dia.showDialog() != ot::Dialog::Ok)
	{
		return;
	}

	std::string newProjectName = dia.getProjectName().toStdString();

	bool canBeDeleted = false;
	if (projectManager.projectExists(newProjectName, canBeDeleted))
	{
		if (!canBeDeleted)
		{
			OT_LOG_E("Copy project: Existing project should be overwritten, but could not.");
			return;
		}

		projectManager.deleteProject(newProjectName);
	}

	projectManager.copyProject(selectedProjectName, newProjectName, m_loginData.getUserName());

	// Now we add the copied project to the recently used projects list
	UserManagement userManager(m_loginData);
	if (!userManager.checkConnection())
	{
		OT_LOG_E("Failed to connect");
		return;
	}
	userManager.addRecentProject(newProjectName);

	// And refresh the view
	m_welcomeScreen->slotRefreshProjectList();
}

void AppBase::slotRenameProject()
{
	auto lst = m_welcomeScreen->getSelectedProjects();
	if (lst.size() != 1)
	{
		OT_LOG_E("Invalid selection");
		return;
	}

	ProjectManagement projectManager(m_loginData);

	const std::string& selectedProjectName = lst.front().getProjectName();

	RenameProjectDialog dia(QString::fromStdString(selectedProjectName), projectManager, m_welcomeScreen->getQWidget());
	if (dia.showDialog() != ot::Dialog::Ok)
	{
		return;
	}

	std::string newProjectName = dia.getProjectName().toStdString();

	// Check whether new project name already exists
	bool canBeDeleted = false;
	if (projectManager.projectExists(newProjectName, canBeDeleted))
	{
		OT_LOG_E("Rename project: A project with the new name already exists");
		return;
	}

	if (selectedProjectName != m_currentProjectInfo.getProjectName())
	{
		std::string projectUser;
		if (m_ExternalServicesComponent->projectIsOpened(selectedProjectName, projectUser))
		{
			std::string msg("The project with the name \"");
			msg.append(selectedProjectName);
			msg.append("\" is currently opened by user: \"");
			msg.append(projectUser);
			msg.append("\".");
			this->slotShowErrorPrompt("Rename Project", msg, "");

			return;
		}
	}

	// Check if the project is currently open
	bool reopenProject = false;
	if (m_currentProjectInfo.getProjectName() == selectedProjectName)
	{
		m_ExternalServicesComponent->closeProject(false);
		m_state &= (~AppState::ProjectOpenState);
		reopenProject = true;
	}

	projectManager.renameProject(selectedProjectName, newProjectName);

	// Now we add the copied project to the recently used projects list
	UserManagement userManager(m_loginData);
	if (!userManager.checkConnection())
	{
		OT_LOG_E("Failed to establish connection");
	}
	userManager.addRecentProject(newProjectName);
	userManager.removeRecentProject(selectedProjectName);

	// Reopen the project if needed
	if (reopenProject && m_ExternalServicesComponent->openProject(newProjectName, projectManager.getProjectType(newProjectName), projectManager.getProjectCollection(newProjectName), std::string()))
	{
		m_state |= AppState::ProjectOpenState;
	}

	// Refresh the view
	m_welcomeScreen->slotRefreshProjectList();
}

void AppBase::slotDeleteProject()
{
	auto lst = m_welcomeScreen->getSelectedProjects();

	QString txt;
	if (lst.size() == 1)
	{
		txt = "Do you want to delete the project \"" + QString::fromStdString(lst.front().getProjectName()) + "\"?\nThis operation can not be undone.";
	}
	else
	{
		txt = "Do you want to delete the selected projects (" + QString::number(lst.size()) + " projects selected)? This operation can not be undone.";
	}
	QMessageBox msgBox(QMessageBox::Warning, "Confirm Delete", txt, QMessageBox::Yes | QMessageBox::No, this->mainWindow());
	if (msgBox.exec() != QMessageBox::Yes)
	{
		return;
	}

	m_welcomeScreen->selectedProjectAboutToBeRemoved();

	ProjectManagement projectManager(m_loginData);
	UserManagement userManager(m_loginData);
	if (!userManager.checkConnection())
	{
		OT_LOG_E("User manager failed to connect");
		return;
	}

	for (const ot::ProjectInformation& proj : lst)
	{

		bool projectIsLocked = false;

		if (proj.getProjectName() != m_currentProjectInfo.getProjectName())
		{
			std::string projectUser;
			if (m_ExternalServicesComponent->projectIsOpened(proj.getProjectName(), projectUser))
			{
				std::string msg("The project with the name \"");
				msg.append(proj.getProjectName());
				msg.append("\" is currently opened by user: \"");
				msg.append(projectUser);
				msg.append("\".");
				this->slotShowErrorPrompt("Delete Project", msg, "");

				continue;
			}
		}

		// Check if the project it the same project as the currently open one
		if (proj.getProjectName() == m_currentProjectInfo.getProjectName())
		{
			m_ExternalServicesComponent->closeProject(false);
			m_state &= (~AppState::ProjectOpenState);
		}

		projectManager.deleteProject(proj.getProjectName());
		userManager.removeRecentProject(proj.getProjectName());
	}

	m_welcomeScreen->slotRefreshProjectList();
}

void AppBase::slotExportProject()
{
	auto lst = m_welcomeScreen->getSelectedProjects();
	if (lst.size() != 1)
	{
		OT_LOG_E("Invalid selection");
		return;
	}

	const std::string& selectedProjectName = lst.front().getProjectName();

	this->slotLockUI(true);

	// Show the export file selector 
	QString exportFileName = QFileDialog::getSaveFileName(
		nullptr,
		"Export Project To File",
		QDir::currentPath() + "/" + QString::fromStdString(selectedProjectName),
		QString("*.otproj ;; All files (*.*)"));

	// Now export the current project to the file

	if (!exportFileName.isEmpty())
	{
		std::thread workerThread(&AppBase::exportProjectWorker, this, selectedProjectName, exportFileName.toStdString());
		workerThread.detach();
	}
	else
	{
		slotLockUI(false);
	}
}

void AppBase::slotManageProjectAccess()
{
	auto lst = m_welcomeScreen->getSelectedProjects();
	if (lst.size() != 1)
	{
		OT_LOG_E("Invalid selection");
		return;
	}

	const std::string& selectedProjectName = lst.front().getProjectName();

	this->slotLockUI(true);

	// Show the ManageAccess Dialog box
	ManageAccess accessManager(m_loginData.getAuthorizationUrl(), selectedProjectName, m_welcomeScreen->getQWidget());
	accessManager.showDialog();

	this->slotLockUI(false);
}

void AppBase::slotManageProjectOwner()
{
	auto lst = m_welcomeScreen->getSelectedProjects();
	if (lst.size() != 1)
	{
		OT_LOG_E("Invalid selection");
		return;
	}

	const std::string& selectedProjectName = lst.front().getProjectName();

	ManageProjectOwner ownerManager(m_loginData.getAuthorizationUrl(), selectedProjectName, m_loginData.getUserName(), m_welcomeScreen->getQWidget());

	ownerManager.showDialog();

	// Now we need to check whether we have no longer access to the project
	ProjectManagement projectManager(m_loginData);
	std::string projectCollection = projectManager.getProjectCollection(selectedProjectName);
	bool hasAccess = projectManager.canAccessProject(projectCollection);

	if (!hasAccess)
	{
		// We need to close the project if it is currently open
		if (m_currentProjectInfo.getProjectName() == selectedProjectName)
		{
			m_ExternalServicesComponent->closeProject(false);
		}

		// Remove the project from the recent project list
		UserManagement userManager(AppBase::instance()->getCurrentLoginData());
		if (!userManager.checkConnection())
		{
			OT_LOG_E("User manager connection failed");
			return;
		}
		userManager.removeRecentProject(selectedProjectName);
	}

	m_welcomeScreen->slotRefreshProjectList();
}

void AppBase::refreshWelcomeScreen()
{
	m_welcomeScreen->slotRefreshProjectList();
}

QStringList AppBase::getAvailableProjectNames() const
{
	QStringList result;
	if (m_welcomeScreen)
	{
		auto projects = m_welcomeScreen->getAllProjects();
		for (const auto& proj : projects)
		{
			result.append(QString::fromStdString(proj.getProjectName()));
		}
		result.sort();
	}
	else
	{
		OT_LOG_E("No welcome screen available");
	}
	return result;
}

void AppBase::downloadInstaller(QString gssUrl)
{
	std::string tempFolder;
	std::string fileName = "Install_OpenTwin_Frontend.exe";
	std::string error;

	if (downloadFrontendInstaller(gssUrl.toStdString(), fileName, tempFolder, error, m_loginDialog))
	{
		QMessageBox msgBox(QMessageBox::Information, "Update Download Successful",
			"The update has been downloaded successfully and will be installed after pressing the OK button.\n\n"
			"Please wait until the login screen will be re-opened.", QMessageBox::Ok);

		msgBox.setWindowIcon(ot::IconManager::getApplicationIcon());
		msgBox.exec();

		std::string applicationPath = tempFolder + "\\" + fileName;
		std::string commandLine = "\"" + applicationPath + "\" /S";
		OT_PROCESS_HANDLE processHandle;
		ot::SystemProcess::runApplication(applicationPath, commandLine, processHandle);
		exit(ot::AppExitCode::Success);
	}
	else
	{
		// Error in downloading the installer
		QMessageBox msgBox(QMessageBox::Critical, "Login Error", error.c_str(), QMessageBox::Ok);
		msgBox.exec();
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Property grid slots

void AppBase::slotPropertyGridValuesChanged(const std::list<const ot::Property*> _properties)
{
	// We first ask the viewer whether it needs to handle the property grid change.
	if (!m_viewerComponent->propertyGridValuesChanged(_properties))
	{
		// If not, we pass this change on to the external services component
		m_ExternalServicesComponent->propertyGridValuesChanged(_properties);
	}
}

void AppBase::slotPropertyGridTemporaryChangesCleared()
{
	OTAssertNullptr(m_ExternalServicesComponent);
	m_ExternalServicesComponent->temporaryPropertyChangeCleared();
}

void AppBase::slotPropertyGridValueTemporarlyChanged(const ot::Property* _property)
{
	OTAssertNullptr(m_ExternalServicesComponent);
	m_ExternalServicesComponent->propertyGridValueChangedTemporarly(_property);
}

void AppBase::slotPropertyGridValueDeleteRequested(const ot::Property* _property)
{
	m_ExternalServicesComponent->propertyGridValueDeleteRequested(_property);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Tree slots

void AppBase::setNavigationTreeSortingEnabled(bool _enabled)
{
	m_projectNavigation->getTree()->setSortingEnabled(_enabled);
}

void AppBase::setNavigationTreeMultiselectionEnabled(bool _enabled)
{
	m_projectNavigation->getTree()->setMultiSelectionEnabled(_enabled);
}

void AppBase::clearNavigationTree()
{
	m_projectNavigation->getTree()->clear();
}

ot::UID AppBase::findNavigationTreeItemByName(const QString& _itemName)
{
	return m_projectNavigation->getTree()->getItemUID(_itemName, '/');
}

ot::UID AppBase::addNavigationTreeItem(const ot::EntityTreeItem& _itemInfo)
{
	return m_projectNavigation->getTree()->add(_itemInfo);
}

void AppBase::setNavigationTreeItemIcon(ot::UID _itemID, const QString& _iconName, const QString& _iconDefaultPath)
{
	QString fullIconPath;
	if (_iconName.indexOf('/') == -1)
	{
		fullIconPath += _iconDefaultPath + "/";
	}
	fullIconPath += _iconName;
	//If no data type was set, png is set as default.
	if (fullIconPath.indexOf('.') == -1)
	{
		fullIconPath += ".png";
	}
	m_projectNavigation->getTree()->setItemIcon(_itemID, ot::IconManager::getIcon(fullIconPath));
}

void AppBase::setNavigationTreeItemText(ot::UID _itemID, const QString& _itemName)
{
	m_projectNavigation->getTree()->setItemText(_itemID, _itemName);
}

void AppBase::setNavigationTreeItemsSelected(const ot::UIDList& _itemIDs, bool _selected, bool _clearOtherSelection, bool _expandParents)
{
	{
		QSignalBlocker sigBlock(m_projectNavigation->getTree());
		if (_clearOtherSelection)
		{
			m_projectNavigation->getTree()->deselectAllItems(false);
		}
		m_projectNavigation->getTree()->setItemsSelected(_itemIDs, _selected);

		if (_expandParents)
		{
			for (ot::UID itemID : _itemIDs)
			{
				m_projectNavigation->getTree()->expandAllParents(itemID);
			}
		}
	}

	slotTreeItemSelectionChanged();
}

void AppBase::setNavigationTreeItemSelected(ot::UID _itemID, bool _isSelected)
{
	m_projectNavigation->getTree()->setItemSelected(_itemID, _isSelected);
}

void AppBase::setSingleNavigationTreeItemSelected(ot::UID _itemID, bool _isSelected)
{
	m_projectNavigation->getTree()->setSingleItemSelected(_itemID, _isSelected);
}

void AppBase::expandSingleNavigationTreeItem(ot::UID _itemID, bool _isExpanded)
{
	m_projectNavigation->getTree()->expandItem(_itemID, _isExpanded);
}

bool AppBase::isTreeItemExpanded(ot::UID _itemID)
{
	return m_projectNavigation->getTree()->isItemExpanded(_itemID);
}

bool AppBase::isTreeItemSelected(ot::UID _itemID)
{
	const ot::UIDList& lst = m_projectNavigation->getTree()->selectedItems();
	return std::find(lst.begin(), lst.end(), _itemID) != lst.end();
}

void AppBase::toggleNavigationTreeItemSelection(ot::UID _itemID, bool _considerChilds)
{
	bool autoConsiderChilds = m_projectNavigation->getTree()->getAutoSelectAndDeselectChildrenEnabled();

	m_projectNavigation->getTree()->setAutoSelectAndDeselectChildrenEnabled(_considerChilds);
	m_projectNavigation->getTree()->toggleItemSelection(_itemID);
	m_projectNavigation->getTree()->setAutoSelectAndDeselectChildrenEnabled(autoConsiderChilds);
}

void AppBase::removeNavigationTreeItems(const std::vector<ot::UID>& itemIds)
{
	m_projectNavigation->getTree()->deleteItems(itemIds);
}

void AppBase::clearNavigationTreeSelection()
{
	m_projectNavigation->getTree()->deselectAllItems(true);
}

QString AppBase::getNavigationTreeItemText(UID _itemID)
{
	return m_projectNavigation->getTree()->getItemText(_itemID);
}

const ot::SelectionInformation& AppBase::getSelectedNavigationTreeItems()
{
	return m_navigationManager.getSelectionInformation();
}

void AppBase::slotTreeItemSelectionChanged()
{
	OT_UI_VIEWSEL_DBG("Tree item selection changed");
	this->runSelectionHandling(ot::SelectionOrigin::User);
	OT_UI_VIEWSEL_DBG(">> Tree item selection changed completed");
}

void AppBase::slotTreeItemTextChanged(QTreeWidgetItem* _item, int _column)
{
	ak::aTreeWidgetItem* actualItem = dynamic_cast<ak::aTreeWidgetItem*>(_item);
	if (actualItem)
	{
		QString newName = actualItem->text(0);
		unsigned long long modelEntityID = ViewerAPI::getModelEntityIDFromTreeID(actualItem->id());
		m_ExternalServicesComponent->itemRenamed(modelEntityID, newName.toStdString());
	}
	else
	{
		OT_LOG_E("Item cast failed");
	}
}

void AppBase::slotTreeItemFocused(QTreeWidgetItem* _item)
{
	ak::aTreeWidgetItem* actualItem = dynamic_cast<ak::aTreeWidgetItem*>(_item);
	if (actualItem)
	{
		ViewerAPI::setHoverTreeItem(actualItem->id());
	}
	else
	{
		OT_LOG_E("Item cast failed");
	}

}

void AppBase::slotHandleSelectionHasChanged(ot::SelectionHandlingResult* _result, ot::SelectionOrigin _eventOrigin)
{
	OT_UI_VIEWSEL_DBG("Handle selection has changed");

	// If true is returned a new view was requested
	ot::SelectionInformation selectionInfo = this->getSelectedNavigationTreeItems();
	ot::SelectionData selectionData;
	selectionData.setSelectedTreeItems(selectionInfo.getSelectedNavigationItems());
	selectionData.setKeyboardModifiers(QApplication::keyboardModifiers());
	selectionData.setSelectionOrigin(_eventOrigin);
	selectionData.setViewHandlingFlags(m_viewHandling);
	(*_result) = m_viewerComponent->handleSelectionChanged(selectionData);

	// Notifiy views about selection change
	ot::UIDList selectedUids;
	m_viewerComponent->getSelectedModelEntityIDs(selectedUids);

	for (auto& plot : m_plots)
	{
		plot.second->getPlot()->setSelectedCurves(selectedUids);
	}

	for (auto& graphics : m_graphicsViews)
	{
		graphics.second->getGraphicsView()->setSelectedElements(selectedUids);
	}

	this->autoCloseUnpinnedViews(!selectionInfo.getSelectedNavigationItems().empty());

	OT_UI_VIEWSEL_DBG(">> Handle selection has changed completed");
}

// ###########################################################################################################################################################################################################################################################################################################################

// Plot slots

void AppBase::slotPlotResetItemSelectionRequest()
{
	OT_UI_VIEWSEL_DBG("Plot reset item selection request");
	ot::Plot* plot = dynamic_cast<ot::Plot*>(sender());
	if (!plot)
	{
		OT_LOG_E("Plot cast failed");
		return;
	}

	try
	{
		QSignalBlocker sigBlock(m_projectNavigation->getTree());

		// Set plot selection
		this->setNavigationTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(plot->getConfig().getEntityID()), true);
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}

	OT_UI_VIEWSEL_DBG(">> Plot reset item selection request completed. Running selection handling");
	this->runSelectionHandling(ot::SelectionOrigin::User);
}

void AppBase::slotPlotCurveDoubleClicked(ot::PlotDataset* _dataset, bool _hasControlModifier)
{
	OT_UI_VIEWSEL_DBG("Plot curve double clicked");

	OTAssertNullptr(_dataset);

	ot::Plot* plot = dynamic_cast<ot::Plot*>(sender());
	if (!plot)
	{
		OT_LOG_E("Plot cast failed");
		return;
	}

	try
	{
		QSignalBlocker sigBlock(m_projectNavigation->getTree());

		ot::UID treeId = ViewerAPI::getTreeIDFromModelEntityID(_dataset->getEntityID());

		if (_hasControlModifier)
		{
			this->toggleNavigationTreeItemSelection(treeId, false);

			// Check if any curve will be visible after the operation
			bool hasSelection = false;
			for (const ot::PlotDataset* data : plot->getAllDatasets())
			{
				if (data->getEntityID() == _dataset->getEntityID() && !this->isTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(data->getEntityID())))
				{
					hasSelection = true;
					break;
				}
				else if (this->isTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(data->getEntityID())))
				{
					hasSelection = true;
					break;
				}
			}

			// If no more curve is selected we select the plot itself and therefore all the curves
			if (!hasSelection)
			{
				this->setNavigationTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(plot->getConfig().getEntityID()), true);
			}

		}
		else
		{
			// Remove plot selection
			this->setNavigationTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(plot->getConfig().getEntityID()), false);

			// Reset selection for other curves in plot
			for (const ot::PlotDataset* data : plot->getAllDatasets())
			{
				if (data->getEntityID() != _dataset->getEntityID())
				{
					this->setNavigationTreeItemSelected(ViewerAPI::getTreeIDFromModelEntityID(data->getEntityID()), false);
				}
			}

			// Set curve selection
			this->setNavigationTreeItemSelected(treeId, true);
		}
	}
	catch (const std::exception& _e)
	{
		OT_LOG_E(_e.what());
	}

	OT_UI_VIEWSEL_DBG(">> Plot curve double clicked completed. Running selection handling");
	this->runSelectionHandling(ot::SelectionOrigin::User);
}

// ###########################################################################################################################################################################################################################################################################################################################

// Notifications

void AppBase::servicesUiSetupCompleted()
{
	// Fit the model after restoring the dock layout has set the 3D viewport size.
	if (m_viewerComponent && getVisible3D())
	{
		const ViewerUIDtype modelID = m_viewerComponent->getActiveViewerModel();
		if (modelID != 0)
		{
			m_viewerComponent->resetAllViews3D(modelID);
		}
	}

	Q_EMIT servicesUiSetupComplete();
}

void AppBase::projectOpenCompleted()
{
	Q_EMIT projectOpened();
}

void AppBase::projectCloseCompleted()
{
	Q_EMIT projectClosed();
}

// ###########################################################################################################################################################################################################################################################################################################################

// Protected: Connector API methods

QWidget* AppBase::getRootWidgetAPI()
{
	return this->mainWindow();
}

void AppBase::lockUIAPI(bool _flag)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotLockUI, Qt::QueuedConnection, _flag);
	}
	else
	{
		this->slotLockUI(_flag);
	}
}

void AppBase::lockSelectionAndModificationAPI(bool _flag)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotLockSelectionAndModification, Qt::QueuedConnection, _flag);
	}
	else
	{
		this->slotLockSelectionAndModification(_flag);
	}
}

void AppBase::setProgressBarVisibilityAPI(QString _progressMessage, bool _progressBaseVisible, bool _continuous)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarVisibility, Qt::QueuedConnection, _progressMessage, _progressBaseVisible, _continuous);
	}
	else
	{
		this->slotSetProgressBarVisibility(_progressMessage, _progressBaseVisible, _continuous);
	}
}

void AppBase::setProgressBarValueAPI(int _progressPercentage)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotSetProgressBarValue, Qt::QueuedConnection, _progressPercentage);
	}
	else
	{
		this->slotSetProgressBarValue(_progressPercentage);
	}
}

void AppBase::displayTemporaryStateMessageAPI(const std::string& _message, int _durationMs)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotDisplayStateMessage, Qt::QueuedConnection, QString::fromStdString(_message), _durationMs);
	}
	else
	{
		this->slotDisplayStateMessage(QString::fromStdString(_message), _durationMs);
	}
}

void AppBase::showInfoPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotShowInfoPrompt, Qt::QueuedConnection, _title, _message, _detailedMessage);
	}
	else
	{
		this->slotShowInfoPrompt(_title, _message, _detailedMessage);
	}
}

void AppBase::showWarningPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotShowWarningPrompt, Qt::QueuedConnection, _title, _message, _detailedMessage);
	}
	else
	{
		this->slotShowWarningPrompt(_title, _message, _detailedMessage);
	}
}

void AppBase::showErrorPromptAPI(const std::string& _title, const std::string& _message, const std::string& _detailedMessage)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotShowErrorPrompt, Qt::QueuedConnection, _title, _message, _detailedMessage);
	}
	else
	{
		this->slotShowErrorPrompt(_title, _message, _detailedMessage);
	}
}

void AppBase::appendOutputMessageAPI(const std::string& _message)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::appendInfoMessage, Qt::QueuedConnection, QString::fromStdString(_message));
	}
	else
	{
		this->appendInfoMessage(QString::fromStdString(_message));
	}
}

void AppBase::appendOutputMessageAPI(const ot::StyledTextBuilder& _message)
{
	QString text = ot::StyledTextConverter::toHtml(_message);
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::appendHtmlInfoMessage, Qt::QueuedConnection, text);
	}
	else
	{
		this->appendHtmlInfoMessage(text);
	}
}

bool AppBase::sendExecuteAPI(const std::string& _receiverUrl, const std::string& _message, std::string& _response)
{
	return m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, _receiverUrl, _message, _response);
}

bool AppBase::sendQueueAPI(const std::string& _receiverUrl, const std::string& _message)
{
	std::string tmp;
	return m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::QUEUE, _receiverUrl, _message, tmp);
}

bool AppBase::sendExecuteToServiceAPI(const ot::BasicServiceInformation& _serviceInfo, const std::string& _message, std::string& _response)
{
	return m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::EXECUTE, _serviceInfo, _message, _response);
}

bool AppBase::sendQueueToServiceAPI(const ot::BasicServiceInformation& _serviceInfo, const std::string& _message)
{
	std::string tmp;
	return m_ExternalServicesComponent->sendRelayedRequest(ExternalServicesComponent::QUEUE, _serviceInfo, _message, tmp);
}

void AppBase::activateModelVersionAPI(const std::string& _versionName)
{
	if (QThread::currentThread() != this->thread())
	{
		QMetaObject::invokeMethod(this, &AppBase::slotRequestVersion, Qt::QueuedConnection, _versionName);
	}
	else
	{
		this->slotRequestVersion(_versionName);
	}
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private: Helper functions

void AppBase::cleanupWidgetViewInfo(ot::WidgetView* _view)
{
	ot::GraphicsViewView* graphics = dynamic_cast<ot::GraphicsViewView*>(_view);
	ot::TextEditorView* txt = dynamic_cast<ot::TextEditorView*>(_view);
	ot::TableView* table = dynamic_cast<ot::TableView*>(_view);
	ot::PlotView* plot = dynamic_cast<ot::PlotView*>(_view);
	if (graphics)
	{
		ot::ContainerHelper::removeByValue(m_graphicsViews, graphics);
		this->lockManager()->uiElementDestroyed(graphics->getGraphicsView());
	}
	if (txt)
	{
		ot::ContainerHelper::removeByValue(m_textEditors, txt);
		this->lockManager()->uiElementDestroyed(txt->getTextEditor());
	}
	if (table)
	{
		ot::ContainerHelper::removeByValue(m_tables, table);
		this->lockManager()->uiViewDestroyed(table);
	}
	if (plot)
	{
		ot::ContainerHelper::removeByValue(m_plots, plot);
		this->lockManager()->uiViewDestroyed(plot);
	}

	if (m_lastFocusedCentralView == _view)
	{
		m_lastFocusedCentralView = nullptr;
	}

}

void AppBase::addVisualizingEntityInfoToView(ot::WidgetView* _view, const ot::UIDList& _visualizingEntities)
{
	if (_visualizingEntities.empty())
	{
		return;
	}

	_view->clearVisualizingItems();

	for (UID uid : _visualizingEntities)
	{
		std::string entityName = ViewerAPI::getEntityName(uid);

		auto treeItem = m_projectNavigation->getTree()->itemFromPath(QString::fromStdString(entityName), '/');
		if (treeItem)
		{
			_view->addVisualizingItem(treeItem->id());
		}
	}
}

void AppBase::runSelectionHandling(ot::SelectionOrigin _eventOrigin)
{
	OT_UI_VIEWSEL_DBG("Running selection handling { \"EventOrigin\": \"" << ot::toString(_eventOrigin) << "\" }");
	
	auto* tree = m_projectNavigation->getTree();
	ot::UIDList selectedItems = tree->selectedItems();
	OT_UI_PROJNAV_DBG("Selection handling running with items: " << selectedItems);

	ot::SelectionHandlingResult selectionResult = m_navigationManager.runSelectionHandling(_eventOrigin, m_projectNavigation->getTree()->selectedItems());

	if (selectionResult & ot::SelectionHandlingEvent::NewViewRequested)
	{
		OT_UI_VIEWSEL_DBG(">> Selection handling completed with new view requested");
	}
	else if ((selectionResult | ot::SelectionHandlingEvent::NoViewChangeRequestedMask) == ot::SelectionHandlingEvent::NoViewChangeRequestedMask)
	{
		OT_UI_VIEWSEL_DBG(">> Selection handling completed without view change");
	}
}

