// @otlicense
// File: EntityLazyIterator.cpp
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

#include "EntityLazyIterator.h"
#include "Application.h"
#include "OTModelEntities/EntityAPI.h"
inline EntityLazyIterator::EntityLazyIterator(const std::list<ot::EntityInformation>& _entityInfos, uint32_t _batchSize)
	:m_entityInfosForLoading(_entityInfos.begin(), _entityInfos.end()) , m_batchSize(_batchSize)
{}

inline bool EntityLazyIterator::loadBatch()
{
    std::size_t start = m_batchIndex * m_batchSize;
    if (start >= m_entityInfosForLoading.size())
    {
        return false;
    }

    std::size_t end = std::min(start + m_batchSize,m_entityInfosForLoading.size());
    std::list<ot::EntityInformation> batchEntities;
    for (std::size_t i = start; i < end; ++i)
    {
        batchEntities.push_back(m_entityInfosForLoading[i]);
    }
    
    Application::instance()->prefetchDocumentsFromStorage(batchEntities);
    for (ot::EntityInformation& batchEntityInfo : batchEntities)
    {
        m_buffer.push_back(ot::EntityAPI::readEntityFromEntityIDandVersion(batchEntityInfo));
    }

    return true;
}

void EntityLazyIterator::clearBuffer()
{
    for (EntityBase* bufferedEntity : m_buffer)
    {
        delete bufferedEntity;
        bufferedEntity = nullptr;
    }
    m_buffer.clear();
}
