// @otlicense
// File: EntityBlockConnection.cpp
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

// OpenTwin header
#include "OTGui/Painter/FillPainter2D.h"
#include "OTGui/Painter/StyleRefPainter2D.h"
#include "OTGui/Graphics/GraphicsPackage.h"
#include "OTCommunication/ActionTypes.h"
#include "OTBlockEntities/EntityBlockConnection.h"
#include "OTBlockEntities/BlockConfigurationHelper.h"

static EntityFactoryRegistrar<ot::EntityBlockConnection> registrar(ot::EntityBlockConnection::className());

ot::EntityBlockConnection::EntityBlockConnection(ot::UID ID, EntityBase* parent, EntityObserver* obs, ModelState* ms)
	:EntityBase(ID, parent, obs, ms), m_lineStyle(2., new ot::StyleRefPainter2D(ot::ColorStyleValueEntry::GraphicsItemBorder)),
	m_blockIDOrigin(ot::invalidUID), m_blockIDDestination(ot::invalidUID)
{
	ot::EntityTreeItem treeItem = getTreeItem();
	treeItem.setVisibleIcon("Default/connection");
	treeItem.setHiddenIcon("Default/connection");
	this->setDefaultTreeItem(treeItem);

	ot::VisualisationTypes visTypes = getVisualizationTypes();
	visTypes.addGraphicsConnectionVisualisation();
	setDefaultVisualizationTypes(visTypes);

	this->setDefaultIsCopyable(true);
}

ot::EntityBlockConnection::~EntityBlockConnection()
{

}

ot::GraphicsConnectionCfg ot::EntityBlockConnection::getConnectionCfg() const
{
	ot::GraphicsConnectionCfg cfg(m_blockIDOrigin, m_connectorNameOrigin, m_blockIDDestination, m_connectorNameDestination);
	ot::PenFCfg outlineCfg;

	const EntityPropertiesGuiPainter* painterProperty = dynamic_cast<const EntityPropertiesGuiPainter*>(this->getProperties().getProperty("Line Painter"));
	outlineCfg.setPainter(painterProperty->getValue()->createCopy());

	const EntityPropertiesDouble* lineWidthProperty = dynamic_cast<const EntityPropertiesDouble*>(this->getProperties().getProperty("Line Width"));
	outlineCfg.setWidth(lineWidthProperty->getValue());

	const EntityPropertiesSelection* lineStyleProperty = dynamic_cast<const EntityPropertiesSelection*>(this->getProperties().getProperty("Line Style"));
	outlineCfg.setStyle(ot::stringToLineStyle(lineStyleProperty->getValue()));

	cfg.setLineStyle(outlineCfg);

	const EntityPropertiesSelection* lineShapeProperty = dynamic_cast<const EntityPropertiesSelection*>(this->getProperties().getProperty("Line Shape"));
	cfg.setLineShape(ot::GraphicsConnectionCfg::stringToShape(lineShapeProperty->getValue()));

	cfg.setDestinationPos(m_destPos);
	cfg.setOriginPos(m_originPos);

	cfg.setUid(getEntityID());
	return cfg;
}

void ot::EntityBlockConnection::setConnectionCfg(const ot::GraphicsConnectionCfg& connectionCfg)
{
	EntityPropertiesGuiPainter* color = dynamic_cast<EntityPropertiesGuiPainter*>(this->getProperties().getProperty("Line Painter"));
	OTAssertNullptr(color);
	color->setValue(connectionCfg.getLineStyle().getPainter()->createCopy());

	EntityPropertiesDouble* lineWidth = dynamic_cast<EntityPropertiesDouble*>(this->getProperties().getProperty("Line Width"));
	OTAssertNullptr(lineWidth);
	lineWidth->setValue(connectionCfg.getLineStyle().getWidth());

	EntityPropertiesSelection* lineStyle = dynamic_cast<EntityPropertiesSelection*>(this->getProperties().getProperty("Line Style"));
	OTAssertNullptr(lineStyle);
	lineStyle->setValue(ot::toString(connectionCfg.getLineStyle().getStyle()));

	EntityPropertiesSelection* lineShape = dynamic_cast<EntityPropertiesSelection*>(this->getProperties().getProperty("Line Shape"));
	OTAssertNullptr(lineShape);
	lineShape->setValue(ot::GraphicsConnectionCfg::shapeToString(connectionCfg.getLineShape()));

	m_blockIDOrigin = connectionCfg.getOriginUid();
	m_blockIDDestination = connectionCfg.getDestinationUid();
	m_connectorNameDestination = connectionCfg.getDestinationConnectable();
	m_connectorNameOrigin = connectionCfg.getOriginConnectable();
	m_originPos = connectionCfg.getOriginPos();
	m_destPos = connectionCfg.getDestinationPos();

	setModified();
}

