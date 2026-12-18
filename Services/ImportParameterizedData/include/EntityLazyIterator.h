// @otlicense
// File: EntityLazyIterator.h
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
#include "OTModelAPI/ModelServiceAPI.h"
class EntityLazyIterator
{
public:
    EntityLazyIterator(const std::list<ot::EntityInformation>& _entityInfos, uint32_t _batchSize);
	
    struct Iterator {
        using iterator_category = std::input_iterator_tag;
        using value_type = EntityBase;
        using difference_type = std::ptrdiff_t;
        using pointer = const EntityBase*;
        using reference = const EntityBase&;

        EntityLazyIterator* m_owner;
        std::size_t m_localIndex;   // position within current batch
        bool        m_done;

        Iterator(EntityLazyIterator* _owner, bool _done)
            : m_owner(_owner), m_localIndex(0), m_done(_done)
        {
        }

        const EntityBase& operator*() const {
            return *m_owner->m_buffer[m_localIndex];
        }

        Iterator& operator++() {
            ++m_localIndex;

            // Crossed batch border -> refill
            if (m_localIndex >= m_owner->m_buffer.size()) 
            {
                ++m_owner->m_batchIndex;
                m_owner->clearBuffer();
                bool hasMore = m_owner->loadBatch();
                m_localIndex = 0;

                if (!hasMore || m_owner->m_buffer.empty()) 
                {
                    m_done = true;
                }
            }
            return *this;
        }

        bool operator!=(const Iterator& other) const 
        {
            return m_done != other.m_done;
        }
    };

    Iterator begin() 
    {
        m_batchIndex = 0;
        clearBuffer();
        m_buffer.reserve(m_batchSize);

        bool hasData = loadBatch();
        if (!hasData || m_buffer.empty()) 
        {
            return Iterator(this, true);   // empty source
        }
        return Iterator(this, false);
    }

    Iterator end() 
    {
        return Iterator(this, true);
    }

private:
	uint32_t m_batchSize;
	const std::vector<ot::EntityInformation> m_entityInfosForLoading;
	std::vector<EntityBase*> m_buffer;
    std::size_t m_batchIndex = 0;

    bool loadBatch();
    void clearBuffer();
};
