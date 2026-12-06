// @otlicense
// File: UserSessionManager.cpp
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

// Auth header
#include "ServiceBase.h"
#include "UserSession/UserSessionManager.h"
#include "MongoDB/MongoSessionFunctions.h"

// OpenTwin header
#include "OTSystem/RandomNumber/RandomNumberProvider.h"
#include "OTCore/String.h"
#include "OTCrypto/CryptoDefaults.h"

UserSessionManager::UserSessionManager()
	: m_initialized(false), m_stopCleanupThread(true)
{

}

bool UserSessionManager::initialize()
{
	if (m_initialized)
	{
		OT_LOG_E("User session manager is already initialized.");
		return false;
	}

	if (m_cleanupThread)
	{
		OT_LOG_E("Invalid user sesion manager state. Not initializd but cleanup thread already running");
		return false;
	}

	auto& adminClient = ServiceBase::instance().getAdminClient();

	// First remove all outdated sessions from the database
	MongoSessionFunctions::removeOldSessionsInDatabase(adminClient);

	// Load existing user sessions from the database


	m_initialized = true;

	// Run cleanup thread
	m_stopCleanupThread = false;
	m_cleanupThread.reset(new std::thread(&UserSessionManager::cleanupWorker, this));

	return true;
}

UserSessionManager::UserSessionInfo UserSessionManager::createUserSession(const std::string& _loggedInUsername)
{
	if (!m_initialized)
	{
		throw ot::Exception::NotInitialized("UserSessionManager is not initialized yet");
	}

	ServiceBase& serviceBase = ServiceBase::instance();

	// Generate user session token
	std::vector<uint8_t> randomBytes = ot::RandomNumberProvider::createRandomBytes(ot::CryptoDefaults::userSessionTokenLength());
	std::string sessionToken = ot::String::toHexString(randomBytes);
	randomBytes.clear();
		
	// Create a new session name for the user
	std::string sessionName = MongoSessionFunctions::createSession(_loggedInUsername, sessionToken, serviceBase.getAdminClient());
	
	// Generate a random user database password
	randomBytes = ot::RandomNumberProvider::createRandomBytes(ot::CryptoDefaults::userSessionPasswordLength());
	std::string sessionUserPWD = ot::String::toHexString(randomBytes);

	// Read existing user data
	User user = MongoUserFunctions::getUserDataThroughUsername(_loggedInUsername, serviceBase.getAdminClient());

	// Create temporary user in the database for this session
	auto newTmpUser = MongoUserFunctions::createTmpUser(sessionName, sessionUserPWD, user, serviceBase.getDatabaseURL(), serviceBase.getAdminClient());

	// Store session information
	UserSession newSession(sessionName, sessionToken, m_sessionValidityInSeconds);
	newSession.setLoggedInUserName(user.getName());
	newSession.setSessionUserName(newTmpUser.userName);
	newSession.setSessionUserPWD(newTmpUser.userPWD);
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_sessions.emplace(sessionName, std::move(newSession));
		findOrCreateSessionListForUser(user.getName()).push_back(sessionName);
	}

	ot::UserSessionToken sessionTokenObj(user.getName(), sessionName, sessionToken);

	UserSessionInfo result;
	result.sessionToken = std::move(sessionTokenObj);
	result.sessionUserName = newTmpUser.userName;
	result.sessionUserPWD = newTmpUser.userPWD;
	return result;
}

bool UserSessionManager::isSessionValid(const ot::UserSessionToken& _token)
{
	if (!m_initialized)
	{
		throw ot::Exception::NotInitialized("UserSessionManager is not initialized yet");
	}

	std::lock_guard<std::mutex> lock(m_mutex);

	auto sessionIt = m_sessions.find(_token.getSessionName());
	if (sessionIt == m_sessions.end())
	{
		return false;
	}

	auto& session = sessionIt->second;
	if (session.isExpired())
	{
		// Remove expired session
		forgetUserSession(session.getLoggedInUserName(), session.getName());
		m_sessions.erase(sessionIt);

		return false;
	}

	return session.getToken() == _token.getToken()
		&& session.getLoggedInUserName() == _token.getUserName()
		&& session.getName() == _token.getSessionName();
}

void UserSessionManager::stopWorker(bool _joinWorker)
{
	m_stopCleanupThread = true;
	if (_joinWorker && m_cleanupThread && m_cleanupThread->joinable())
	{
		m_cleanupThread->join();
	}
}

