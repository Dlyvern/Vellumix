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

        std::unique_ptr<Script> create(std::string_view name) const;

        bool has(std::string_view name) const;
        std::vector<std::string> getNames() const;

    private:
        using Factory = std::function<std::unique_ptr<Script>()>;

        void addFactory(std::string name, Factory factory);

        std::map<std::string, Factory, std::less<>> m_factories;
    };

} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_REGISTRY_HPP