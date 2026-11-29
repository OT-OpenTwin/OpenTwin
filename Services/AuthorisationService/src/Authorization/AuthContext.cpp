// @otlicense

// Auth header
#include "Authorization/AuthContext.h"

AuthContext::AuthContext()
	: m_accessTokenManager()
	, m_ticketManager()
	, m_ssoBuffer()
	, m_userSessionManager()
{
}

bool AuthContext::initialize()
{
	bool success = true;

	success &= m_userSessionManager.initialize();

	return success;
}