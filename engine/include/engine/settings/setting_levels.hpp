#ifndef VLX_ENGINE_SETTING_LEVELS_HPP
#define VLX_ENGINE_SETTING_LEVELS_HPP

#include "engine/settings/setting.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace vlx::engine
{
    class SettingLevels
    {
    public:
        static constexpr std::array<std::string_view, 4> k_names{"low", "medium", "high", "ultra"};
        static constexpr std::string_view k_overall = "overall";

        static const SettingLevels& getDefault();

        void set(size_t level, std::string_view name, SettingValue value);
        void add(const SettingLevels& changes);

        const SettingValues& getValues(size_t level) const;
        const SettingValue* find(size_t level, std::string_view name) const;
        bool isCurrent(size_t level, const Settings& settings) const;

    private:
        std::array<SettingValues, k_names.size()> m_values;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SETTING_LEVELS_HPP
