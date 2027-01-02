#ifndef VLX_ENGINE_SCRIPT_SCRIPT_REGISTRY_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_REGISTRY_HPP

#include "script.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace vlx::engine
{
    class GameLibraries;
} //namespace vlx::engine

namespace vlx::engine::script
{
    class ScriptRegistry
    {
    public:
        template<typename T>
        void add(std::string name)
        {
            static_assert(std::is_base_of_v<Script, T>, "T must inherit from Script");
            addFactory(std::move(name), []() -> std::unique_ptr<Script> { return std::make_unique<T>(); });
        }

        void addMaterial(std::string name, std::string file);

        std::unique_ptr<Script> create(std::string_view name) const;

        bool has(std::string_view name) const;
        std::vector<std::string> getNames() const;
        std::map<std::string, std::string> getMaterials() const;

    private:
        friend class engine::GameLibraries;

        using Factory = std::function<std::unique_ptr<Script>()>;

        struct Entry
        {
            Factory create;
            const void* owner{nullptr};
        };

        struct Material
        {
            std::string file;
            const void* owner{nullptr};
        };

        void addFactory(std::string name, Factory factory);
        void setOwner(const void* owner);
        void removeOwner(const void* owner);

        std::map<std::string, Entry, std::less<>> m_entries;
        std::map<std::string, Material> m_materials;
        const void* m_owner{nullptr};
    };

} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_REGISTRY_HPP