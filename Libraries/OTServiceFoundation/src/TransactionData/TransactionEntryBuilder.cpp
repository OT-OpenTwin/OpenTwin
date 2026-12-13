#include "OTServiceFoundation/TransactionData/TransactionEntryBuilder.h"

#include "OTServiceFoundation/TransactionData/TransactionEntry.h"

ot::TransactionEntryBuilder& ot::TransactionEntryBuilder::INSTANCE()
{
	thread_local TransactionEntryBuilder builder;
	return builder;
}

void ot::TransactionEntryBuilder::initiate(const std::string& _collectionName, const std::string& _userName)
{
	m_collectionName = _collectionName;
	m_userName = _userName;
	m_type = ot::TransactionType::UNKNOWN;
	m_description.clear();
	m_from.clear();
	m_to.clear();
}

void ot::TransactionEntryBuilder::addFromEntity(ot::EntityIdentifier _entityID)
{
	m_from.push_back(_entityID);
}

void ot::TransactionEntryBuilder::addToEntity(ot::EntityIdentifier _entityID)
{
	m_to.push_back(_entityID);
}

void ot::TransactionEntryBuilder::log()
{
	if (!m_from.empty() && !m_to.empty())
	{
		ot::TransactionEntry entry(m_userName, m_type, m_description, m_from, m_to);
		// MongoDB collection handles belong to the client of the calling thread.
		ot::TransactionCollectionAccess logger(m_collectionName);
		logger.log(entry);
	}
}
