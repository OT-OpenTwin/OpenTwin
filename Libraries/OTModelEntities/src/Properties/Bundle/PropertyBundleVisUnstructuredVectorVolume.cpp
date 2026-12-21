// @otlicense
// File: PropertyBundleVisUnstructuredVectorVolume.cpp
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

#include "OTModelEntities/Properties/Bundle/PropertyBundleVisUnstructuredVectorVolume.h"

#include "OTModelEntities/Properties/Items/EntityPropertiesEntityList.h"

#include <algorithm>

void PropertyBundleVisUnstructuredVectorVolume:: setProperties(EntityBase * _thisObject)
{
	EntityPropertiesSelection::createProperty(m_groupNameGeneral, m_properties.GetNameVisType(),
		{
			m_properties.GetValueContour3D(),
			m_properties.GetValueArrows3D(),
			m_properties.GetValueArrows2D(),
			m_properties.GetValueContour2D()
		}, m_properties.GetValueContour3D(), m_defaultCategory, _thisObject->getProperties());
	
	EntityPropertiesSelection::createProperty(m_groupNameContour, m_properties.GetNameVisComponent(),
		{
			m_properties.GetValueComponentX(),
			m_properties.GetValueComponentY(),
			m_properties.GetValueComponentZ(),
			m_properties.GetValueAbsolute()
		}, m_properties.GetValueAbsolute(), m_defaultCategory, _thisObject->getProperties());

	EntityPropertiesSelection::createProperty(m_groupNameArrows, m_properties.GetNameArrowType(),
		{
			m_properties.GetValueArrowTypeShaded(),
			m_properties.GetValueArrowTypeFlat(),
			m_properties.GetValueArrowTypeHedgehog(),
		}, m_properties.GetValueArrowTypeShaded(), m_defaultCategory, _thisObject->getProperties());

	EntityPropertiesDouble::createProperty(m_groupNameArrows, m_properties.GetNameArrowScale(), 1., m_defaultCategory, _thisObject->getProperties());

	EntityPropertiesBoolean::createProperty(m_groupNameGeneral, m_properties.GetNameShow2DMesh(), false, m_defaultCategory, _thisObject->getProperties());
	EntityPropertiesColor::createProperty(m_groupNameGeneral, m_properties.GetName2DMeshColor(), { 255, 255, 255 }, m_defaultCategory, _thisObject->getProperties());

	EntityPropertiesBoolean::createProperty(m_groupNameContour, m_properties.GetNameShow2DIsolines(), false, m_defaultCategory, _thisObject->getProperties());
	EntityPropertiesColor::createProperty(m_groupNameContour, m_properties.GetName2DIsolineColor(), { 0, 0, 0 }, m_defaultCategory, _thisObject->getProperties());

	EntityPropertiesInteger::createProperty(m_groupNameArrows, m_properties.GetNameMaxArrows(), 1000, m_defaultCategory, _thisObject->getProperties());
}