void ot::EntityBlockConnection::setGraphicsPickerKey(const std::string& _key)
{
	if (_key != m_pickerKey)
	{
		m_pickerKey = _key;
		setModified();
	}
}

void ot::EntityBlockConnection::setLineShape(ot::GraphicsConnectionCfg::ConnectionShape _shape)
{
	EntityPropertiesSelection* lineShape = dynamic_cast<EntityPropertiesSelection*>(this->getProperties().getProperty("Line Shape"));
	OTAssertNullptr(lineShape);
	lineShape->setValue(ot::GraphicsConnectionCfg::shapeToString(_shape));
}

ot::GraphicsConnectionCfg::ConnectionShape ot::EntityBlockConnection::getLineShape() const
{
	const EntityPropertiesSelection* lineShape = dynamic_cast<const EntityPropertiesSelection*>(this->getProperties().getProperty("Line Shape"));
	OTAssertNullptr(lineShape);
	return ot::GraphicsConnectionCfg::stringToShape(lineShape->getValue());
}

std::string ot::EntityBlockConnection::serialiseAsJSON()
{
	auto docConnection = EntityBase::serialiseAsMongoDocument();
	const std::string jsonDocConnection = bsoncxx::to_json(docConnection);
	ot::JsonDocument entireDoc;
	entireDoc.fromJson(jsonDocConnection);

	return entireDoc.toJson();
}

bool ot::EntityBlockConnection::deserialiseFromJSON(const ot::ConstJsonObject& _serialisation, const ot::CopyInformation& _copyInformation, std::map<ot::UID, EntityBase*>& _entityMap) noexcept
{
	try {
		const std::string serialisationString = ot::json::toJson(_serialisation);
		std::string_view serialisedEntityJSONView(serialisationString);
		auto serialisedEntityBSON = bsoncxx::from_json(serialisedEntityJSONView);
		auto serialisedEntityBSONView = serialisedEntityBSON.view();

		readSpecificDataFromDataBase(serialisedEntityBSONView, _entityMap);
		setEntityID(createEntityUID());

		_entityMap[getEntityID()] = this;
		return true;
	}
	catch (const std::exception& _e) {
		OT_LOG_E("Failed to deserialise " + getClassName() + " because: " + std::string(_e.what()));
		return false;
	}
}

void ot::EntityBlockConnection::createConnectionItem() const
{
	OTAssertNullptr(getObserver());
	if (m_hidden)
	{
		ot::JsonDocument reqDoc = createGraphicsHideRequest();
		getObserver()->sendMessageToViewer(reqDoc);
	}
	else
	{
		ot::JsonDocument reqDoc = createGraphicsShowRequest();
		getObserver()->sendMessageToViewer(reqDoc);
	}
}

