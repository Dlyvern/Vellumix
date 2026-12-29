#include "vellumix/ui/node_view.hpp"

#include "icons.hpp"
#include "shorten.hpp"

#include "vellumix/ui/canvas.hpp"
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
        constexpr float k_wireWidth = 2.0f;
        constexpr float k_minWireBend = 24.0f;
        constexpr float k_maxWireBend = 120.0f;

        constexpr float k_gridStep = 24.0f;
        constexpr float k_minGridStep = 14.0f;
        constexpr uint8_t k_gridAlpha = 70;
        constexpr uint8_t k_disabledAlpha = 110;

        constexpr float k_minZoom = 0.3f;

        float measureText(const Font& font, const std::string& text)
        {
            return text.empty() ? 0.0f : std::ceil(font.measure(text).x);
        }

        bool isInside(math::Vec2 point, math::Vec2 corner, math::Vec2 size)
        {
            const math::Vec2 local = point - corner;
            return local.x >= 0.0f && local.y >= 0.0f && local.x < size.x && local.y < size.y;
        }
    } //namespace

    NodePin::NodePin(const NodeBox& box, std::string name, size_t row, bool output) : m_box(box), m_name(std::move(name)), m_row(row), m_output(output)
    {

    }

    void NodePin::setValue(std::string value)
    {
        if(value == m_value)
            return;

        m_value = std::move(value);
        m_box.m_view.requestRedraw();
    }

    void NodePin::setEnabled(bool enabled)
    {
        if(enabled == m_enabled)
            return;

        m_enabled = enabled;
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
            m_grab.reset();
            m_pictureClick.reset();
        }

        std::erase_if(m_boxes, [&box](const auto& other) { return other.get() == &box; });
        requestRedraw();
    }

    void NodeView::connect(const NodePin& output, const NodePin& input)
    {
        m_wires.push_back({&output, &input});
        requestRedraw();
    }

    void NodeView::clearWires()
    {
        m_wires.clear();
        requestRedraw();
    }

    void NodeView::setSelected(const NodeBox* box)
    {
        if(box == m_selected)
            return;

        m_selected = box;
        requestRedraw();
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
        m_scroll = -glm::round((min + max) * 0.5f * m_zoom);
        m_fittedSize = getSize();
        requestRedraw();
    }

    void NodeView::scrollTo(const NodeBox& box)
    {
        constexpr float k_margin = 16.0f;

        const math::Vec2 min = getCorner(box) - k_margin;
        const math::Vec2 max = min + getShownSize(box) + k_margin * 2.0f;

        math::Vec2 move = glm::min(getSize() - max, math::Vec2(0.0f));
        move += glm::max(-(min + move), math::Vec2(0.0f));

        m_scroll += glm::round(move);
        m_fittedSize.reset();
        requestRedraw();
    }

    const NodeBox* NodeView::getSelected() const
    {
        return m_selected;
    }

    float NodeView::getZoom() const
    {
        return m_zoom;
    }

    math::Vec2 NodeView::getBoxSize(const NodeBox& box) const
    {
        const Font* font = getFont();
        const size_t rows = std::max(box.m_inputs.size(), box.m_outputs.size());
        const float pictureHeight = box.isPictureShown() ? k_pictureSize + k_picturePadding * 2.0f : 0.0f;
        const float contentHeight = std::max(k_rowHeight * static_cast<float>(rows) + k_bottomPadding, pictureHeight);
        math::Vec2 size(std::max(k_minWidth, box.m_width), k_titleHeight + contentHeight);

        if(!font || box.m_width > 0.0f)
            return size;

        size.x = std::max(size.x, measureText(*font, box.m_title) + k_sidePadding * 2.0f + (box.m_picture ? k_arrowWidth : 0.0f));

        for(size_t row = 0; row < rows; ++row)
        {
            float width = k_sidePadding * 2.0f - k_textGap + (box.isPictureShown() ? k_pictureSize + k_textGap : 0.0f);

            for(const auto* pins : {&box.m_inputs, &box.m_outputs})
            {
                if(row >= pins->size())
                    continue;

                for(const std::string* text : {&(*pins)[row]->m_name, &(*pins)[row]->m_value})
                    width += text->empty() ? 0.0f : measureText(*font, *text) + k_textGap;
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
    }

    void NodeView::onDraw(Canvas& canvas)
    {
        canvas.pushClip({}, getSize());
        canvas.drawRect({}, getSize(), getTheme().background);
        drawGrid(canvas);

        for(const Wire& wire : m_wires)
            drawWire(canvas, wire);

        for(const auto& box : m_boxes)
            drawBox(canvas, *box);

        if(m_dropPosition)
            drawDropTarget(canvas, findBox(*m_dropPosition));

        drawZoom(canvas);
        canvas.popClip();
    }

    bool NodeView::onScroll(math::Vec2 position, float delta)
    {
        constexpr float k_step = 1.15f;
        constexpr float k_almostFull = 0.99f;

        if(m_grab)
            return true;

        const math::Vec2 place = toPlace(position);
        const float zoom = std::max(m_zoom * std::pow(k_step, delta), k_minZoom);

        m_zoom = zoom > k_almostFull ? 1.0f : zoom;
        m_scroll += glm::round(position - toView(place));
        m_fittedSize.reset();
        requestRedraw();
        return true;
    }

    void NodeView::onMousePress(math::Vec2 position)
    {
        NodeBox* box = findBox(position);

        if(box && isOnArrow(*box, position))
        {
            box->setPictureShown(!box->m_pictureShown);
            updateTooltip(position);
            return;
        }

        m_draggedBox = box;
        m_grab = box ? toPlace(position) - box->m_position : position - m_scroll;

        if(box && isOnPicture(*box, position))
            m_pictureClick = position;

        select(box);
    }

    void NodeView::onMouseMove(math::Vec2 position)
    {
        updateTooltip(position);

        if(!m_grab || (m_pictureClick && glm::distance(position, *m_pictureClick) < k_dragDistance))
            return;

        m_pictureClick.reset();
        m_fittedSize.reset();

        if(m_draggedBox)
            m_draggedBox->setPosition(glm::round(toPlace(position) - *m_grab));
        else
            m_scroll = glm::round(position - *m_grab);

        requestRedraw();
    }

    void NodeView::onMouseRelease(bool inside)
    {
        const NodeBox* clicked = m_pictureClick && inside ? m_draggedBox : nullptr;
        m_draggedBox = nullptr;
        m_grab.reset();
        m_pictureClick.reset();

        if(clicked && onPictureClicked)
            onPictureClicked(*clicked, getPictureCorner(*clicked) + math::Vec2(0.0f, k_pictureSize + k_picturePadding) * m_zoom);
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

    void NodeView::updateTooltip(math::Vec2 mouse)
    {
        const NodeBox* box = m_draggedBox ? nullptr : findBox(mouse);

        if(box && isOnArrow(*box, mouse))
            setTooltip(box->m_pictureShown ? "Hide the picture" : "Show the picture");
        else if(box && isOnPicture(*box, mouse))
            setTooltip(box->m_picture->tooltip);
        else
            setTooltip({});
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

    math::Vec2 NodeView::getPinCenter(const NodePin& pin) const
    {
        const float x = pin.m_output ? getShownSize(pin.m_box).x : 0.0f;
        const float y = k_titleHeight + k_rowHeight * (static_cast<float>(pin.m_row) + 0.5f);
        return getCorner(pin.m_box) + math::Vec2(x, y * m_zoom);
    }

    math::Vec2 NodeView::getPictureCorner(const NodeBox& box) const
    {
        return getCorner(box) + math::Vec2(k_sidePadding, k_titleHeight + k_picturePadding) * m_zoom;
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

    void NodeView::drawWire(Canvas& canvas, const Wire& wire) const
    {
        const math::Vec2 from = getPinCenter(*wire.output);
        const math::Vec2 to = getPinCenter(*wire.input);
        const math::Vec2 bend(std::clamp(glm::distance(from, to) * 0.5f, k_minWireBend * m_zoom, k_maxWireBend * m_zoom), 0.0f);

        canvas.drawCurve(from, from + bend, to - bend, to, getTheme().textDim, std::max(k_wireWidth * m_zoom, 1.0f));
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

        if(const Font* font = getFont())
        {
            const float right = box.m_picture ? k_arrowWidth : k_sidePadding;
            const std::string title = shorten(*font, box.m_title, getBoxSize(box).x - k_sidePadding - right, Elide::Start);
            canvas.drawText(*font, position + math::Vec2(k_sidePadding, (k_titleHeight - font->getLineHeight()) * 0.5f) * m_zoom, title, theme.text, m_zoom);
        }

        if(box.m_picture)
            drawPicture(canvas, box);

        if(box.m_color)
        {
            const math::Vec2 corner = position + math::Vec2(k_sidePadding, k_titleHeight + (k_rowHeight - k_colorSize.y) * 0.5f) * m_zoom;
            canvas.drawRect(corner, k_colorSize * m_zoom, *box.m_color, theme.fieldRadius * m_zoom);
            canvas.drawBorder(corner, k_colorSize * m_zoom, theme.popupBorder, 1.0f, theme.fieldRadius * m_zoom);
        }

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

    void NodeView::drawPin(Canvas& canvas, const NodePin& pin) const
    {
        const Theme& theme = getTheme();
        const math::Vec2 center = getPinCenter(pin);
        const float radius = k_pinRadius * m_zoom;
        const math::Vec2 ring((k_pinRadius + k_pinRing) * m_zoom);
        const math::Vec2 corner = center - radius;
        const math::Vec2 size(radius * 2.0f);

        canvas.drawRect(center - ring, ring * 2.0f, theme.popup, ring.x);

        if(isJoined(pin))
            canvas.drawRect(corner, size, theme.accent, radius);
        else
            canvas.drawBorder(corner, size, pin.m_enabled ? theme.accent : theme.popupBorder, k_openPinWidth * m_zoom, radius);

        const Font* font = getFont();

        if(!font)
            return;

        Color color = theme.textDim;

        if(!pin.m_enabled)
            color.a = k_disabledAlpha;

        const float left = pin.m_output ? -k_sidePadding - measureText(*font, pin.m_name) : k_sidePadding;
        canvas.drawText(*font, center + math::Vec2(left, -font->getLineHeight() * 0.5f) * m_zoom, pin.m_name, color, m_zoom);

        if(!pin.m_value.empty())
            drawValue(canvas, pin);
    }

    void NodeView::drawValue(Canvas& canvas, const NodePin& pin) const
    {
        const Font& font = *getFont();
        const auto& others = pin.m_output ? pin.m_box.m_inputs : pin.m_box.m_outputs;
        const float other = pin.m_row < others.size() ? measureText(font, others[pin.m_row]->m_name) + k_textGap : 0.0f;

        const float width = getBoxSize(pin.m_box).x;
        const float distance = width - k_sidePadding - other;
        const float left = pin.m_output ? -distance : distance - measureText(font, pin.m_value);

        canvas.drawText(font, getPinCenter(pin) + math::Vec2(left, -font.getLineHeight() * 0.5f) * m_zoom, pin.m_value, getTheme().text, m_zoom);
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
