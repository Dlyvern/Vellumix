#include "property_list.hpp"

#include "icons.hpp"
#include "linear_color.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/color_picker.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/number_field.hpp"
#include "vellumix/ui/text_field.hpp"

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

    class PropertyList::TextField : public ui::TextField
    {
    public:
        TextField(std::function<std::string()> get, std::function<void(const std::string&)> set) : m_get(std::move(get)), m_set(std::move(set))
        {

        }

        void update()
        {
            if(!isEdited())
                show();
        }

    protected:
        void onFocusLost() override
        {
            ui::TextField::onFocusLost();
            finish();
        }

        bool onKeyPress(const ui::KeyEvent& event) override
        {
            using platform::Key;

            switch(event.key)
            {
                case Key::Enter:
                case Key::NumpadEnter:
                    finish();
                    return true;

                case Key::Escape:
                    show();
                    return true;

                default:
                    return ui::TextField::onKeyPress(event);
            }
        }

    private:
        bool isEdited() const
        {
            return getText() != m_shown;
        }

        void show()
        {
            setText(m_get());
            m_shown = getText();
        }

        void finish()
        {
            if(isEdited())
                m_set(std::string(getText()));

            show();
        }

        std::function<std::string()> m_get;
        std::function<void(const std::string&)> m_set;
        std::string m_shown;
    };

    PropertyRow::PropertyRow(std::string name, float nameWidth)
    {
        setLayout({ui::Direction::Row, k_nameGap});
        setSize({0.0f, k_rowHeight});

        m_name = &add<ui::Label>(std::move(name));
        m_name->setStyle(ui::TextStyle::Dim);
        m_name->setSize({nameWidth, 0.0f});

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

    PropertyRow& PropertyRow::shortenName()
    {
        m_name->setElide(ui::Elide::Middle);
        return *this;
    }

    PropertyRow& PropertyRow::canReset(std::string tooltip, std::function<bool()> isChanged, std::function<void()> reset)
    {
        auto& place = m_content->add<ui::Widget>();
        place.setLayout({ui::Direction::Row});
        place.setSize(math::Vec2(k_rowHeight));

        m_reset = &place.add<ui::Button>("");
        m_reset->setIcon(icons::drawReset);
        m_reset->setStretch(1.0f);
        m_reset->setTooltip(std::move(tooltip));
        m_reset->onClicked = std::move(reset);

        m_isChanged = std::move(isChanged);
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

        if(m_isChanged)
        {
            const bool isChanged = m_isChanged();
            m_name->setStyle(isChanged ? ui::TextStyle::Accent : ui::TextStyle::Dim);
            m_reset->setVisible(isChanged);
        }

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

    PropertyRow& PropertyList::addTextField(std::string name, std::string placeholder, std::function<std::string()> get, std::function<void(const std::string&)> set)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& field = row.getContent().add<TextField>(std::move(get), std::move(set));
        field.setPlaceholder(std::move(placeholder));
        field.setStretch(1.0f);
        row.onUpdate = [&field] { field.update(); };
        return row;
    }

    PropertyRow& PropertyList::addNumber(std::string name, NumberStyle style, std::function<float()> get, std::function<void(float)> set)
    {
        constexpr float k_growth = 0.01f;

        PropertyRow& row = addRow(std::move(name));
        ui::NumberField& field = addField(row.getContent(), style);
        field.onChanged = std::move(set);

        row.onUpdate = [&field, get = std::move(get), growing = style.growing, speed = style.speed, findLimits = std::move(style.findLimits)]
        {
            if(findLimits)
            {
                const NumberLimits limits = findLimits();
                field.setRange(limits.min, limits.max);
            }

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

    PropertyRow& PropertyList::addOverride(std::string name, const NumberStyle& style, Property<engine::Override<float>> value)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = [value](bool checked) { value().enabled = checked; };

        ui::NumberField& field = addField(row.getContent(), style);
        field.onChanged = [value](float number) { value().value = number; };

        row.onUpdate = [&box, &field, value = std::move(value)]
        {
            const engine::Override<float>& number = value();
            box.setChecked(number.enabled);
            field.setEnabled(number.enabled);
            field.setValue(number.value);
        };

        return row;
    }

    PropertyRow& PropertyList::addOverride(std::string name, Property<engine::Override<math::Vec3>> linear)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = [linear](bool checked) { linear().enabled = checked; };

        auto& picker = row.getContent().add<ui::ColorPicker>();
        picker.setStretch(1.0f);
        picker.onChanged = [linear](ui::Color color) { linear().value = toLinear(color); };

        row.onUpdate = [&box, &picker, linear = std::move(linear)]
        {
            const engine::Override<math::Vec3>& color = linear();
            box.setChecked(color.enabled);
            picker.setEnabled(color.enabled);
            picker.setColor(toSrgb(color.value));
        };

        return row;
    }

    template<typename V>
    PropertyRow& PropertyList::addAxes(std::string name, const NumberStyle& style, std::function<V()> get, std::function<void(V)> set)
    {
        PropertyRow& row = addRow(std::move(name));
        std::array<ui::NumberField*, V::length()> fields{};

        for(int axis = 0; axis < V::length(); ++axis)
        {
            fields[axis] = &addField(row.getContent(), style);
            fields[axis]->onChanged = [axis, get, set](float number)
            {
                V value = get();
                value[axis] = number;
                set(value);
            };
        }

        row.onUpdate = [fields, get = std::move(get)]
        {
            const V value = get();

            for(int axis = 0; axis < V::length(); ++axis)
                fields[axis]->setValue(value[axis]);
        };

        return row;
    }

    PropertyRow& PropertyList::addVector(std::string name, NumberStyle style, std::function<math::Vec3()> get, std::function<void(math::Vec3)> set, std::function<void()> reset)
    {
        const std::string tooltip = "Reset " + core::toLower(name);
        PropertyRow& row = addAxes(std::move(name), style, std::move(get), std::move(set));

        auto& button = row.getContent().add<ui::Button>("");
        button.setIcon(icons::drawReset);
        button.setSize({k_rowHeight, 0.0f});
        button.setTooltip(tooltip);
        button.onClicked = std::move(reset);
        return row;
    }

    PropertyRow& PropertyList::addVector(std::string name, NumberStyle style, std::function<math::Vec2()> get, std::function<void(math::Vec2)> set)
    {
        return addAxes(std::move(name), style, std::move(get), std::move(set));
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
        return addColor(std::move(name), [linear] { return linear(); }, [linear](math::Vec3 color) { linear() = color; });
    }

    PropertyRow& PropertyList::addColor(std::string name, std::function<math::Vec3()> getLinear, std::function<void(math::Vec3)> setLinear)
    {
        PropertyRow& row = addRow(std::move(name));
        auto& picker = row.getContent().add<ui::ColorPicker>();
        picker.setStretch(1.0f);
        picker.onChanged = [setLinear = std::move(setLinear)](ui::Color color) { setLinear(toLinear(color)); };

        row.onUpdate = [&picker, getLinear = std::move(getLinear)]
        {
            const ui::Color color = toSrgb(getLinear());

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
