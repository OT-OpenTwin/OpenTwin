#pragma once
#include <string>
#include <list>
#include <map>

struct DatasetInfoData 
{
	std::string m_seriesName;
	std::string m_quantityName;
	std::string m_quantityUnit;
	std::list<std::string> m_dependingParameter;
	std::map<std::string, std::string> m_dependingParameterUnits;
	std::string m_importedQuantityName;
	std::map<std::string, std::string> m_importedParameterNamesByLabel;
};
