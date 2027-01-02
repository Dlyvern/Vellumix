#include "engine/script/script_registry.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::engine::script
{
    std::unique_ptr<Script> ScriptRegistry::create(std::string_view name) const
    {
        const auto it = m_entries.find(name);

        if(it == m_entries.end())
        {
            VLX_ERROR("Script \"{}\" is not registered", name);
            return nullptr;
        }

        return it->second.create();
    }

    bool ScriptRegistry::has(std::string_view name) const
    {
        return m_entries.contains(name);
    }

    std::vector<std::string> ScriptRegistry::getNames() const
    {
        std::vector<std::string> names;
        names.reserve(m_entries.size());

        for(const auto& [name, entry] : m_entries)
            names.push_back(name);

        return names;
    }

    void ScriptRegistry::addMaterial(std::string name, std::string file)
    {
        const auto [it, inserted] = m_materials.try_emplace(std::move(name), Material{std::move(file), m_owner});

        if(!inserted)
            VLX_ERROR("Material \"{}\" is already registered", it->first);
    }

    std::map<std::string, std::string> ScriptRegistry::getMaterials() const
    {
        std::map<std::string, std::string> materials;

        for(const auto& [name, material] : m_materials)
            materials.emplace(name, material.file);

        return materials;
    }

    void ScriptRegistry::addFactory(std::string name, Factory factory)
    {
        const auto [it, inserted] = m_entries.try_emplace(std::move(name), Entry{std::move(factory), m_owner});

        if(!inserted)
            VLX_ERROR("Script \"{}\" is already registered", it->first);
    }

    void ScriptRegistry::setOwner(const void* owner)
    {
        m_owner = owner;
    }

    void ScriptRegistry::removeOwner(const void* owner)
    {
        std::erase_if(m_entries, [owner](const auto& entry) { return entry.second.owner == owner; });
        std::erase_if(m_materials, [owner](const auto& material) { return material.second.owner == owner; });
    }

} //namespace vlx::engine::script