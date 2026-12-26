#include "engine/script/script_registry.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::engine::script
{
    std::unique_ptr<Script> ScriptRegistry::create(std::string_view name) const
    {
        const auto it = m_factories.find(name);

        if(it == m_factories.end())
        {
            VLX_ERROR("Script \"{}\" is not registered", name);
            return nullptr;
        }

        return it->second();
    }

    bool ScriptRegistry::has(std::string_view name) const
    {
        return m_factories.contains(name);
    }

    std::vector<std::string> ScriptRegistry::getNames() const
    {
        std::vector<std::string> names;
        names.reserve(m_factories.size());

        for(const auto& [name, factory] : m_factories)
            names.push_back(name);

        return names;
    }

    void ScriptRegistry::addFactory(std::string name, Factory factory)
    {
        const auto [it, inserted] = m_factories.try_emplace(std::move(name), std::move(factory));

        if(!inserted)
            VLX_ERROR("Script \"{}\" is already registered", it->first);
    }

} //namespace vlx::engine::script