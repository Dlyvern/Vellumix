#include "property_list.hpp"

#include "icons.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/color_picker.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/number_field.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_rowHeight = 28.0f;
        constexpr float k_rowGap = 6.0f;
        constexpr float k_nameGap = 8.0f;
        constexpr float k_fieldGap = 4.0f;

        uint8_t toSrgb(float linear)
        {
            const float value = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
            return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        }

        float toLinear(uint8_t srgb)
        {
            const float value = static_cast<float>(srgb) / 255.0f;
            return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        }

        std::vector<std::string> formatAll(const std::vector<float>& values, const std::string& suffix)
        {
            std::vector<std::string> texts;
            texts.reserve(values.size());

            for(const float value : values)
                texts.push_back(std::format("{:g}{}", value, suffix));

            return texts;
        }

        ui::NumberField& addField(ui::Widget& parent, const NumberStyle& style)
        {
            auto& field = parent.add<ui::NumberField>();
            field.setRange(style.min, style.max);
            field.setSpeed(style.speed);
            field.setDecimals(style.decimals);
            field.setSuffix(style.suffix);
            field.setStretch(1.0f);
            return field;
        }
    } //namespace

    PropertyRow::PropertyRow(std::string name, float nameWidth)
    {
        setLayout({ui::Direction::Row, k_nameGap});
        setSize({0.0f, k_rowHeight});

        auto& label = add<ui::Label>(std::move(name));
        label.setStyle(ui::TextStyle::Dim);
        label.setSize({nameWidth, 0.0f});

        m_content = &add<ui::Widget>();
        m_content->setLayout({ui::Direction::Row, k_fieldGap});
        m_content->setStretch(1.0f);
    }

    PropertyRow& PropertyRow::describe(std::string text)
    {
        setTooltip(std::move(text));
        return *this;
    }

    PropertyRow& PropertyRow::enableIf(std::function<bool()> condition)
    {
        m_isEnabled = std::move(condition);
        return *this;
    }

    PropertyRow& PropertyRow::showIf(std::function<bool()> condition)
    {
        m_isShown = std::move(condition);
        return *this;
    }

    void PropertyRow::update()
    {
        if(m_isShown)
            setVisible(m_isShown());

        if(!isVisible())
            return;

        if(m_isEnabled)
            m_content->setEnabled(m_isEnabled());

        if(onUpdate)
            onUpdate();
    }

    ui::Widget& PropertyRow::getContent()
    {
        return *m_content;
    }

    PropertyList::PropertyList(float nameWidth) : m_nameWidth(nameWidth)
    {
        setLayout({ui::Direction::Column, k_rowGap});
    }

    void PropertyList::update()
    {
        for(PropertyRow* row : m_rows)
            row->update();
    }

    PropertyRow& PropertyList::addRow(std::string name)
    {
        m_rows.push_back(&add<PropertyRow>(std::move(name), m_nameWidth));
        return *m_rows.back();
    }

    PropertyRow& PropertyList::addText(std::function<std::string()> text)
    {
        m_rows.push_back(&add<PropertyRow>("", 0.0f));

        PropertyRow& row = *m_rows.back();
        row.setLayout({ui::Direction::Row});

        auto& label = row.getContent().add<ui::Label>("");
        label.setStyle(ui::TextStyle::Dim);
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);

        row.onUpdate = [&label, text = std::move(text)] { label.setText(text()); };
        return row;
    }

    PropertyRow& PropertyList::addNumber(std::string name, NumberStyle style, std::function<float()> get, std::function<void(float)> set)
    {
        constexpr float k_growth = 0.01f;

        PropertyRow& row = addRow(std::move(name));
        ui::NumberField& field = addField(row.getContent(), style);
        field.onChanged = std::move(set);

        row.onUpdate = [&field, get = std::move(get), growing = style.growing, speed = style.speed]
        {
            field.setValue(get());

            if(growing)
                field.setSpeed(std::max(std::abs(field.getValue()) * k_growth, speed));
        };

        return row;
    }

    PropertyRow& PropertyList::addNumber(std::string name, NumberStyle style, Property<float> value)
    {
        return addNumber(std::move(name), std::move(style), [value] { return value(); }, [value](float number) { value() = number; });
    }

    PropertyRow& PropertyList::addVector(std::string name, NumberStyle style, std::function<math::Vec3()> get, std::function<void(math::Vec3)> set, std::function<void()> reset)
    {
        const std::string tooltip = "Reset " + core::toLower(name);

        PropertyRow& row = addRow(std::move(name));
        ui::Widget& content = row.getContent();
        std::array<ui::NumberField*, 3> fields{};

        for(int axis = 0; axis < 3; ++axis)
        {
            fields[axis] = &addField(content, style);
            fields[axis]->onChanged = [axis, get, set](float number)
            {
                math::Vec3 value = get();
                value[axis] = number;
                set(value);
            };
        }

        auto& button = content.add<ui::Button>("");
        button.setIcon(icons::drawReset);
        button.setSize({k_rowHeight, 0.0f});
        button.setTooltip(tooltip);
        button.onClicked = std::move(reset);

        row.onUpdate = [fields, get = std::move(get)]
        {
            const math::Vec3 value = get();

            for(int axis = 0; axis < 3; ++axis)
                fields[axis]->setValue(value[axis]);
        };

        return row;
    }

    PropertyRow& PropertyList::addCheckbox(std::string name, Property<bool> value)
    {
        return addCheckbox(std::move(name), [value] { return value(); }, [value](bool checked) { value() = checked; });
    }

    PropertyRow& PropertyList::addCheckbox(std::string name, std::function<bool()> get, std::function<void(bool)> set)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = std::move(set);
        row.onUpdate = [&box, get = std::move(get)] { box.setChecked(get()); };
        return row;
    }

    PropertyRow& PropertyList::addColor(std::string name, Property<math::Vec3> linear)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& picker = row.getContent().add<ui::ColorPicker>();
        picker.setStretch(1.0f);
        picker.onChanged = [linear](ui::Color color) { linear() = {toLinear(color.r), toLinear(color.g), toLinear(color.b)}; };

        row.onUpdate = [&picker, linear]
        {
            const math::Vec3& value = linear();
            const ui::Color color{toSrgb(value.x), toSrgb(value.y), toSrgb(value.z)};

            if(color != picker.getColor())
                picker.setColor(color);
        };

        return row;
    }

    PropertyRow& PropertyList::addChoice(std::string name, std::vector<float> choices, std::string suffix, std::function<float()> get, std::function<void(float)> set)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(formatAll(choices, suffix));
        box.setStretch(1.0f);

        const auto values = std::make_shared<std::vector<float>>(std::move(choices));
        box.onSelected = [values, set = std::move(set)](size_t index) { set((*values)[index]); };

        row.onUpdate = [&box, values, suffix = std::move(suffix), get = std::move(get)]
        {
            const float value = get();
            auto place = std::ranges::lower_bound(*values, value);

            if(place == values->end() || *place != value)
            {
                place = values->insert(place, value);
                box.setItems(formatAll(*values, suffix));
            }

            box.setSelected(static_cast<size_t>(place - values->begin()));
        };

        return row;
    }

    PropertyRow& PropertyList::addChoice(std::string name, std::vector<float> choices, std::string suffix, Property<float> value)
    {
        return addChoice(std::move(name), std::move(choices), std::move(suffix), [value] { return value(); }, [value](float number) { value() = number; });
    }

    PropertyRow& PropertyList::addChoice(std::string name, std::vector<float> choices, std::string suffix, Property<uint32_t> value)
    {
        const auto get = [value] { return static_cast<float>(value()); };
        const auto set = [value](float number) { value() = static_cast<uint32_t>(number); };
        return addChoice(std::move(name), std::move(choices), std::move(suffix), get, set);
    }

    PropertyRow& PropertyList::addOptions(std::string name, std::vector<std::string> options, std::function<size_t()> get, std::function<void(size_t)> set)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(std::move(options));
        box.setStretch(1.0f);
        box.onSelected = std::move(set);
        row.onUpdate = [&box, get = std::move(get)] { box.setSelected(get()); };
        return row;
    }
} //namespace vlx::editor
