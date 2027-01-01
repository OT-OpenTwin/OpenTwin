// @otlicense
// File: PropertyBundleVisVtkVectorVolumeTime.cpp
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

#include "OTModelEntities/Properties/Bundle/PropertyBundleVisVtkVectorVolumeTime.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesEntityList.h"

#include <algorithm>
#include <iterator>

void PropertyBundleVisVtkVectorVolumeTime::setProperties(EntityBase * _thisObject)
{
	EntityPropertiesSelection::createProperty(m_groupNameGeneral, m_properties.GetNameVisType(),
		{
			m_properties.GetValueArrows3D(),
			m_properties.GetValueContour3D(),
			m_properties.GetValueArrows2D(),
			m_properties.GetValueContour2D()
		}, m_properties.GetValueArrows3D(), m_defaultCategory, _thisObject->getProperties());
	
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

	EntityPropertiesSelection::createProperty(m_groupNameTime, m_properties.GetNameTime(), {}, "", m_defaultCategory, _thisObject->getProperties());
}

bool PropertyBundleVisVtkVectorVolumeTime::updatePropertyVisibility(EntityBase * _thisObject)
{
	bool changes = false;

	EntityPropertiesSelection* visType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisType()));
	EntityPropertiesSelection* visComp = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisComponent()));
	EntityPropertiesSelection* arrowType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameArrowType()));
	EntityPropertiesDouble* arrowScale = dynamic_cast<EntityPropertiesDouble*>(_thisObject->getProperties().getProperty(m_properties.GetNameArrowScale()));
	EntityPropertiesBoolean* show2dMesh = dynamic_cast<EntityPropertiesBoolean*>(_thisObject->getProperties().getProperty(m_properties.GetNameShow2DMesh()));
	EntityPropertiesColor* color2dMesh = dynamic_cast<EntityPropertiesColor*>(_thisObject->getProperties().getProperty(m_properties.GetName2DMeshColor()));
	EntityPropertiesBoolean* show2dIsolines = dynamic_cast<EntityPropertiesBoolean*>(_thisObject->getProperties().getProperty(m_properties.GetNameShow2DIsolines()));
	EntityPropertiesColor* color2dIsolines = dynamic_cast<EntityPropertiesColor*>(_thisObject->getProperties().getProperty(m_properties.GetName2DIsolineColor()));
	EntityPropertiesInteger* maxArrows = dynamic_cast<EntityPropertiesInteger*>(_thisObject->getProperties().getProperty(m_properties.GetNameMaxArrows()));
	EntityPropertiesSelection* time = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameTime()));

	assert(visType != nullptr);
	assert(visComp != nullptr);
	assert(maxArrows != nullptr);

	const auto arrows3D = m_properties.GetValueArrows3D();
	const auto contour3DOption = m_properties.GetValueContour3D();
	auto options = visType->getOptions();
	const auto isContour3D = [&contour3DOption](const auto& option) { return option.first == contour3DOption; };
	const auto contour = std::find_if(options.begin(), options.end(), isContour3D);
	const auto option = contour == options.end()
		? std::make_pair(contour3DOption, ot::PropertyBase::ValueHandlingType::Value) : *contour;
	std::erase_if(options, isContour3D);
	const auto arrows = std::find_if(options.begin(), options.end(),
		[&arrows3D](const auto& entry) { return entry.first == arrows3D; });
	options.insert(arrows == options.end() ? arrows : std::next(arrows), option);
	if (options != visType->getOptions())
	{
		visType->clearOptions();
		for (const auto& entry : options)
		{
			visType->addOption(entry);
		}
		changes = true;
	}

	PropertiesVisCartesianVector::VisualizationType type = m_properties.GetVisualizationType(visType->getValue());
	assert(type != PropertiesVisCartesianVector::VisualizationType::UNKNOWN);

	const bool contour3D = type == PropertiesVisCartesianVector::VisualizationType::Contour3D;
	auto& properties = _thisObject->getProperties();
	auto* smoothing = dynamic_cast<EntityPropertiesSelection*>(properties.getProperty(m_properties.GetNameSmoothing(), m_groupNameContour));
	if (smoothing == nullptr)
	{
		smoothing = EntityPropertiesSelection::createProperty(m_groupNameContour, m_properties.GetNameSmoothing(),
			{ m_properties.GetValueSmoothingOff(), m_properties.GetValueSmoothingLow(),
			  m_properties.GetValueSmoothingMedium(), m_properties.GetValueSmoothingHigh() },
			m_properties.GetValueSmoothingLow(), m_defaultCategory, properties);
		changes = true;
	}
	const bool showSmoothing = contour3D;
	if (smoothing->getVisible() != showSmoothing)
	{
		smoothing->setVisible(showSmoothing);
		changes = true;
	}

	auto* body = dynamic_cast<EntityPropertiesEntityList*>(properties.getProperty(m_properties.GetNameContourBody(), m_groupNameContour));
	if (body == nullptr)
	{
		body = EntityPropertiesEntityList::createProperty(m_groupNameContour, m_properties.GetNameContourBody(),
			"Geometry", ot::invalidUID, "Geometry", ot::invalidUID, m_defaultCategory, properties);
		body->setIncludeRoot(true);
		body->setRecursive(true);
		body->setFilter("EntityGeometry");
		changes = true;
	}
	if (body->getVisible() != contour3D)
	{
		body->setVisible(contour3D);
		changes = true;
	}

	if (type == PropertiesVisCartesianVector::VisualizationType::Arrows3D)
	{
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
	}
	else if (type == PropertiesVisCartesianVector::VisualizationType::Arrows2D)
	{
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
	}
	else if(type == PropertiesVisCartesianVector::VisualizationType::Contour2D || contour3D)
	{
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
	}
	else
	{
		assert(0); // Unknown type
	}

	return changes;
}

bool PropertyBundleVisVtkVectorVolumeTime::is2dType(EntityBase* _thisObject)
{
	EntityPropertiesSelection* visType = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameVisType()));
	assert(visType != nullptr);

	PropertiesVisCartesianVector::VisualizationType type = m_properties.GetVisualizationType(visType->getValue());
	assert(type != PropertiesVisCartesianVector::VisualizationType::UNKNOWN);

	if (type == PropertiesVisCartesianVector::VisualizationType::Arrows3D ||
		type == PropertiesVisCartesianVector::VisualizationType::Contour3D)
	{
		return false;
	}
	else if (type == PropertiesVisCartesianVector::VisualizationType::Arrows2D)
	{
		return true;
	}
	else if (type == PropertiesVisCartesianVector::VisualizationType::Contour2D)
	{
		return true;
	}
	else
	{
		assert(0); // Unknown type
	}

	return false;
}

void PropertyBundleVisVtkVectorVolumeTime::setTimeList(EntityBase* _thisObject, const std::list<double>& timeList)
{
	EntityPropertiesSelection* time = dynamic_cast<EntityPropertiesSelection*>(_thisObject->getProperties().getProperty(m_properties.GetNameTime()));

	if (timeList.empty())
	{
		time->clearOptions();
		time->setValue("");
		return;
	}

	std::list<std::string> options;
	for (auto time : timeList)
	{
		std::ostringstream oss;
		oss << std::scientific << std::setprecision(6) << time;

		options.push_back(oss.str());
	}

	time->resetOptions(options);
	time->setValue(options.front());
}

