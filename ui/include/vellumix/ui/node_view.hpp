#ifndef VLX_UI_NODE_VIEW_HPP
#define VLX_UI_NODE_VIEW_HPP

#include "bitmap.hpp"
#include "color.hpp"
#include "drag_data.hpp"
#include "widget.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class NodeBox;
    class NodeView;

    class NodePin
    {
    public:
        NodePin(const NodeBox& box, std::string name, size_t row, bool output);
        NodePin(const NodePin&) = delete;
        NodePin& operator=(const NodePin&) = delete;

        void setValue(std::string value);
        void setEnabled(bool enabled);

        const std::string& getName() const;
        const std::string& getValue() const;
        bool isEnabled() const;

    private:
        friend class NodeView;

        const NodeBox& m_box;
        std::string m_name;
        std::string m_value;
        size_t m_row{0};
        bool m_output{false};
        bool m_enabled{true};
    };

    struct NodePicture
    {
        static constexpr float k_size = 56.0f;

        std::shared_ptr<const Bitmap> bitmap;
        std::string tooltip;

        bool operator==(const NodePicture&) const = default;
    };

    class NodeBox
    {
    public:
        NodeBox(NodeView& view, std::string title);
        NodeBox(const NodeBox&) = delete;
        NodeBox& operator=(const NodeBox&) = delete;

        NodePin& addInput(std::string name);
        NodePin& addOutput(std::string name);
        void setTitle(std::string title);
        void setPosition(math::Vec2 position);
        void setWidth(float width);
        void setColor(std::optional<Color> color);
        void setPicture(std::optional<NodePicture> picture);
        void setPictureShown(bool shown);

        const std::string& getTitle() const;
        math::Vec2 getPosition() const;
        std::optional<Color> getColor() const;
        const std::optional<NodePicture>& getPicture() const;
        bool isPictureShown() const;

    private:
        friend class NodePin;
        friend class NodeView;

        NodeView& m_view;
        std::string m_title;
        std::vector<std::unique_ptr<NodePin>> m_inputs;
        std::vector<std::unique_ptr<NodePin>> m_outputs;
        math::Vec2 m_position{0.0f};
        float m_width{0.0f};
        std::optional<Color> m_color;
        std::optional<NodePicture> m_picture;
        bool m_pictureShown{true};
    };

    class NodeView : public Widget
    {
    public:
        NodeBox& addBox(std::string title);
        void removeBox(const NodeBox& box);
        void connect(const NodePin& output, const NodePin& input);
        void clearWires();

        void setSelected(const NodeBox* box);
        void showAll();
        void scrollTo(const NodeBox& box);

        const NodeBox* getSelected() const;
        float getZoom() const;
        math::Vec2 getBoxSize(const NodeBox& box) const;
        math::Vec2 toPlace(math::Vec2 point) const;
        bool isJoined(const NodePin& pin) const;

        std::function<void(const NodeBox*)> onSelected;
        std::function<void(const NodeBox*, math::Vec2)> onMenuRequested;
        std::function<void(const NodeBox&, math::Vec2)> onPictureClicked;

        std::function<bool(const DragData&, const NodeBox*)> canDrop;
        std::function<void(const DragData&, const NodeBox*, math::Vec2)> onDropped;

    protected:
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        bool onRightClick(math::Vec2 position) override;

        bool onDragOver(const DragData& data, math::Vec2 position) override;
        void onDragLeave() override;
        void onDrop(const DragData& data, math::Vec2 position) override;

        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

    private:
        struct Wire
        {
            const NodePin* output{nullptr};
            const NodePin* input{nullptr};
        };

        void select(NodeBox* box);
        void updateTooltip(math::Vec2 mouse);

        math::Vec2 toView(math::Vec2 place) const;
        math::Vec2 getOrigin() const;
        math::Vec2 getCorner(const NodeBox& box) const;
        math::Vec2 getShownSize(const NodeBox& box) const;
        math::Vec2 getPinCenter(const NodePin& pin) const;
        math::Vec2 getPictureCorner(const NodeBox& box) const;
        NodeBox* findBox(math::Vec2 point) const;
        bool isOnArrow(const NodeBox& box, math::Vec2 point) const;
        bool isOnPicture(const NodeBox& box, math::Vec2 point) const;

        void drawGrid(Canvas& canvas) const;
        void drawWire(Canvas& canvas, const Wire& wire) const;
        void drawBox(Canvas& canvas, const NodeBox& box) const;
        void drawPicture(Canvas& canvas, const NodeBox& box) const;
        void drawPin(Canvas& canvas, const NodePin& pin) const;
        void drawValue(Canvas& canvas, const NodePin& pin) const;
        void drawDropTarget(Canvas& canvas, const NodeBox* box) const;
        void drawZoom(Canvas& canvas) const;

        std::vector<std::unique_ptr<NodeBox>> m_boxes;
        std::vector<Wire> m_wires;
        const NodeBox* m_selected{nullptr};
        NodeBox* m_draggedBox{nullptr};
        std::optional<math::Vec2> m_grab;
        std::optional<math::Vec2> m_pictureClick;
        std::optional<math::Vec2> m_dropPosition;
        math::Vec2 m_scroll{0.0f};
        float m_zoom{1.0f};
        std::optional<math::Vec2> m_fittedSize;
    };
} //namespace vlx::ui

#endif //VLX_UI_NODE_VIEW_HPP