void ot::EntityBlockConnection::createProperties()
{
	ot::Color* color = new ot::Color(ot::Black);
	EntityPropertiesGuiPainter::createProperty("Settings", "Line Painter", new ot::StyleRefPainter2D(ot::ColorStyleValueEntry::GraphicsItemBorder), "default", getProperties());
	EntityPropertiesDouble::createProperty("Settings", "Line Width", 2., "default", getProperties());
	EntityPropertiesSelection::createProperty("Settings", "Line Style", { ot::toString(ot::LineStyle::NoLine), ot::toString(ot::LineStyle::SolidLine), ot::toString(ot::LineStyle::DotLine), ot::toString(ot::LineStyle::DashLine), ot::toString(ot::LineStyle::DashDotLine), ot::toString(ot::LineStyle::DashDotDotLine) }, ot::toString(ot::LineStyle::SolidLine), "default", getProperties());
	EntityPropertiesSelection::createProperty("Settings", "Line Shape", {
		ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::DirectLine),
		ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::SmoothLine),
		ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::XYLine),
		ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::YXLine),
		ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::AutoXYLine)
		}, ot::GraphicsConnectionCfg::shapeToString(ot::GraphicsConnectionCfg::ConnectionShape::DirectLine), "default", getProperties());
}

bool ot::EntityBlockConnection::updateFromProperties()
{
	createConnectionItem();
	getProperties().forceResetUpdateForAllProperties();
	return true;
}

void ot::EntityBlockConnection::addVisualizationNodes(void)
{
	createNavigationTreeEntry();
	if (getObserver())
	{
		const auto& state = getObserver()->getModelServiceState();
		if (state.isRunning())
		{
			createConnectionItem();
		}
	}
}

void ot::EntityBlockConnection::createNavigationTreeEntry()
{
	OTAssertNullptr(getObserver());

	ot::JsonDocument doc;
	doc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_VIEW_AddContainerNode, doc.GetAllocator()), doc.GetAllocator());

	doc.AddMember(OT_ACTION_PARAM_TreeItem, ot::JsonObject(this->getTreeItem(), doc.GetAllocator()), doc.GetAllocator());
	doc.AddMember(OT_ACTION_PARAM_VisualizationTypes, ot::JsonObject(this->getVisualizationTypes(), doc.GetAllocator()), doc.GetAllocator());

	getObserver()->sendMessageToViewer(doc);
}

void ot::EntityBlockConnection::addStorageData(bsoncxx::builder::basic::document& storage)
{
	EntityBase::addStorageData(storage);

	// Store the ConnectionCfg


	storage.append(

		bsoncxx::builder::basic::kvp("GraphicPackageChildName", m_graphicsScenePackageChildName),
		bsoncxx::builder::basic::kvp("GraphicsPickerKey", m_pickerKey),

		bsoncxx::builder::basic::kvp("FromConnectable", m_connectorNameOrigin),
		bsoncxx::builder::basic::kvp("ToConnectable", m_connectorNameDestination),
		bsoncxx::builder::basic::kvp("FromUID", static_cast<int64_t>(m_blockIDOrigin)),
		bsoncxx::builder::basic::kvp("ToUID", static_cast<int64_t>(m_blockIDDestination)),
		bsoncxx::builder::basic::kvp("OriginPosX", m_originPos.getX()),
		bsoncxx::builder::basic::kvp("OriginPosY", m_originPos.getY()),
		bsoncxx::builder::basic::kvp("DestinationPosX", m_destPos.getX()),
		bsoncxx::builder::basic::kvp("DestinationPosY", m_destPos.getY()),
		bsoncxx::builder::basic::kvp("IsHidden", m_hidden)
	);
}

