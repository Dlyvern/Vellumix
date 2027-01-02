#include "vellumix/ui/node_view.hpp"

#include "icons.hpp"
#include "number_text.hpp"
#include "rename_field.hpp"
#include "shorten.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/color_picker.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_titleHeight = 28.0f;
        constexpr float k_rowHeight = 24.0f;
        constexpr float k_bottomPadding = 6.0f;
        constexpr float k_sidePadding = 14.0f;
        constexpr float k_textGap = 24.0f;
        constexpr float k_minWidth = 130.0f;
        constexpr math::Vec2 k_colorSize(44.0f, 14.0f);

        constexpr float k_pictureSize = NodePicture::k_size;
        constexpr float k_picturePadding = 6.0f;
        constexpr float k_arrowWidth = 26.0f;
        constexpr float k_dragDistance = 4.0f;

        constexpr float k_pinRadius = 5.0f;
        constexpr float k_pinRing = 2.0f;
        constexpr float k_openPinWidth = 1.5f;
        constexpr float k_pinReach = 12.0f;
        constexpr float k_minPinReach = 7.0f;
        constexpr float k_wireWidth = 2.0f;
        constexpr float k_minWireBend = 24.0f;
        constexpr float k_maxWireBend = 120.0f;

        constexpr float k_gridStep = 24.0f;
        constexpr float k_minGridStep = 14.0f;
        constexpr uint8_t k_gridAlpha = 70;
        constexpr uint8_t k_disabledAlpha = 110;

        constexpr float k_minZoom = 0.3f;
        constexpr float k_failedBorder = 2.0f;

        constexpr float k_numberPadding = 6.0f;
        constexpr float k_numberHeight = 18.0f;
        constexpr float k_minFieldWidth = 64.0f;
        constexpr float k_minRenameWidth = 120.0f;
        constexpr float k_fieldMargin = 3.0f;

        float measureText(const Font* font, const std::string& text)
        {
            return !font || text.empty() ? 0.0f : std::ceil(font->measure(text).x);
        }

        bool isInside(math::Vec2 point, math::Vec2 corner, math::Vec2 size)
        {
            const math::Vec2 local = point - corner;
            return local.x >= 0.0f && local.y >= 0.0f && local.x < size.x && local.y < size.y;
        }
    } //namespace

    class NodeView::Swatch : public ColorPicker
    {
    public:
        Swatch()
        {
            setIgnoresMouse(true);
        }

    protected:
        void onDraw(Canvas& canvas) override {}

        bool acceptsTabFocus() const override
        {
            return false;
        }

        void onFocusGained() override
        {
            getParent()->requestFocus();
        }
    };

    std::string NodeNumber::getText() const
    {
        return prefix + writeNumber(value, decimals);
    }

    NodePin::NodePin(const NodeBox& box, std::string name, size_t row, bool output) : m_box(box), m_name(std::move(name)), m_row(row), m_output(output)
    {

    }

    void NodePin::setValue(std::string value)
    {
        if(!m_number && value == m_value)
            return;

        m_value = std::move(value);
        m_number.reset();
        m_box.m_view.requestRedraw();
    }

    void NodePin::setNumber(const NodeNumber& number)
    {
        if(m_number == number)
            return;

        m_value = number.getText();
        m_number = number;
        m_box.m_view.requestRedraw();
    }

    void NodePin::setEnabled(bool enabled)
    {
        if(enabled == m_enabled)
            return;

        m_enabled = enabled;
        m_box.m_view.requestRedraw();
    }

    void NodePin::setColor(std::optional<Color> color)
    {
        if(color == m_color)
            return;

        m_color = color;
        m_box.m_view.requestRedraw();
    }

    const std::string& NodePin::getName() const
    {
        return m_name;
    }

    const std::string& NodePin::getValue() const
    {
        return m_value;
    }

    const std::optional<NodeNumber>& NodePin::getNumber() const
    {
        return m_number;
    }

    bool NodePin::isEnabled() const
    {
        return m_enabled;
    }

    NodeBox::NodeBox(NodeView& view, std::string title) : m_view(view), m_title(std::move(title))
    {

    }

    NodePin& NodeBox::addInput(std::string name)
    {
        m_inputs.push_back(std::make_unique<NodePin>(*this, std::move(name), m_inputs.size(), false));
        m_view.requestRedraw();
        return *m_inputs.back();
    }

    NodePin& NodeBox::addOutput(std::string name)
    {
        m_outputs.push_back(std::make_unique<NodePin>(*this, std::move(name), m_outputs.size(), true));
        m_view.requestRedraw();
        return *m_outputs.back();
    }

    void NodeBox::setTitle(std::string title)
    {
        if(title == m_title)
            return;

        m_title = std::move(title);
        m_view.requestRedraw();
    }

    void NodeBox::setPosition(math::Vec2 position)
    {
        if(position == m_position)
            return;

        m_position = position;
        m_view.requestRedraw();
    }

    void NodeBox::setWidth(float width)
    {
        if(width == m_width)
            return;

        m_width = width;
        m_view.requestRedraw();
    }

    void NodeBox::setColor(std::optional<Color> color)
    {
        if(color == m_color)
            return;

        m_color = color;
        m_view.requestRedraw();
    }

    void NodeBox::setPicture(std::optional<NodePicture> picture)
    {
        if(picture == m_picture)
            return;

        if(m_picture && !m_picture->tooltip.empty() && m_view.getTooltip() == m_picture->tooltip)
            m_view.setTooltip(picture ? picture->tooltip : std::string());

        m_picture = std::move(picture);
        m_view.requestRedraw();
    }

    void NodeBox::setPictureShown(bool shown)
    {
        if(shown == m_pictureShown)
            return;

        m_pictureShown = shown;
        m_view.requestRedraw();
    }

    void NodeBox::setFailed(bool failed)
    {
        if(failed == m_failed)
            return;

        m_failed = failed;
        m_view.requestRedraw();
    }

    const std::string& NodeBox::getTitle() const
    {
        return m_title;
    }

    math::Vec2 NodeBox::getPosition() const
    {
        return m_position;
    }

    std::optional<Color> NodeBox::getColor() const
    {
        return m_color;
    }

    const std::optional<NodePicture>& NodeBox::getPicture() const
    {
        return m_picture;
    }

    bool NodeBox::isPictureShown() const
    {
        return m_picture && m_pictureShown;
    }

    bool NodeBox::isFailed() const
    {
        return m_failed;
    }

    float NodeView::getBoxHeight(size_t rows)
    {
        return k_titleHeight + k_rowHeight * static_cast<float>(rows) + k_bottomPadding;
    }

    NodeBox& NodeView::addBox(std::string title)
    {
        m_boxes.push_back(std::make_unique<NodeBox>(*this, std::move(title)));
        requestRedraw();
        return *m_boxes.back();
    }

    void NodeView::removeBox(const NodeBox& box)
    {
        std::erase_if(m_wires, [&box](const Wire& wire) { return &wire.output->m_box == &box || &wire.input->m_box == &box; });

        if(m_selected == &box)
            m_selected = nullptr;

        if(m_draggedBox == &box)
        {
            m_draggedBox = nullptr;
            m_click.reset();
        }

        if(m_coloredBox == &box)
        {
            m_coloredBox = nullptr;
            m_swatch->setVisible(false);
        }

        const auto isOnBox = [&box](const NodePin* pin) { return pin && &pin->m_box == &box; };

        if(m_pull && (isOnBox(m_pull->from) || isOnBox(m_pull->oldInput) || isOnBox(m_pull->target)))
            m_pull.reset();

        if(m_numberDrag && isOnBox(m_numberDrag->pin))
            m_numberDrag.reset();

        if(isOnBox(m_hoveredNumber))
            clearHover();

        if(isOnBox(m_typedPin) || m_renamedBox == &box)
            finishTyping(false);

        std::erase_if(m_boxes, [&box](const auto& other) { return other.get() == &box; });
        requestRedraw();
    }

    void NodeView::connect(const NodePin& output, const NodePin& input)
    {
        disconnect(input);
        m_wires.push_back({&output, &input});
    }

    void NodeView::disconnect(const NodePin& input)
    {
        std::erase_if(m_wires, [&input](const Wire& wire) { return wire.input == &input; });
        requestRedraw();
    }

    void NodeView::clearWires()
    {
        m_wires.clear();
        requestRedraw();
    }

    void NodeView::setWiresEditable(bool editable)
    {
        m_wiresEditable = editable;
        m_pull.reset();
        requestRedraw();
    }

    void NodeView::setSelected(const NodeBox* box)
    {
        if(box == m_selected)
            return;

        m_selected = box;
        requestRedraw();
    }

    void NodeView::startRename(const NodeBox& box)
    {
        if(&box == m_renamedBox || !isRenamable(box))
            return;

        finishTyping(true);
        m_renamedBox = &box;
        openField(box.m_title);
    }

    void NodeView::showAll()
    {
        constexpr float k_margin = 16.0f;

        if(m_boxes.empty())
            return;

        math::Vec2 min = m_boxes.front()->m_position;
        math::Vec2 max = min;

        for(const auto& box : m_boxes)
        {
            min = glm::min(min, box->m_position);
            max = glm::max(max, box->m_position + getBoxSize(*box));
        }

        const math::Vec2 space = (getSize() - k_margin * 2.0f) / (max - min);
        m_zoom = std::clamp(std::min(space.x, space.y), k_minZoom, 1.0f);
        setScroll((min + max) * -0.5f * m_zoom);
        m_fittedSize = getSize();
    }

    void NodeView::scrollTo(const NodeBox& box)
    {
        constexpr float k_margin = 16.0f;

        const math::Vec2 min = getCorner(box) - k_margin;
        const math::Vec2 max = min + getShownSize(box) + k_margin * 2.0f;

        math::Vec2 move = glm::min(getSize() - max, math::Vec2(0.0f));
        move += glm::max(-(min + move), math::Vec2(0.0f));

        setScroll(m_scroll + move);
    }

    const NodeBox* NodeView::getSelected() const
    {
        return m_selected;
    }

    const NodeBox* NodeView::getDragged() const
    {
        return m_draggedBox;
    }

    float NodeView::getZoom() const
    {
        return m_zoom;
    }

    math::Vec2 NodeView::getBoxSize(const NodeBox& box) const
    {
        const Font* font = getFont();
        const size_t rows = getRowCount(box);
        const float pictureHeight = box.isPictureShown() ? k_pictureSize + k_picturePadding * 2.0f : 0.0f;
        const float contentHeight = std::max(k_rowHeight * static_cast<float>(rows) + k_bottomPadding, pictureHeight);
        math::Vec2 size(std::max(k_minWidth, box.m_width), k_titleHeight + contentHeight);

        if(!font || box.m_width > 0.0f)
            return size;

        size.x = std::max(size.x, measureText(font, box.m_title) + k_sidePadding * 2.0f + (box.m_picture ? k_arrowWidth : 0.0f));

        for(size_t row = 0; row < rows; ++row)
        {
            float width = k_sidePadding * 2.0f - k_textGap + (box.isPictureShown() ? k_pictureSize + k_textGap : 0.0f);

            for(const bool output : {false, true})
            {
                const NodePin* pin = findPinInRow(box, row, output);

                if(!pin)
                    continue;

                for(const std::string& text : {pin->m_name, getShownValue(*pin)})
                    width += text.empty() ? 0.0f : measureText(font, text) + k_textGap;
            }

            if(row == 0 && box.m_color)
                width += k_colorSize.x + k_textGap;

            size.x = std::max(size.x, width);
        }

        return size;
    }

    math::Vec2 NodeView::toPlace(math::Vec2 point) const
    {
        return (point - getOrigin()) / m_zoom;
    }

    bool NodeView::isJoined(const NodePin& pin) const
    {
        return std::ranges::any_of(m_wires, [&pin](const Wire& wire) { return wire.output == &pin || wire.input == &pin; });
    }

    void NodeView::onLayout()
    {
        Widget::onLayout();

        if(m_fittedSize && *m_fittedSize != getSize())
            showAll();

        placeFields();
    }

    void NodeView::onDraw(Canvas& canvas)
    {
        canvas.pushClip({}, getSize());
        canvas.drawRect({}, getSize(), getTheme().background);
        drawGrid(canvas);

        for(const Wire& wire : m_wires)
        {
            if(!m_pull || wire.input != m_pull->oldInput)
                drawWire(canvas, getPinCenter(*wire.output), getPinCenter(*wire.input), wire.output->m_color.value_or(getTheme().textDim));
        }

        for(const auto& box : m_boxes)
            drawBox(canvas, *box);

        if(m_pull)
            drawPulledWire(canvas);

        if(m_pull && !m_pull->problem.empty())
            drawProblem(canvas);

        if(m_dropPosition)
            drawDropTarget(canvas, findBox(*m_dropPosition));

        drawZoom(canvas);
        canvas.popClip();
    }

    bool NodeView::onScroll(math::Vec2 position, float delta)
    {
        constexpr float k_step = 1.15f;
        constexpr float k_almostFull = 0.99f;

        if(m_draggedBox || m_numberDrag || m_pull || m_pan)
            return true;

        const math::Vec2 place = toPlace(position);
        const float zoom = std::max(m_zoom * std::pow(k_step, delta), k_minZoom);

        m_zoom = zoom > k_almostFull ? 1.0f : zoom;
        setScroll(m_scroll + position - toView(place));
        return true;
    }

    void NodeView::onMousePress(math::Vec2 position)
    {
        if(const NodePin* pin = m_wiresEditable ? findPin(position) : nullptr)
        {
            startPull(*pin, position);
            return;
        }

        NodeBox* box = findBox(position);

        if(box && isOnArrow(*box, position))
        {
            box->setPictureShown(!box->m_pictureShown);
            updateHover(position);
            return;
        }

        if(NodePin* pin = findNumber(position))
        {
            m_numberDrag = NumberDrag{pin, *pin->m_number, position.x, pin->m_number->value};
        }
        else if(box)
        {
            m_draggedBox = box;
            m_dragStart = box->m_position;
            m_grab = toPlace(position) - box->m_position;
            m_click = position;
        }

        select(box);
    }

    void NodeView::onMouseMove(math::Vec2 position)
    {
        updateHover(position);

        if(m_pull)
        {
            movePull(position);
            return;
        }

        if(m_numberDrag)
        {
            dragNumber(position.x);
            return;
        }

        if(!m_draggedBox || (m_click && glm::distance(position, *m_click) < k_dragDistance))
            return;

        m_click.reset();
        m_fittedSize.reset();
        m_draggedBox->setPosition(glm::round(toPlace(position) - m_grab));
    }

    void NodeView::onMouseRelease(bool inside)
    {
        if(m_pull)
        {
            finishPull(inside);
            return;
        }

        if(const std::optional<NumberDrag> drag = std::exchange(m_numberDrag, std::nullopt))
        {
            requestRedraw();

            if(!inside)
                clearHover();
            else if(!drag->moving)
                startTyping(*drag->pin);

            return;
        }

        NodeBox* box = std::exchange(m_draggedBox, nullptr);
        const std::optional<math::Vec2> click = std::exchange(m_click, std::nullopt);

        if(!box)
            return;

        if(box->m_position != m_dragStart && onBoxMoved)
            onBoxMoved(*box);
        else if(click && inside && isOnColor(*box, *click))
            openColor(*box);
        else if(click && inside && isOnPicture(*box, *click) && onPictureClicked)
            onPictureClicked(*box, getPictureCorner(*box) + math::Vec2(0.0f, k_pictureSize + k_picturePadding) * m_zoom);
    }

    void NodeView::onDoubleClick(math::Vec2 position)
    {
        if(!m_draggedBox || !isOnTitle(*m_draggedBox, position) || !isRenamable(*m_draggedBox))
            return;

        m_click.reset();
        startRename(*std::exchange(m_draggedBox, nullptr));
    }

    void NodeView::onMouseLeave()
    {
        if(m_numberDrag)
            return;

        clearHover();
        requestRedraw();
    }

    bool NodeView::onRightClick(math::Vec2 position)
    {
        NodeBox* box = findBox(position);
        requestFocus();
        select(box);

        if(!onMenuRequested)
            return false;

        onMenuRequested(box, position);
        return true;
    }

    bool NodeView::onMiddlePress(math::Vec2 position)
    {
        m_pan = position - m_scroll;
        return true;
    }

    void NodeView::onMiddleMove(math::Vec2 position)
    {
        if(m_pan)
            setScroll(position - *m_pan);
    }

    void NodeView::onMiddleRelease()
    {
        m_pan.reset();
    }

    bool NodeView::onDragOver(const DragData& data, math::Vec2 position)
    {
        const bool accepts = canDrop && canDrop(data, findBox(position));
        m_dropPosition = accepts ? std::optional(position) : std::nullopt;
        return accepts;
    }

    void NodeView::onDragLeave()
    {
        m_dropPosition.reset();
        requestRedraw();
    }

    void NodeView::onDrop(const DragData& data, math::Vec2 position)
    {
        requestFocus();

        if(onDropped)
            onDropped(data, findBox(position), position);
    }

    bool NodeView::acceptsFocus() const
    {
        return true;
    }

    bool NodeView::acceptsTabFocus() const
    {
        return false;
    }

    void NodeView::startPull(const NodePin& pin, math::Vec2 mouse)
    {
        const auto wire = std::ranges::find(m_wires, &pin, &Wire::input);
        m_pull = wire == m_wires.end() ? Pull{&pin} : Pull{wire->output, &pin};
        movePull(mouse);
    }

    void NodeView::movePull(math::Vec2 mouse)
    {
        const NodePin* from = m_pull->from;
        const NodePin* target = findPullTarget(mouse);

        m_pull->mouse = mouse;
        requestRedraw();

        if(target == m_pull->target)
            return;

        const bool isNew = target && target != m_pull->oldInput;
        m_pull->target = target;
        m_pull->problem = isNew && findProblem ? findProblem(from->m_output ? *from : *target, from->m_output ? *target : *from) : std::string();
    }

    void NodeView::finishPull(bool inside)
    {
        const Pull pull = *std::exchange(m_pull, std::nullopt);
        const NodePin* target = inside ? pull.target : nullptr;
        requestRedraw();

        if(target == pull.oldInput || (target && !pull.problem.empty()))
            return;

        if(pull.oldInput)
            disconnect(*pull.oldInput);

        WireMove move{pull.from, pull.oldInput, target};

        if(!pull.from->m_output)
            move = {target, nullptr, pull.from};

        if(target)
            connect(*move.output, *move.newInput);

        if(onWireMoved)
            onWireMoved(move);
    }

    const NodePin* NodeView::findPin(math::Vec2 point) const
    {
        for(auto box = m_boxes.rbegin(); box != m_boxes.rend(); ++box)
        {
            const NodePin* nearest = nullptr;
            float reach = std::max(k_pinReach * m_zoom, k_minPinReach);

            for(const auto* pins : {&(*box)->m_inputs, &(*box)->m_outputs})
            {
                for(const auto& pin : *pins)
                {
                    const float distance = glm::distance(point, getPinCenter(*pin));

                    if(!pin->m_enabled || distance >= reach)
                        continue;

                    nearest = pin.get();
                    reach = distance;
                }
            }

            if(nearest || isInside(point, getCorner(**box), getShownSize(**box)))
                return nearest;
        }

        return nullptr;
    }

    const NodePin* NodeView::findPullTarget(math::Vec2 mouse) const
    {
        const NodePin& from = *m_pull->from;
        const NodePin* pin = findPin(mouse);
        return pin && pin->m_output != from.m_output && &pin->m_box != &from.m_box ? pin : nullptr;
    }

    void NodeView::dragNumber(float mouse)
    {
        NumberDrag& drag = *m_numberDrag;

        if(!drag.moving)
        {
            if(std::abs(mouse - drag.mouse) < k_dragDistance)
                return;

            drag.moving = true;
            drag.mouse = mouse;
            return;
        }

        NodeNumber number = drag.pin->m_number.value_or(drag.number);
        drag.value = std::clamp(drag.value + (mouse - drag.mouse) * number.speed, number.min, number.max);
        drag.mouse = mouse;

        const float value = roundTo(drag.value, number.decimals);

        if(value == number.value)
            return;

        number.value = value;
        drag.number = number;
        changeNumber(*drag.pin, number);
    }

    void NodeView::changeNumber(NodePin& pin, const NodeNumber& number)
    {
        pin.setNumber(number);

        if(onNumberChanged)
            onNumberChanged(pin, number.value);
    }

    void NodeView::startTyping(NodePin& pin)
    {
        if(!pin.m_number)
            return;

        m_typedPin = &pin;
        openField(std::format("{}", pin.m_number->value));
    }

    void NodeView::openField(const std::string& text)
    {
        if(!m_field)
        {
            m_field = &add<RenameField>();
            m_field->onFinished = [this](bool keep) { finishTyping(keep); };
        }

        m_field->start(text);
        placeFields();
    }

    void NodeView::finishTyping(bool keep)
    {
        NodePin* pin = std::exchange(m_typedPin, nullptr);
        const NodeBox* box = std::exchange(m_renamedBox, nullptr);

        if(!pin && !box)
            return;

        const std::string typed = m_field->getText();
        const std::optional<std::string> changed = m_field->finish();

        if(m_field->isFocused())
            requestFocus();

        if(!keep)
            return;

        if(pin && changed)
            finishNumber(*pin, *changed);
        else if(box && typed != box->m_title)
            onRenamed(*box, typed);
    }

    void NodeView::finishNumber(NodePin& pin, const std::string& text)
    {
        const std::optional<float> value = readNumber(text);

        if(!value || !pin.m_number)
            return;

        NodeNumber number = *pin.m_number;
        number.value = std::clamp(*value, number.min, number.max);

        if(number != pin.m_number)
            changeNumber(pin, number);
    }

    void NodeView::openColor(NodeBox& box)
    {
        if(!m_swatch)
        {
            m_swatch = &add<Swatch>();
            m_swatch->onChanged = [this](Color color)
            {
                if(!m_coloredBox)
                    return;

                m_coloredBox->setColor(color);

                if(onColorChanged)
                    onColorChanged(*m_coloredBox, color);
            };
        }

        m_coloredBox = &box;
        m_swatch->setColor(*box.m_color);
        m_swatch->setVisible(true);
        placeFields();
        m_swatch->open();
    }

    void NodeView::placeFields()
    {
        if(m_coloredBox && m_coloredBox->m_color)
        {
            const Area area = getColorArea(*m_coloredBox);
            place(*m_swatch, area.corner, area.size);
        }

        if(!m_typedPin && !m_renamedBox)
            return;

        const Font* font = getFont();
        const Area area = m_typedPin ? getValueArea(*m_typedPin) : getTitleArea(*m_renamedBox);
        const float minWidth = m_typedPin ? k_minFieldWidth : k_minRenameWidth;
        const math::Vec2 size(std::max(area.size.x, minWidth), std::ceil(font ? font->getLineHeight() : 0.0f) + k_fieldMargin * 2.0f);
        const math::Vec2 last = glm::max(getSize() - size, math::Vec2(0.0f));
        place(*m_field, glm::round(glm::clamp(area.corner + (area.size - size) * 0.5f, math::Vec2(0.0f), last)), size);
    }

    void NodeView::select(NodeBox* box)
    {
        const bool changed = box != m_selected;
        m_selected = box;

        const auto selected = std::ranges::find_if(m_boxes, [box](const auto& other) { return other.get() == box; });

        if(selected != m_boxes.end())
            std::rotate(selected, selected + 1, m_boxes.end());

        requestRedraw();

        if(changed && onSelected)
            onSelected(box);
    }

    void NodeView::setScroll(math::Vec2 scroll)
    {
        m_scroll = glm::round(scroll);
        m_fittedSize.reset();
        placeFields();
        requestRedraw();
    }

    void NodeView::updateHover(math::Vec2 mouse)
    {
        if(m_numberDrag)
            return;

        const NodeBox* box = m_draggedBox || m_pull ? nullptr : findBox(mouse);
        const NodePin* number = box ? findNumber(mouse) : nullptr;

        if(number != m_hoveredNumber)
            requestRedraw();

        clearHover();
        m_hoveredNumber = number;

        if(!box)
            return;

        if(number)
        {
            setTooltip("Drag sideways to change it, click to type");
            setCursor(platform::CursorShape::ResizeHorizontal);
        }
        else if(isOnColor(*box, mouse))
        {
            setTooltip("Click to choose another color");
            setCursor(platform::CursorShape::Hand);
        }
        else if(isOnArrow(*box, mouse))
        {
            setTooltip(box->m_pictureShown ? "Hide the picture" : "Show the picture");
        }
        else if(isOnPicture(*box, mouse))
        {
            setTooltip(box->m_picture->tooltip);
        }
        else if(isOnTitle(*box, mouse) && isRenamable(*box))
        {
            setTooltip("Double-click to give it a name");
        }
    }

    void NodeView::clearHover()
    {
        setTooltip({});
        setCursor(platform::CursorShape::Arrow);
        m_hoveredNumber = nullptr;
    }

    math::Vec2 NodeView::toView(math::Vec2 place) const
    {
        return getOrigin() + place * m_zoom;
    }

    math::Vec2 NodeView::getOrigin() const
    {
        return glm::round(getSize() * 0.5f) + m_scroll;
    }

    math::Vec2 NodeView::getCorner(const NodeBox& box) const
    {
        return glm::round(toView(box.m_position));
    }

    math::Vec2 NodeView::getShownSize(const NodeBox& box) const
    {
        return glm::round(getBoxSize(box) * m_zoom);
    }

    size_t NodeView::getRow(const NodePin& pin)
    {
        constexpr size_t k_pictureRows = 3;
        static_assert(k_rowHeight * static_cast<float>(k_pictureRows) >= k_pictureSize + k_picturePadding * 2.0f, "Inputs must start below the picture");

        return pin.m_row + (pin.m_box.isPictureShown() && !pin.m_output ? k_pictureRows : 0);
    }

    size_t NodeView::getRowCount(const NodeBox& box)
    {
        return box.m_inputs.empty() ? box.m_outputs.size() : std::max(box.m_outputs.size(), getRow(*box.m_inputs.back()) + 1);
    }

    const NodePin* NodeView::findPinInRow(const NodeBox& box, size_t row, bool output)
    {
        for(const auto& pin : output ? box.m_outputs : box.m_inputs)
        {
            if(getRow(*pin) == row)
                return pin.get();
        }

        return nullptr;
    }

    math::Vec2 NodeView::getPinCenter(const NodePin& pin) const
    {
        const float x = pin.m_output ? getShownSize(pin.m_box).x : 0.0f;
        const float y = k_titleHeight + k_rowHeight * (static_cast<float>(getRow(pin)) + 0.5f);
        return getCorner(pin.m_box) + math::Vec2(x, y * m_zoom);
    }

    NodeView::Area NodeView::getTitleArea(const NodeBox& box) const
    {
        const float left = k_sidePadding - RenameField::k_padding;
        const float right = box.m_picture ? k_arrowWidth : left;
        return {getCorner(box) + math::Vec2(left * m_zoom, 0.0f), math::Vec2(getBoxSize(box).x - left - right, k_titleHeight) * m_zoom};
    }

    math::Vec2 NodeView::getPictureCorner(const NodeBox& box) const
    {
        return getCorner(box) + math::Vec2(k_sidePadding, k_titleHeight + k_picturePadding) * m_zoom;
    }

    NodeView::Area NodeView::getColorArea(const NodeBox& box) const
    {
        const math::Vec2 corner(k_sidePadding, k_titleHeight + (k_rowHeight - k_colorSize.y) * 0.5f);
        return {getCorner(box) + corner * m_zoom, k_colorSize * m_zoom};
    }

    NodeView::Area NodeView::getValueArea(const NodePin& pin) const
    {
        const Font* font = getFont();
        const NodePin* otherPin = findPinInRow(pin.m_box, getRow(pin), !pin.m_output);
        const float other = otherPin ? measureText(font, otherPin->m_name) + k_textGap : 0.0f;

        const float width = measureText(font, getShownValue(pin));
        const float distance = getBoxSize(pin.m_box).x - k_sidePadding - other;
        const math::Vec2 corner((pin.m_output ? -distance : distance - width) - k_numberPadding, -k_numberHeight * 0.5f);

        return {getPinCenter(pin) + corner * m_zoom, math::Vec2(width + k_numberPadding * 2.0f, k_numberHeight) * m_zoom};
    }

    std::string NodeView::getShownValue(const NodePin& pin) const
    {
        return m_numberDrag && m_numberDrag->pin == &pin ? m_numberDrag->number.getText() : pin.m_value;
    }

    NodeBox* NodeView::findBox(math::Vec2 point) const
    {
        for(auto box = m_boxes.rbegin(); box != m_boxes.rend(); ++box)
        {
            if(isInside(point, getCorner(**box), getShownSize(**box)))
                return box->get();
        }

        return nullptr;
    }

    NodePin* NodeView::findNumber(math::Vec2 point) const
    {
        const NodeBox* box = m_wiresEditable && findPin(point) ? nullptr : findBox(point);

        if(!box)
            return nullptr;

        for(const auto* pins : {&box->m_inputs, &box->m_outputs})
        {
            for(const auto& pin : *pins)
            {
                const Area area = getValueArea(*pin);

                if(pin->m_number && isInside(point, area.corner, area.size))
                    return pin.get();
            }
        }

        return nullptr;
    }

    bool NodeView::isOnColor(const NodeBox& box, math::Vec2 point) const
    {
        const Area area = getColorArea(box);
        return onColorChanged && box.m_color && isInside(point, area.corner, area.size);
    }

    bool NodeView::isRenamable(const NodeBox& box) const
    {
        return onRenamed && (!canRename || canRename(box));
    }

    bool NodeView::isOnTitle(const NodeBox& box, math::Vec2 point) const
    {
        return isInside(point, getCorner(box), {getShownSize(box).x, k_titleHeight * m_zoom});
    }

    bool NodeView::isOnArrow(const NodeBox& box, math::Vec2 point) const
    {
        const math::Vec2 size = math::Vec2(k_arrowWidth, k_titleHeight) * m_zoom;
        const math::Vec2 corner = getCorner(box) + math::Vec2(getShownSize(box).x - size.x, 0.0f);
        return box.m_picture && isInside(point, corner, size);
    }

    bool NodeView::isOnPicture(const NodeBox& box, math::Vec2 point) const
    {
        return box.isPictureShown() && isInside(point, getPictureCorner(box), math::Vec2(k_pictureSize * m_zoom));
    }

    void NodeView::drawGrid(Canvas& canvas) const
    {
        float step = k_gridStep * m_zoom;

        while(step < k_minGridStep)
            step *= 2.0f;

        const math::Vec2 size = getSize();
        const math::Vec2 origin = getOrigin();
        const math::Vec2 start = origin - glm::floor(origin / step) * step;

        Color color = getTheme().border;
        color.a = k_gridAlpha;

        for(float x = start.x; x < size.x; x += step)
            canvas.drawRect({std::round(x), 0.0f}, {1.0f, size.y}, color);

        for(float y = start.y; y < size.y; y += step)
            canvas.drawRect({0.0f, std::round(y)}, {size.x, 1.0f}, color);
    }

    void NodeView::drawWire(Canvas& canvas, math::Vec2 from, math::Vec2 to, Color color) const
    {
        const math::Vec2 bend(std::clamp(glm::distance(from, to) * 0.5f, k_minWireBend * m_zoom, k_maxWireBend * m_zoom), 0.0f);
        canvas.drawCurve(from, from + bend, to - bend, to, color, std::max(k_wireWidth * m_zoom, 1.0f));
    }

    void NodeView::drawPulledWire(Canvas& canvas) const
    {
        const math::Vec2 start = getPinCenter(*m_pull->from);
        const math::Vec2 end = m_pull->target ? getPinCenter(*m_pull->target) : m_pull->mouse;
        const bool forward = m_pull->from->m_output;
        const Color color = m_pull->problem.empty() ? m_pull->from->m_color.value_or(getTheme().accent) : getTheme().danger;

        drawWire(canvas, forward ? start : end, forward ? end : start, color);
    }

    void NodeView::drawProblem(Canvas& canvas) const
    {
        constexpr math::Vec2 k_padding(8.0f, 4.0f);
        constexpr math::Vec2 k_besideMouse(16.0f, 18.0f);
        constexpr float k_margin = 8.0f;

        const Font* font = getFont();

        if(!font)
            return;

        const Theme& theme = getTheme();
        const math::Vec2 size = glm::ceil(font->measure(m_pull->problem)) + k_padding * 2.0f;
        const math::Vec2 corner = glm::max(glm::min(m_pull->mouse + k_besideMouse, getSize() - size - k_margin), math::Vec2(k_margin));

        canvas.drawRect(glm::round(corner), size, theme.popup, theme.fieldRadius);
        canvas.drawBorder(glm::round(corner), size, theme.danger, 1.0f, theme.fieldRadius);
        canvas.drawText(*font, glm::round(corner) + k_padding, m_pull->problem, theme.text);
    }

    void NodeView::drawBox(Canvas& canvas, const NodeBox& box) const
    {
        const Theme& theme = getTheme();
        const math::Vec2 position = getCorner(box);
        const math::Vec2 size = getShownSize(box);
        const float titleHeight = std::round(k_titleHeight * m_zoom);
        const float radius = std::round(theme.radius * m_zoom);

        canvas.drawRect(position, size, theme.popup, radius);
        canvas.drawRect(position, {size.x, titleHeight + radius}, theme.frameHovered, radius);
        canvas.drawRect(position + math::Vec2(0.0f, titleHeight), {size.x, radius}, theme.popup);
        canvas.drawBorder(position, size, &box == m_selected ? theme.accent : theme.popupBorder, 1.0f, radius);

        if(box.m_failed)
            canvas.drawBorder(position - k_failedBorder, size + k_failedBorder * 2.0f, theme.danger, k_failedBorder, radius + k_failedBorder);

        if(const Font* font = getFont())
        {
            const float right = box.m_picture ? k_arrowWidth : k_sidePadding;
            const std::string title = shorten(*font, box.m_title, getBoxSize(box).x - k_sidePadding - right, Elide::Start);
            canvas.drawText(*font, position + math::Vec2(k_sidePadding, (k_titleHeight - font->getLineHeight()) * 0.5f) * m_zoom, title, theme.text, m_zoom);
        }

        if(box.m_picture)
            drawPicture(canvas, box);

        if(box.m_color)
            drawColor(canvas, box);

        for(const auto& pin : box.m_inputs)
            drawPin(canvas, *pin);

        for(const auto& pin : box.m_outputs)
            drawPin(canvas, *pin);
    }

    void NodeView::drawPicture(Canvas& canvas, const NodeBox& box) const
    {
        const Theme& theme = getTheme();
        const math::Vec2 arrow = getCorner(box) + math::Vec2(getShownSize(box).x, 0.0f) + math::Vec2(-k_arrowWidth, k_titleHeight) * 0.5f * m_zoom;

        if(!box.m_pictureShown)
        {
            drawArrowRight(canvas, arrow, theme.textDim, m_zoom);
            return;
        }

        const math::Vec2 corner = getPictureCorner(box);
        const math::Vec2 size(k_pictureSize * m_zoom);
        const float radius = theme.fieldRadius * m_zoom;

        drawArrowDown(canvas, arrow, theme.textDim, m_zoom);
        canvas.drawRect(corner, size, theme.background, radius);

        if(box.m_picture->bitmap)
            canvas.drawBitmapFitted(*box.m_picture->bitmap, corner, size, radius);

        canvas.drawBorder(corner, size, theme.popupBorder, 1.0f, radius);
    }

    void NodeView::drawColor(Canvas& canvas, const NodeBox& box) const
    {
        const Theme& theme = getTheme();
        const Area area = getColorArea(box);
        const bool isOpen = &box == m_coloredBox && m_swatch->isOpen();

        canvas.drawRect(area.corner, area.size, *box.m_color, theme.fieldRadius * m_zoom);
        canvas.drawBorder(area.corner, area.size, isOpen ? theme.accent : theme.popupBorder, 1.0f, theme.fieldRadius * m_zoom);
    }

    void NodeView::drawPin(Canvas& canvas, const NodePin& pin) const
    {
        const Theme& theme = getTheme();
        const math::Vec2 center = getPinCenter(pin);
        const float radius = k_pinRadius * m_zoom;
        const math::Vec2 ring((k_pinRadius + k_pinRing) * m_zoom);
        const math::Vec2 corner = center - radius;
        const math::Vec2 size(radius * 2.0f);
        const bool isTarget = m_pull && m_pull->target == &pin && m_pull->problem.empty();
        const bool isPulledOff = m_pull && m_pull->oldInput == &pin;
        const bool isFilled = isTarget || (m_pull && m_pull->from == &pin) || (!isPulledOff && isJoined(pin));
        const Color pinColor = pin.m_color.value_or(theme.accent);

        canvas.drawRect(center - ring, ring * 2.0f, theme.popup, ring.x);

        if(isFilled)
            canvas.drawRect(corner, size, pinColor, radius);
        else
            canvas.drawBorder(corner, size, pin.m_enabled ? pinColor : theme.popupBorder, k_openPinWidth * m_zoom, radius);

        const Font* font = getFont();

        if(!font)
            return;

        Color color = theme.textDim;

        if(!pin.m_enabled)
            color.a = k_disabledAlpha;

        const float left = pin.m_output ? -k_sidePadding - measureText(font, pin.m_name) : k_sidePadding;
        canvas.drawText(*font, center + math::Vec2(left, -font->getLineHeight() * 0.5f) * m_zoom, pin.m_name, color, m_zoom);
        drawValue(canvas, pin);
    }

    void NodeView::drawValue(Canvas& canvas, const NodePin& pin) const
    {
        const std::string text = getShownValue(pin);

        if(text.empty())
            return;

        const Theme& theme = getTheme();
        const Font& font = *getFont();
        const Area area = getValueArea(pin);
        const bool isDragged = m_numberDrag && m_numberDrag->pin == &pin;
        const bool isHovered = isDragged || m_hoveredNumber == &pin;
        const bool isChangeable = isDragged || pin.m_number;

        if(isChangeable)
        {
            const Color border = isDragged ? theme.accent : isHovered ? theme.borderHovered : theme.border;
            canvas.drawRect(area.corner, area.size, isHovered ? theme.frameHovered : theme.frame, theme.fieldRadius * m_zoom);
            canvas.drawBorder(area.corner, area.size, border, 1.0f, theme.fieldRadius * m_zoom);
        }

        const math::Vec2 position = area.corner + math::Vec2(k_numberPadding, (k_numberHeight - font.getLineHeight()) * 0.5f) * m_zoom;
        canvas.drawText(font, position, text, isChangeable ? theme.text : theme.textDim, m_zoom);
    }

    void NodeView::drawDropTarget(Canvas& canvas, const NodeBox* box) const
    {
        constexpr float k_borderWidth = 2.0f;

        const Theme& theme = getTheme();

        if(box)
            canvas.drawBorder(getCorner(*box) - k_borderWidth, getShownSize(*box) + k_borderWidth * 2.0f, theme.accent, k_borderWidth, std::round(theme.radius * m_zoom) + k_borderWidth);
        else
            canvas.drawBorder({}, getSize(), theme.accent, k_borderWidth);
    }

    void NodeView::drawZoom(Canvas& canvas) const
    {
        constexpr math::Vec2 k_padding(8.0f, 4.0f);
        constexpr float k_margin = 8.0f;

        const Font* font = getFont();

        if(!font || m_zoom == 1.0f)
            return;

        const Theme& theme = getTheme();
        const std::string text = std::format("{:.0f}%", m_zoom * 100.0f);
        const math::Vec2 size = glm::ceil(font->measure(text)) + k_padding * 2.0f;
        const math::Vec2 corner(getSize().x - size.x - k_margin, k_margin);

        canvas.drawRect(corner, size, theme.background, theme.fieldRadius);
        canvas.drawText(*font, corner + k_padding, text, theme.textDim);
    }
} //namespace vlx::ui
