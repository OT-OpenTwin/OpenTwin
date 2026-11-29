// @otlicense

#pragma once

// Auth header
#include "UserSession/UserSession.h"

// OpenTwin header
#include "OTCommunication/Token/UserSessionToken.h"

// std header
#include <mutex>
#include <thread>
#include <optional>
#include <unordered_map>

class UserSessionManager
{
	OT_DECL_NOCOPY(UserSessionManager)
	OT_DECL_NOMOVE(UserSessionManager)
public:
	UserSessionManager();

	struct UserSessionInfo
	{
		ot::UserSessionToken sessionToken;
		std::string sessionUserName;
		std::string sessionUserPWD;
	};

	bool initialize();

	UserSessionInfo createUserSession(const std::string& _loggedInUserName);

	bool isSessionValid(const ot::UserSessionToken& _token);

	void stopWorker(bool _joinWorker);

	bool refreshSession(const std::string& _username, const std::string& _sessionName);

	bool removeSession(const std::string& _sessionName);

private:
	bool m_initialized;
	std::mutex m_mutex;
	std::atomic_bool m_stopCleanupThread;
	std::unique_ptr<std::thread> m_cleanupThread;

	int64_t m_sessionValidityInSeconds = 3600; // Default session validity: 1 hour

	typedef std::unordered_map<std::string, std::list<std::string>> UserNameToSessionNamesMap;
	UserNameToSessionNamesMap m_userToSessions;

	typedef std::unordered_map<std::string, UserSession> SessionNameToSessionMap;
	SessionNameToSessionMap m_sessions;

	// ###########################################################################################################################################################################################################################################################################################################################

	// Private: Session management

	//! @brief Removes the session from the user sessions map.
	//! The session will remain existing in the sessions map if exists.
	void forgetUserSession(const std::string& _userName, const std::string& _sessionName);
	std::list<std::string>& findOrCreateSessionListForUser(const std::string& _userName);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Private: Worker

	void cleanupWorker();
	bool nextCleanupWorkerCycle() const;
};