#pragma once
#include "OTCore/Tuple/TupleInstance.h"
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
	ot::TupleInstance m_quantityTupleDescription;
};