void ot::EntityBlockConnection::readSpecificDataFromDataBase(const bsoncxx::document::view& doc_view, std::map<ot::UID, EntityBase*>& entityMap)
{
	EntityBase::readSpecificDataFromDataBase(doc_view, entityMap);

	//Now we read the information about the ConnectionCfg
	m_graphicsScenePackageChildName = std::string(doc_view["GraphicPackageChildName"].get_string().value.data());

	m_connectorNameOrigin = std::string(doc_view["FromConnectable"].get_string().value.data());
	m_connectorNameDestination = std::string(doc_view["ToConnectable"].get_string().value.data());
	m_blockIDOrigin = static_cast<ot::UID>(doc_view["FromUID"].get_int64());
	m_blockIDDestination = static_cast<ot::UID>(doc_view["ToUID"].get_int64());

	double originX = 0.0;
	double originY = 0.0;
	double destX = 0.0;
	double destY = 0.0;

	auto itOriginPosX = doc_view.find("OriginPosX");
	if (itOriginPosX != doc_view.end())
	{
		originX = itOriginPosX->get_double();
	}

	auto itOriginPosY = doc_view.find("OriginPosY");
	if (itOriginPosY != doc_view.end())
	{
		originY = itOriginPosY->get_double();
	}

	auto itDestPosX = doc_view.find("DestinationPosX");
	if (itDestPosX != doc_view.end())
	{
		destX = itDestPosX->get_double();
	}

	auto itDestPosY = doc_view.find("DestinationPosY");
	if (itDestPosY != doc_view.end())
	{
		destY = itDestPosY->get_double();
	}

	m_originPos.setX(originX);
	m_originPos.setY(originY);
	m_destPos.setX(destX);
	m_destPos.setY(destY);

	auto docIt = doc_view.find("GraphicsPickerKey");
	if (docIt != doc_view.end())
	{
		m_pickerKey = docIt->get_string().value.data();
	}
	else
	{
		// Legacy support
		auto lst = getServicesForCallback(Callback::DataNotify);
		if (!lst.empty())
		{
			m_pickerKey = lst.front();
		}
		else
		{
			OT_LOG_W("Block connection entity has no GraphicsPickerKey and no callback service set { \"ID\": " + std::to_string(getEntityID()) + ", \"Name\": \"" + getName() + "\" }");
			m_pickerKey = OT_INFO_SERVICE_TYPE_MODEL;
		}
	}

	docIt = doc_view.find("IsHidden");
	if (docIt != doc_view.end())
	{
		m_hidden = docIt->get_bool();
	}
}

ot::JsonDocument ot::EntityBlockConnection::createGraphicsShowRequest() const
{
	ot::JsonDocument reqDoc;

	const std::string graphicsSceneName = ot::BlockConfigurationHelper::getGraphicSceneName(getName(), m_graphicsScenePackageChildName);

	ot::GraphicsConnectionPackage connectionPckg(graphicsSceneName);
	ot::GraphicsConnectionCfg connectionCfg = this->getConnectionCfg();

	connectionPckg.setPickerKey(m_pickerKey);
	connectionPckg.addConnection(connectionCfg);

	reqDoc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_GRAPHICSEDITOR_AddConnection, reqDoc.GetAllocator()), reqDoc.GetAllocator());

	ot::VisualisationCfg visualisationCfg;
	ot::JsonObject visualisationCfgJson;
	visualisationCfg.addToJsonObject(visualisationCfgJson, reqDoc.GetAllocator());
	reqDoc.AddMember(OT_ACTION_PARAM_VisualisationConfig, visualisationCfgJson, reqDoc.GetAllocator());

	ot::JsonObject pckgObj;
	connectionPckg.addToJsonObject(pckgObj, reqDoc.GetAllocator());
	reqDoc.AddMember(OT_ACTION_PARAM_GRAPHICSEDITOR_Package, pckgObj, reqDoc.GetAllocator());

	return reqDoc;
}

ot::JsonDocument ot::EntityBlockConnection::createGraphicsHideRequest() const
{
	ot::JsonDocument reqDoc;

	reqDoc.AddMember(OT_ACTION_MEMBER, ot::JsonString(OT_ACTION_CMD_UI_GRAPHICSEDITOR_RemoveConnection, reqDoc.GetAllocator()), reqDoc.GetAllocator());
	reqDoc.AddMember(OT_ACTION_PARAM_GRAPHICSEDITOR_ConnectionId, getEntityID(), reqDoc.GetAllocator());

	const std::string graphicsSceneName = ot::BlockConfigurationHelper::getGraphicSceneName(getName(), m_graphicsScenePackageChildName);
	reqDoc.AddMember(OT_ACTION_PARAM_GRAPHICSEDITOR_EditorName, ot::JsonString(graphicsSceneName, reqDoc.GetAllocator()), reqDoc.GetAllocator());
	
	return reqDoc;
}
