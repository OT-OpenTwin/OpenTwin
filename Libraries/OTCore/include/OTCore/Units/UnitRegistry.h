// @otlicense

#pragma once
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4251)
#endif

#include <string>
#include <optional>
#include <map>
#include <vector>

#include "OTCore/Units/Descriptors.h"
#include "OTCore/CoreAPIExport.h"

namespace ot
{
    class OT_CORE_API_EXPORT UnitRegistry
    {
    public:
        void addUnit(UnitDescriptor&& _unitDescriptor);
        void addPrefix(PrefixDescriptor&& _prefixDescriptor);
        std::optional<UnitDescriptor> findUnit(const std::string& _symbol) const;
        std::optional<PrefixDescriptor> findPrefix(const std::string& _symbol) const;
        const std::vector<PrefixDescriptor>& getPrefixes() const { return m_prefixes; }
        void addAlias(const std::string& alias, const std::string& canonicalSym);
    private:
        std::map<std::string, UnitDescriptor> m_unitsBySymbol;
        std::vector<PrefixDescriptor> m_prefixes;
    };
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif
