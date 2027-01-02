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
    class RenameField;

    struct NodeNumber
    {
        float value{0.0f};
        float min{0.0f};
        float max{1.0f};
        float speed{0.005f};
        int decimals{2};
        std::string prefix;

        std::string getText() const;
        bool operator==(const NodeNumber&) const = default;
    };

    class NodePin
    {
    public:
        NodePin(const NodeBox& box, std::string name, size_t row, bool output);
        NodePin(const NodePin&) = delete;
        NodePin& operator=(const NodePin&) = delete;

        void setValue(std::string value);
        void setNumber(const NodeNumber& number);
        void setEnabled(bool enabled);
        void setColor(std::optional<Color> color);

        const std::string& getName() const;
        const std::string& getValue() const;
        const std::optional<NodeNumber>& getNumber() const;
        bool isEnabled() const;

    private:
        friend class NodeView;

        const NodeBox& m_box;
        std::string m_name;
        std::string m_value;
        std::optional<NodeNumber> m_number;
        size_t m_row{0};
        bool m_output{false};
        bool m_enabled{true};
        std::optional<Color> m_color;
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
        void setFailed(bool failed);

        const std::string& getTitle() const;
        math::Vec2 getPosition() const;
        std::optional<Color> getColor() const;
        const std::optional<NodePicture>& getPicture() const;
        bool isPictureShown() const;
        bool isFailed() const;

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
        bool m_failed{false};
    };

    struct WireMove
    {
        const NodePin* output{nullptr};
        const NodePin* oldInput{nullptr};
        const NodePin* newInput{nullptr};
    };

    class NodeView : public Widget
    {
    public:
        static float getBoxHeight(size_t rows);

        NodeBox& addBox(std::string title);
        void removeBox(const NodeBox& box);
        void connect(const NodePin& output, const NodePin& input);
        void clearWires();
        void setWiresEditable(bool editable);

        void setSelected(const NodeBox* box);
        void startRename(const NodeBox& box);
        void showAll();
        void scrollTo(const NodeBox& box);

        const NodeBox* getSelected() const;
        const NodeBox* getDragged() const;
        float getZoom() const;
        math::Vec2 getBoxSize(const NodeBox& box) const;
        math::Vec2 toPlace(math::Vec2 point) const;
        bool isJoined(const NodePin& pin) const;

        std::function<void(const NodeBox*)> onSelected;
        std::function<void(const NodeBox*, math::Vec2)> onMenuRequested;
        std::function<void(const NodeBox&, math::Vec2)> onPictureClicked;
        std::function<void(const NodeBox&)> onBoxMoved;
        std::function<void(const NodePin&, float)> onNumberChanged;
        std::function<void(const NodeBox&, Color)> onColorChanged;

        std::function<bool(const NodeBox&)> canRename;
        std::function<void(const NodeBox&, const std::string&)> onRenamed;

        std::function<std::string(const NodePin& output, const NodePin& input)> findProblem;
        std::function<void(const WireMove&)> onWireMoved;

        std::function<bool(const DragData&, const NodeBox*)> canDrop;
        std::function<void(const DragData&, const NodeBox*, math::Vec2)> onDropped;

    protected:
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        void onDoubleClick(math::Vec2 position) override;
        void onMouseLeave() override;
        bool onRightClick(math::Vec2 position) override;
        bool onMiddlePress(math::Vec2 position) override;
        void onMiddleMove(math::Vec2 position) override;
        void onMiddleRelease() override;

        bool onDragOver(const DragData& data, math::Vec2 position) override;
        void onDragLeave() override;
        void onDrop(const DragData& data, math::Vec2 position) override;

        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

    private:
        class Swatch;

        struct Area
        {
            math::Vec2 corner{0.0f};
            math::Vec2 size{0.0f};
        };

        struct NumberDrag
        {
            NodePin* pin{nullptr};
            NodeNumber number;
            float mouse{0.0f};
            float value{0.0f};
            bool moving{false};
        };

        struct Wire
        {
            const NodePin* output{nullptr};
            const NodePin* input{nullptr};
        };

        struct Pull
        {
            const NodePin* from{nullptr};
            const NodePin* oldInput{nullptr};
            const NodePin* target{nullptr};
            math::Vec2 mouse{0.0f};
            std::string problem;
        };

        void startPull(const NodePin& pin, math::Vec2 mouse);
        void movePull(math::Vec2 mouse);
        void finishPull(bool inside);
        void disconnect(const NodePin& input);
        const NodePin* findPin(math::Vec2 point) const;
        const NodePin* findPullTarget(math::Vec2 mouse) const;

        void dragNumber(float mouse);
        void changeNumber(NodePin& pin, const NodeNumber& number);
        void startTyping(NodePin& pin);
        void openField(const std::string& text);
        void finishTyping(bool keep);
        void finishNumber(NodePin& pin, const std::string& text);
        void openColor(NodeBox& box);
        void placeFields();

        void select(NodeBox* box);
        void setScroll(math::Vec2 scroll);
        void updateHover(math::Vec2 mouse);
        void clearHover();

        math::Vec2 toView(math::Vec2 place) const;
        math::Vec2 getOrigin() const;
        math::Vec2 getCorner(const NodeBox& box) const;
        math::Vec2 getShownSize(const NodeBox& box) const;
        static size_t getRow(const NodePin& pin);
        static size_t getRowCount(const NodeBox& box);
        static const NodePin* findPinInRow(const NodeBox& box, size_t row, bool output);
        math::Vec2 getPinCenter(const NodePin& pin) const;
        Area getTitleArea(const NodeBox& box) const;
        math::Vec2 getPictureCorner(const NodeBox& box) const;
        Area getColorArea(const NodeBox& box) const;
        Area getValueArea(const NodePin& pin) const;
        std::string getShownValue(const NodePin& pin) const;
        NodeBox* findBox(math::Vec2 point) const;
        NodePin* findNumber(math::Vec2 point) const;
        bool isRenamable(const NodeBox& box) const;
        bool isOnTitle(const NodeBox& box, math::Vec2 point) const;
        bool isOnArrow(const NodeBox& box, math::Vec2 point) const;
        bool isOnPicture(const NodeBox& box, math::Vec2 point) const;
        bool isOnColor(const NodeBox& box, math::Vec2 point) const;

        void drawGrid(Canvas& canvas) const;
        void drawWire(Canvas& canvas, math::Vec2 from, math::Vec2 to, Color color) const;
        void drawPulledWire(Canvas& canvas) const;
        void drawProblem(Canvas& canvas) const;
        void drawBox(Canvas& canvas, const NodeBox& box) const;
        void drawPicture(Canvas& canvas, const NodeBox& box) const;
        void drawColor(Canvas& canvas, const NodeBox& box) const;
        void drawPin(Canvas& canvas, const NodePin& pin) const;
        void drawValue(Canvas& canvas, const NodePin& pin) const;
        void drawDropTarget(Canvas& canvas, const NodeBox* box) const;
        void drawZoom(Canvas& canvas) const;

        std::vector<std::unique_ptr<NodeBox>> m_boxes;
        std::vector<Wire> m_wires;
        std::optional<Pull> m_pull;
        bool m_wiresEditable{false};
        const NodeBox* m_selected{nullptr};
        NodeBox* m_draggedBox{nullptr};
        math::Vec2 m_dragStart{0.0f};
        math::Vec2 m_grab{0.0f};
        std::optional<math::Vec2> m_click;
        std::optional<math::Vec2> m_pan;
        std::optional<math::Vec2> m_dropPosition;

        std::optional<NumberDrag> m_numberDrag;
        const NodePin* m_hoveredNumber{nullptr};
        NodePin* m_typedPin{nullptr};
        const NodeBox* m_renamedBox{nullptr};
        RenameField* m_field{nullptr};
        NodeBox* m_coloredBox{nullptr};
        Swatch* m_swatch{nullptr};

        math::Vec2 m_scroll{0.0f};
        float m_zoom{1.0f};
        std::optional<math::Vec2> m_fittedSize;
    };
} //namespace vlx::ui

#endif //VLX_UI_NODE_VIEW_HPP
