// @otlicense
// File: StatusBarManager.cpp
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
#include "StatusBarManager.h"

// OpenTwin header
#include "OTCore/Logging/LogDispatcher.h"
#include "OTWidgets/Style/IconManager.h"
#include "OTWidgets/Widgets/Label.h"

#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qtoolbutton.h>

StatusBarManager::StatusBarManager(QMainWindow* _window)
{
	m_statusBar = new ot::DefaultStatusBar(_window);
	_window->setStatusBar(m_statusBar);

	m_abortButton = new QToolButton(m_statusBar);
	m_abortButton->setIcon(ot::IconManager::getIcon("Default/Cancel.png"));
	m_abortButton->setIconSize(QSize(18, 18));
	m_abortButton->setAutoRaise(true);
	m_abortButton->setToolTip("Abort operation");
	m_abortButton->hide();
	m_statusBar->addRightCornerWidget(m_abortButton);
	QObject::connect(m_abortButton, &QToolButton::clicked, m_statusBar, [this]() {
		// The operation can finish or be replaced while the dialog is open.
		const size_t generation = m_progressGeneration;
		if (QMessageBox::question(m_statusBar, "Abort Operation", "Do you really want to abort the current operation?",
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes || generation != m_progressGeneration)
		{
			return;
		}

		auto handler = m_abortHandler;
		if (handler && handler())
		{
			if (generation == m_progressGeneration)
			{
				setAbortHandler({});
			}
		}
		else
		{
			QMessageBox::warning(m_statusBar, "Abort Operation", "Could not send the abort request.");
		}
	});

	ot::Label* logIntensityL = new ot::Label("Log Intensity:", m_statusBar);
	m_logIntensity = new ot::Label(m_statusBar);

	m_statusBar->addRightCornerWidget(logIntensityL);
	m_statusBar->addRightCornerWidget(m_logIntensity);

	updateLogIntensityInfo();
}

StatusBarManager::~StatusBarManager()
{
}

void StatusBarManager::setAbortHandler(std::function<bool()> _handler)
{
	++m_progressGeneration;
	m_abortHandler = std::move(_handler);
	m_abortButton->setVisible(static_cast<bool>(m_abortHandler));
}

void StatusBarManager::updateLogIntensityInfo()
{
	ot::LogFlags flags = ot::LogDispatcher::instance().getLogFlags();

	std::string info = "Currently enabled log flags:";

	if (flags & ot::INFORMATION_LOG) info.append("\n - Info");
	if (flags & ot::DETAILED_LOG) info.append("\n - Detailed Info");
	if (flags & ot::WARNING_LOG) info.append("\n - Warning");
	if (flags & ot::ERROR_LOG) info.append("\n - Error");
	if (flags & ot::ALL_INCOMING_MESSAGE_LOG_FLAGS) info.append("\n - Inbound Messages");
	if (flags & ot::ALL_OUTGOING_MESSAGE_LOG_FLAGS) info.append("\n - Outbound Messages");
	if (flags & ot::TEST_LOG) info.append("\n - Testing");

	if (flags == ot::NO_LOG)
	{
		// NONE
		m_logIntensity->setPixmap(ot::IconManager::getPixmap("Status/NoLogging.png"));
		m_logIntensity->setToolTip("Logging is disabled.");
	}
	else if (flags & (~(ot::WARNING_LOG | ot::ERROR_LOG)))
	{
		// FULL
		m_logIntensity->setPixmap(ot::IconManager::getPixmap("Status/FullLogging.png"));
		m_logIntensity->setToolTip(QString::fromStdString(info));
	}
	else
	{
		// DEFAULT
		m_logIntensity->setPixmap(ot::IconManager::getPixmap("Status/BasicLogging.png"));
		m_logIntensity->setToolTip(QString::fromStdString(info));
	}
}