bool PropertyBundleVisUnstructuredVectorVolume::updatePropertyVisibility(EntityBase * _thisObject)
{
	EntityPropertiesSelection* visType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisType()));
	EntityPropertiesSelection* visComp = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisComponent()));
	EntityPropertiesSelection* arrowType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameArrowType()));
	EntityPropertiesDouble* arrowScale = dynamic_cast<EntityPropertiesDouble*>(_thisObject->getProperties().getProperty(m_properties.GetNameArrowScale()));
	EntityPropertiesBoolean* show2dMesh = dynamic_cast<EntityPropertiesBoolean*>(_thisObject->getProperties().getProperty(m_properties.GetNameShow2DMesh()));
	EntityPropertiesColor* color2dMesh = dynamic_cast<EntityPropertiesColor*>(_thisObject->getProperties().getProperty(m_properties.GetName2DMeshColor()));
	EntityPropertiesBoolean* show2dIsolines = dynamic_cast<EntityPropertiesBoolean*>(_thisObject->getProperties().getProperty(m_properties.GetNameShow2DIsolines()));
	EntityPropertiesColor* color2dIsolines = dynamic_cast<EntityPropertiesColor*>(_thisObject->getProperties().getProperty(m_properties.GetName2DIsolineColor()));
	EntityPropertiesInteger* maxArrows = dynamic_cast<EntityPropertiesInteger*>(_thisObject->getProperties().getProperty(m_properties.GetNameMaxArrows()));

	assert(visType != nullptr);
	assert(visComp != nullptr);
	assert(maxArrows != nullptr);

	const auto contour3DOption = m_properties.GetValueContour3D();
	const auto& options = visType->getOptions();
	const bool moveContour3D = (options.empty() || options.front().first != contour3DOption);
	if (moveContour3D)
	{
		auto updatedOptions = options;
		const auto isContour3D = [&contour3DOption](const auto& option) { return option.first == contour3DOption; };
		const auto contour = std::find_if(updatedOptions.begin(), updatedOptions.end(), isContour3D);
		const auto firstOption = contour == updatedOptions.end()
			? std::make_pair(contour3DOption, ot::PropertyBase::ValueHandlingType::Value) : *contour;
		std::erase_if(updatedOptions, isContour3D);

		visType->clearOptions();
		visType->addOption(firstOption);
		for (const auto& option : updatedOptions)
		{
			visType->addOption(option);
		}
	}

	PropertiesVisUnstructuredVector::VisualizationType type = m_properties.GetVisualizationType(visType->getValue());
	assert(type != PropertiesVisUnstructuredVector::VisualizationType::UNKNOWN);
	const bool contour3D = type == PropertiesVisUnstructuredVector::VisualizationType::Contour3D;

	bool contourPropertiesChanged = moveContour3D;
	auto& properties = _thisObject->getProperties();
	auto* body = dynamic_cast<EntityPropertiesEntityList*>(properties.getProperty(m_properties.GetNameContourBody(), m_groupNameContour));
	if (body == nullptr)
	{
		body = EntityPropertiesEntityList::createProperty(m_groupNameContour, m_properties.GetNameContourBody(),
			"Geometry", ot::invalidUID, "Geometry", ot::invalidUID, m_defaultCategory, properties);
		body->setIncludeRoot(true);
		body->setRecursive(true);
		body->setFilter("EntityGeometry");
		contourPropertiesChanged = true;
	}
	if (body->getVisible() != contour3D)
	{
		body->setVisible(contour3D);
		contourPropertiesChanged = true;
	}

	if (type == PropertiesVisUnstructuredVector::VisualizationType::Arrows3D)
	{
		bool changes = contourPropertiesChanged;
		if (visComp->getVisible())
		{
			visComp->setVisible(false);
			changes = true;
		}
		if (!maxArrows->getVisible())
		{
			maxArrows->setVisible(true);
			changes |= true;
		}
		if (!arrowType->getVisible())
		{
			arrowType->setVisible(true);
			changes |= true;
		}
		if (!arrowScale->getVisible())
		{
			arrowScale->setVisible(true);
			changes |= true;
		}
		if (show2dMesh->getVisible())
		{
			show2dMesh->setVisible(false);
			changes |= true;
		}
		if (color2dMesh->getVisible())
		{
			color2dMesh->setVisible(false);
			changes |= true;
		}
		if (show2dIsolines->getVisible())
		{
			show2dIsolines->setVisible(false);
			changes |= true;
		}
		if (color2dIsolines->getVisible())
		{
			color2dIsolines->setVisible(false);
			changes |= true;
		}
		return changes;
	}
	else if (type == PropertiesVisUnstructuredVector::VisualizationType::Arrows2D)
	{
		bool changes = contourPropertiesChanged;
		if (visComp->getVisible())
		{
			visComp->setVisible(false);
			changes = true;
		}
		if (!maxArrows->getVisible())
		{
			maxArrows->setVisible(true);
			changes |= true;
		}
		if (!arrowType->getVisible())
		{
			arrowType->setVisible(true);
			changes |= true;
		}
		if (!arrowScale->getVisible())
		{
			arrowScale->setVisible(true);
			changes |= true;
		}
		if (!show2dMesh->getVisible())
		{
			show2dMesh->setVisible(true);
			changes |= true;
		}
		if (!color2dMesh->getVisible())
		{
			color2dMesh->setVisible(true);
			changes |= true;
		}
		if (show2dIsolines->getVisible())
		{
			show2dIsolines->setVisible(false);
			changes |= true;
		}
		if (color2dIsolines->getVisible())
		{
			color2dIsolines->setVisible(false);
			changes |= true;
		}
		return changes;
	}
	else if(type == PropertiesVisUnstructuredVector::VisualizationType::Contour2D || contour3D)
	{
		bool changes = contourPropertiesChanged;
		if (!visComp->getVisible())
		{
			visComp->setVisible(true);
			changes = true;
		}
		if (maxArrows->getVisible())
		{
			maxArrows->setVisible(false);
			changes |= true;
		}
		if (arrowType->getVisible())
		{
			arrowType->setVisible(false);
			changes |= true;
		}
		if (arrowScale->getVisible())
		{
			arrowScale->setVisible(false);
			changes |= true;
		}
		if (show2dMesh->getVisible() == contour3D)
		{
			show2dMesh->setVisible(!contour3D);
			changes |= true;
		}
		if (color2dMesh->getVisible() == contour3D)
		{
			color2dMesh->setVisible(!contour3D);
			changes |= true;
		}
		if (!show2dIsolines->getVisible())
		{
			show2dIsolines->setVisible(true);
			changes |= true;
		}
		if (!color2dIsolines->getVisible())
		{
			color2dIsolines->setVisible(true);
			changes |= true;
		}
		return changes;
	}
	else
	{
		assert(0); // Unknown type
	}

	return false;
}

bool PropertyBundleVisUnstructuredVectorVolume::is2dType(EntityBase* _thisObject)
{
	EntityPropertiesSelection* visType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisType()));
	assert(visType != nullptr);

	PropertiesVisUnstructuredVector::VisualizationType type = m_properties.GetVisualizationType(visType->getValue());
	assert(type != PropertiesVisUnstructuredVector::VisualizationType::UNKNOWN);

	if (type == PropertiesVisUnstructuredVector::VisualizationType::Arrows3D ||
		type == PropertiesVisUnstructuredVector::VisualizationType::Contour3D)
	{
		return false;
	}
	else if (type == PropertiesVisUnstructuredVector::VisualizationType::Arrows2D)
	{
		return true;
	}
	else if (type == PropertiesVisUnstructuredVector::VisualizationType::Contour2D)
	{
		return true;
	}
	else
	{
		assert(0); // Unknown type
	}

	return false;
}

