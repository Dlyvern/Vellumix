#ifndef VLX_EDITOR_PROPERTY_LIST_HPP
#define VLX_EDITOR_PROPERTY_LIST_HPP

#include "engine/override.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace vlx::ui
{
    class Button;
    class Label;
} //namespace vlx::ui

namespace vlx::editor
{
    template<typename T>
    using Property = std::function<T&()>;

    template<typename T>
    Property<T> makeProperty(T& value)
    {
        return [&value]() -> T& { return value; };
    }

    struct NumberLimits
    {
        float min{0.0f};
        float max{0.0f};
    };

    struct NumberStyle
    {
        float min{std::numeric_limits<float>::lowest()};
        float max{std::numeric_limits<float>::max()};
        float speed{0.1f};
        int decimals{2};
        std::string suffix;
        bool growing{false};
        std::function<NumberLimits()> findLimits;
    };

    class PropertyRow : public ui::Widget
    {
    public:
        PropertyRow(std::string name, float nameWidth);

        PropertyRow& describe(std::string text);
        PropertyRow& enableIf(std::function<bool()> condition);
        PropertyRow& showIf(std::function<bool()> condition);
        PropertyRow& shortenName();
        PropertyRow& canReset(std::string tooltip, std::function<bool()> isChanged, std::function<void()> reset);

        void update();
        ui::Widget& getContent();

        std::function<void()> onUpdate;

    private:
        ui::Label* m_name{nullptr};
        ui::Widget* m_content{nullptr};
        ui::Button* m_reset{nullptr};
        std::function<bool()> m_isEnabled;
        std::function<bool()> m_isShown;
        std::function<bool()> m_isChanged;
    };

    class PropertyList : public ui::Widget
    {
    public:
        explicit PropertyList(float nameWidth);

        void update();

        PropertyRow& addRow(std::string name);
        PropertyRow& addText(std::function<std::string()> text);
        PropertyRow& addTextField(std::string name, std::string placeholder, std::function<std::string()> get, std::function<void(const std::string&)> set);

        PropertyRow& addNumber(std::string name, NumberStyle style, std::function<float()> get, std::function<void(float)> set);
        PropertyRow& addNumber(std::string name, NumberStyle style, Property<float> value);
        PropertyRow& addOverride(std::string name, const NumberStyle& style, Property<engine::Override<float>> value);
        PropertyRow& addOverride(std::string name, Property<engine::Override<math::Vec3>> linear);
        PropertyRow& addVector(std::string name, NumberStyle style, std::function<math::Vec3()> get, std::function<void(math::Vec3)> set, std::function<void()> reset);
        PropertyRow& addVector(std::string name, NumberStyle style, std::function<math::Vec2()> get, std::function<void(math::Vec2)> set);
        PropertyRow& addCheckbox(std::string name, Property<bool> value);
        PropertyRow& addCheckbox(std::string name, std::function<bool()> get, std::function<void(bool)> set);
        PropertyRow& addColor(std::string name, Property<math::Vec3> linear);
        PropertyRow& addColor(std::string name, std::function<math::Vec3()> getLinear, std::function<void(math::Vec3)> setLinear);

        PropertyRow& addChoice(std::string name, std::vector<float> choices, std::string suffix, std::function<float()> get, std::function<void(float)> set);
        PropertyRow& addChoice(std::string name, std::vector<float> choices, std::string suffix, Property<float> value);
        PropertyRow& addChoice(std::string name, std::vector<float> choices, std::string suffix, Property<uint32_t> value);
        PropertyRow& addOptions(std::string name, std::vector<std::string> options, std::function<size_t()> get, std::function<void(size_t)> set);

        template<typename E>
            requires std::is_enum_v<E>
        PropertyRow& addOptions(std::string name, std::vector<std::string> options, Property<E> value)
        {
            const auto get = [value] { return static_cast<size_t>(value()); };
            const auto set = [value](size_t index) { value() = static_cast<E>(index); };
            return addOptions(std::move(name), std::move(options), get, set);
        }

    private:
        class TextField;

        template<typename V>
        PropertyRow& addAxes(std::string name, const NumberStyle& style, std::function<V()> get, std::function<void(V)> set);

        float m_nameWidth{0.0f};
        std::vector<PropertyRow*> m_rows;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PROPERTY_LIST_HPP