bool UserSessionManager::refreshSession(const std::string& _username, const std::string& _sessionName)
{
	if (!m_initialized)
	{
		throw ot::Exception::NotInitialized("UserSessionManager is not initialized yet");
	}

	std::lock_guard<std::mutex> lock(m_mutex);

	// Find session
	auto sessionIt = m_sessions.find(_sessionName);
	if (sessionIt == m_sessions.end())
	{
		return false;
	}

	auto& session = sessionIt->second;
	
	// Ensure session belongs to the user
	if (session.getLoggedInUserName() != _username)
	{
		return false;
	}

	// Update expiration time
	session.updateExpirationTime(m_sessionValidityInSeconds);

	// Update session in database
	MongoSessionFunctions::refreshSession(_sessionName, ServiceBase::instance().getAdminClient());

	return true;
}

bool UserSessionManager::removeSession(const std::string& _sessionName)
{
	if (!m_initialized)
	{
		throw ot::Exception::NotInitialized("UserSessionManager is not initialized yet");
	}

	std::lock_guard<std::mutex> lock(m_mutex);

	// Find session
	auto sessionIt = m_sessions.find(_sessionName);
	if (sessionIt == m_sessions.end())
	{
		return false;
	}

	const auto& session = sessionIt->second;

	// Remove session from memory
	forgetUserSession(session.getLoggedInUserName(), _sessionName);
	m_sessions.erase(sessionIt);

	// Remove session from database
	MongoSessionFunctions::removeSession(_sessionName, ServiceBase::instance().getAdminClient());

	return true;
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private: Session management

void UserSessionManager::forgetUserSession(const std::string& _userName, const std::string& _sessionName)
{
	auto userSessionIt = m_userToSessions.find(_userName);
	if (userSessionIt != m_userToSessions.end())
	{
		auto& sessionList = userSessionIt->second;
		sessionList.remove(_sessionName);
		if (sessionList.empty())
		{
			m_userToSessions.erase(userSessionIt);
		}
	}
}

std::list<std::string>& UserSessionManager::findOrCreateSessionListForUser(const std::string& _userName)
{
	auto userSessionIt = m_userToSessions.find(_userName);
	if (userSessionIt == m_userToSessions.end())
	{
		auto result = m_userToSessions.emplace(_userName, std::list<std::string>{});
		userSessionIt = result.first;
	}
	return userSessionIt->second;
}

// ###########################################################################################################################################################################################################################################################################################################################

// Private: Worker

void UserSessionManager::cleanupWorker()
{
	uint32_t errorCounter = 0;
	const uint32_t errorLimit = 50;
	
	while (nextCleanupWorkerCycle())
	{
		try
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			for (auto it = m_sessions.begin(); it != m_sessions.end(); )
			{
				if (it->second.isExpired())
				{
					std::string sessionName = it->second.getName();

					// Remove expired session from user sessions map
					forgetUserSession(it->second.getLoggedInUserName(), it->first);

					// Remove session from database
					MongoSessionFunctions::removeSession(sessionName, ServiceBase::instance().getAdminClient());

					// Remove the session from the database since we already know that the session is expired
					// The expiration time should still be used for the query

					it = m_sessions.erase(it);
				}
				else
				{
					// Move to the next session
					it++;
				}
			}

			errorCounter = 0;
		}
		catch (const std::exception& _e)
		{
			errorCounter++;
			OT_LOG_ES("[FATAL] Unhandled exception during user session cleanup (" << errorCounter << "/" << errorLimit << "): " << _e.what());
			if (errorCounter >= errorLimit)
			{
				OT_LOG_E("[FATAL] Maximum number of consecutive errors during session cleanup reaeched. Concidered fatal, exiting...");
				exit(ot::AppExitCode::ComponentError);
			}
		}
		catch (...)
		{
			OT_LOG_E("[FATAL] Unknown error during session cleanup. Exiting...");
			exit(ot::AppExitCode::UnknownError);
		}
	}
}

bool UserSessionManager::nextCleanupWorkerCycle() const
{
	constexpr std::chrono::milliseconds cleanupInterval(5 * 60 * 1000); // 5 minutes
	constexpr std::chrono::milliseconds sleepInterval(5 * 1000); // 5 seconds

	uint32_t sleepCount = static_cast<uint32_t>(cleanupInterval / sleepInterval);
	
	for (uint32_t i = 0; i < sleepCount; ++i)
	{
		if (!m_stopCleanupThread.load())
		{
			std::this_thread::sleep_for(sleepInterval);
		}
		else
		{
			return false;
		}
	}

	bool continueWorker = !m_stopCleanupThread.load();
	return continueWorker;
}
