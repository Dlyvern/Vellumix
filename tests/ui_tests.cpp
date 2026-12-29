#include "test_input.hpp"

#include "vellumix/ui/action.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/drag_data.hpp"
#include "vellumix/ui/node_view.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/texture_view.hpp"

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

namespace vlx::tests
{
    using platform::MouseButton;
    using platform::TestInput;
    using ui::DockSide;

    class UiTester
    {
    public:
        UiTester()
        {
            m_root.setLayout({ui::Direction::Column});
            m_root.setSize({400.0f, 300.0f});
        }

        template<typename T>
        T& add()
        {
            T& widget = m_root.add<T>();
            widget.setStretch(1.0f);
            m_root.handleInput(m_input.get());
            return widget;
        }

        void drag(math::Vec2 from, math::Vec2 to)
        {
            step([&] { m_input.moveMouse(from); });
            step([&] { m_input.press(MouseButton::Left); });
            step([&] { m_input.moveMouse(to); });
            step([&] { m_input.release(MouseButton::Left); });
        }

        void turnWheel(math::Vec2 position, float delta)
        {
            step([&] { m_input.moveMouse(position); });
            step([&] { m_input.turnWheel(delta); });
        }

        void resize(math::Vec2 size)
        {
            m_root.setSize(size);
            update();
        }

        void update()
        {
            step([] {});
        }

    private:
        template<typename Fn>
        void step(Fn&& change)
        {
            m_input.beginFrame();
            change();
            m_root.handleInput(m_input.get());
        }

        TestInput m_input;
        ui::Root m_root;
    };

    TEST_CASE("Docking: a temporary panel is never part of the saved layout")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");

        ui::DockPanel& material = dock.addPanel("Stats", DockSide::Center, viewport);
        material.setTemporary(true);

        ui::DockPanel& stats = dock.addPanel("Stats", DockSide::Right);
        const std::string before = dock.saveLayout();

        material.open();
        CHECK(!viewport.isVisible());
        CHECK(dock.saveLayout().find("Stats") == dock.saveLayout().rfind("Stats"));

        REQUIRE(dock.loadLayout(before));
        CHECK(viewport.isVisible());
        CHECK(stats.isVisible());
        CHECK(material.isOpen());
        CHECK(!material.isVisible());
        CHECK(dock.saveLayout() == before);
    }

    TEST_CASE("Docking: a panel that is deleted leaves the others as they were")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");
        dock.addPanel("Stats", DockSide::Right);
        const std::string before = dock.saveLayout();

        ui::DockPanel& material = dock.addPanel("Material", DockSide::Center, viewport);
        material.open();
        material.close();
        material.deleteLater();
        tester.update();

        CHECK(dock.getPanels().size() == 2);
        CHECK(viewport.isVisible());
        CHECK(dock.saveLayout() == before);
    }

    TEST_CASE("Docking: collapsed panels give their place away and get it back")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");
        ui::DockPanel& hierarchy = dock.addPanel("Hierarchy", DockSide::Left);
        ui::DockPanel& stats = dock.addPanel("Stats", DockSide::Center, hierarchy);
        hierarchy.setSize({120.0f, 0.0f});
        tester.update();

        const std::string before = dock.saveLayout();
        const float narrow = viewport.getSize().x;
        REQUIRE(narrow < 400.0f);

        hierarchy.setCollapsed(true);
        tester.update();
        CHECK(hierarchy.isVisible());
        CHECK(viewport.getSize().x == narrow);

        stats.setCollapsed(true);
        tester.update();
        CHECK(!hierarchy.isVisible());
        CHECK(hierarchy.isOpen());
        CHECK(!hierarchy.getToggleAction().isEnabled());
        CHECK(viewport.getSize().x == 400.0f);
        CHECK(dock.saveLayout() == before);

        REQUIRE(dock.loadLayout(before));
        tester.update();
        CHECK(!hierarchy.isVisible());
        CHECK(viewport.getSize().x == 400.0f);

        hierarchy.setCollapsed(false);
        stats.setCollapsed(false);
        tester.update();
        CHECK(hierarchy.isVisible());
        CHECK(!stats.isVisible());
        CHECK(hierarchy.getToggleAction().isEnabled());
        CHECK(viewport.getSize().x == narrow);
        CHECK(dock.saveLayout() == before);
    }

    TEST_CASE("Docking: a panel can say that it is not ready to close")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");
        ui::DockPanel& material = dock.addPanel("Material", DockSide::Center, viewport);
        material.open();

        bool isReady = false;
        int closed = 0;
        material.canClose = [&isReady] { return isReady; };
        material.onClosed = [&closed] { ++closed; };

        material.getToggleAction().trigger();
        CHECK(material.isVisible());
        CHECK(closed == 0);

        isReady = true;
        material.getToggleAction().trigger();
        CHECK(!material.isOpen());
        CHECK(closed == 1);
    }

    TEST_CASE("Nodes: a removed box takes its wires with it")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& texture = nodes.addBox("Texture");
        ui::NodeBox& color = nodes.addBox("Color");
        ui::NodeBox& surface = nodes.addBox("Surface");
        const ui::NodePin& input = surface.addInput("Base color");
        const ui::NodePin& other = surface.addInput("Glow");

        nodes.connect(texture.addOutput("Color"), other);
        nodes.connect(color.addOutput("Color"), input);
        nodes.setSelected(&color);

        nodes.removeBox(color);
        CHECK(!nodes.isJoined(input));
        CHECK(nodes.isJoined(other));
        CHECK(nodes.getSelected() == nullptr);

        nodes.setSelected(&surface);
        nodes.removeBox(texture);
        CHECK(!nodes.isJoined(other));
        CHECK(nodes.getSelected() == &surface);
    }

    TEST_CASE("Nodes: a press tells once which box is selected")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");

        std::vector<const ui::NodeBox*> selected;
        nodes.onSelected = [&selected](const ui::NodeBox* pressed) { selected.push_back(pressed); };

        tester.drag({210.0f, 160.0f}, {210.0f, 160.0f});
        tester.drag({210.0f, 160.0f}, {215.0f, 160.0f});
        tester.drag({10.0f, 10.0f}, {10.0f, 10.0f});
        CHECK(selected == std::vector<const ui::NodeBox*>{&box, nullptr});
    }

    TEST_CASE("Nodes: a box outside the view is scrolled into it")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setPosition({500.0f, -400.0f});
        nodes.scrollTo(box);

        tester.drag({300.0f, 30.0f}, {290.0f, 30.0f});
        CHECK(box.getPosition() == math::Vec2(490.0f, -400.0f));
    }

    TEST_CASE("Nodes: dragging moves a box, dragging beside it moves the view")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");

        tester.drag({210.0f, 160.0f}, {240.0f, 180.0f});
        CHECK(box.getPosition() == math::Vec2(30.0f, 20.0f));

        tester.drag({10.0f, 10.0f}, {60.0f, 10.0f});
        CHECK(box.getPosition() == math::Vec2(30.0f, 20.0f));

        tester.drag({380.0f, 175.0f}, {390.0f, 175.0f});
        CHECK(box.getPosition() == math::Vec2(40.0f, 20.0f));

        nodes.showAll();
        tester.drag({200.0f, 150.0f}, {200.0f, 155.0f});
        CHECK(box.getPosition() == math::Vec2(40.0f, 25.0f));
    }

    TEST_CASE("Nodes: a pressed box comes to the front")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& lower = nodes.addBox("Lower");
        ui::NodeBox& upper = nodes.addBox("Upper");
        upper.setPosition({40.0f, 0.0f});

        tester.drag({250.0f, 160.0f}, {250.0f, 162.0f});
        CHECK(lower.getPosition() == math::Vec2(0.0f, 0.0f));
        CHECK(upper.getPosition() == math::Vec2(40.0f, 2.0f));

        tester.drag({210.0f, 160.0f}, {210.0f, 161.0f});
        tester.drag({250.0f, 165.0f}, {250.0f, 168.0f});
        CHECK(lower.getPosition() == math::Vec2(0.0f, 4.0f));
        CHECK(upper.getPosition() == math::Vec2(40.0f, 2.0f));
    }

    TEST_CASE("Nodes: the arrow hides the picture and does nothing else")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setWidth(130.0f);
        box.addOutput("Color");

        const float plain = nodes.getBoxSize(box).y;
        tester.drag({317.0f, 164.0f}, {317.0f, 164.0f});
        CHECK(nodes.getSelected() == &box);
        nodes.setSelected(nullptr);

        box.setPicture(ui::NodePicture{nullptr, "wood.png"});
        const float tall = nodes.getBoxSize(box).y;
        CHECK(tall > plain);

        tester.drag({317.0f, 164.0f}, {317.0f, 164.0f});
        CHECK_FALSE(box.isPictureShown());
        CHECK(nodes.getBoxSize(box).y == plain);

        tester.drag({317.0f, 164.0f}, {347.0f, 184.0f});
        CHECK(box.isPictureShown());
        CHECK(nodes.getBoxSize(box).y == tall);
        CHECK(box.getPosition() == math::Vec2(0.0f));
        CHECK(nodes.getSelected() == nullptr);
    }

    TEST_CASE("Nodes: a click on the picture is told, a drag on it moves the box")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setPicture(ui::NodePicture{nullptr, "wood.png"});

        std::vector<math::Vec2> clicks;
        nodes.onPictureClicked = [&](const ui::NodeBox& clicked, math::Vec2 position)
        {
            CHECK(&clicked == &box);
            clicks.push_back(position);
        };

        tester.drag({250.0f, 220.0f}, {250.0f, 220.0f});
        tester.drag({250.0f, 220.0f}, {252.0f, 221.0f});
        REQUIRE(clicks.size() == 2);
        CHECK(clicks[0] == clicks[1]);
        CHECK(clicks[0].y > 220.0f);
        CHECK(box.getPosition() == math::Vec2(0.0f));
        CHECK(nodes.getSelected() == &box);

        tester.drag({250.0f, 220.0f}, {270.0f, 220.0f});
        CHECK(box.getPosition() == math::Vec2(20.0f, 0.0f));
        CHECK(clicks.size() == 2);

        box.setPictureShown(false);
        tester.drag({250.0f, 220.0f}, {250.0f, 220.0f});
        CHECK(clicks.size() == 2);
    }

    TEST_CASE("Nodes: the tooltip of a picture is new when the picture is")
    {
        constexpr math::Vec2 k_picture(250.0f, 220.0f);

        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setPicture(ui::NodePicture{nullptr, "Loading..."});

        tester.drag(k_picture, k_picture);
        CHECK(nodes.getTooltip() == "Loading...");

        box.setPicture(ui::NodePicture{nullptr, "2048 x 2048"});
        CHECK(nodes.getTooltip() == "2048 x 2048");

        tester.drag({10.0f, 10.0f}, {10.0f, 10.0f});
        box.setPicture(ui::NodePicture{nullptr, "wood.png"});
        CHECK(nodes.getTooltip().empty());
    }

    TEST_CASE("Nodes: the wheel zooms and keeps the place under the mouse")
    {
        constexpr math::Vec2 k_mouse(310.0f, 240.0f);

        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setPosition({100.0f, 80.0f});

        tester.turnWheel(k_mouse, -5.0f);
        const float zoom = nodes.getZoom();
        CHECK(zoom == doctest::Approx(0.5f).epsilon(0.05));

        tester.drag(k_mouse, k_mouse + math::Vec2(20.0f, -30.0f));
        CHECK(nodes.getSelected() == &box);
        CHECK(box.getPosition() == math::Vec2(100.0f, 80.0f) + glm::round(math::Vec2(20.0f, -30.0f) / zoom));

        tester.drag({390.0f, 210.0f}, {390.0f, 210.0f});
        CHECK(nodes.getSelected() == nullptr);

        tester.turnWheel(k_mouse, 5.0f);
        CHECK(nodes.getZoom() == 1.0f);
        tester.turnWheel(k_mouse, 5.0f);
        CHECK(nodes.getZoom() == 1.0f);

        tester.turnWheel(k_mouse, -100.0f);
        const float smallest = nodes.getZoom();
        CHECK(smallest > 0.1f);
        CHECK(smallest < zoom);
        tester.turnWheel(k_mouse, -1.0f);
        CHECK(nodes.getZoom() == smallest);
    }

    TEST_CASE("Nodes: all boxes are shown, smaller when they need the space")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& first = nodes.addBox("First");
        ui::NodeBox& second = nodes.addBox("Second");
        second.setPosition({700.0f, 400.0f});

        nodes.showAll();
        const float small = nodes.getZoom();
        CHECK(small == doctest::Approx(368.0f / 830.0f));

        tester.drag({20.0f, 58.0f}, {20.0f, 58.0f});
        CHECK(nodes.getSelected() == &first);
        tester.drag({380.0f, 240.0f}, {380.0f, 240.0f});
        CHECK(nodes.getSelected() == &second);

        tester.resize({800.0f, 600.0f});
        const float large = nodes.getZoom();
        CHECK(large == doctest::Approx(768.0f / 830.0f));

        tester.drag({400.0f, 300.0f}, {410.0f, 300.0f});
        tester.resize({400.0f, 300.0f});
        CHECK(nodes.getZoom() == large);

        second.setPosition({200.0f, 0.0f});
        nodes.showAll();
        CHECK(nodes.getZoom() == 1.0f);
    }

    TEST_CASE("Nodes: pictures, arrows and scrolling work in a small view")
    {
        constexpr math::Vec2 k_center(200.0f, 150.0f);

        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.setWidth(130.0f);
        box.setPicture(ui::NodePicture{nullptr, "wood.png"});
        ui::NodeBox& distant = nodes.addBox("Distant");
        distant.setPosition({2000.0f, 0.0f});

        int clicks = 0;
        nodes.onPictureClicked = [&clicks](const ui::NodeBox&, math::Vec2 position)
        {
            CHECK(position.y > 190.0f);
            CHECK(position.y < 205.0f);
            ++clicks;
        };

        tester.turnWheel(k_center, -5.0f);
        tester.drag({217.0f, 177.0f}, {217.0f, 177.0f});
        CHECK(clicks == 1);
        tester.drag({245.0f, 177.0f}, {245.0f, 177.0f});
        CHECK(clicks == 1);

        tester.drag({258.0f, 157.0f}, {258.0f, 157.0f});
        CHECK_FALSE(box.isPictureShown());

        nodes.scrollTo(distant);
        tester.drag({325.0f, 155.0f}, {325.0f, 155.0f});
        CHECK(nodes.getSelected() == &distant);
    }

    class DragSource : public ui::Widget
    {
    public:
        bool dropped{false};

    protected:
        std::optional<ui::DragData> onDragStart(math::Vec2 position) override
        {
            return ui::DragData{std::string("wood.png"), "wood"};
        }

        void onDragEnd(bool accepted) override
        {
            dropped = accepted;
        }
    };

    TEST_CASE("Nodes: something can be dropped on a box or beside it, also in a small view")
    {
        UiTester tester;
        auto& source = tester.add<DragSource>();
        auto& nodes = tester.add<ui::NodeView>();
        const float top = nodes.getRootPosition().y;
        REQUIRE(top == 150.0f);

        ui::NodeBox& accepting = nodes.addBox("Accepting");
        ui::NodeBox& refusing = nodes.addBox("Refusing");
        accepting.setPosition({-300.0f, -20.0f});
        refusing.setPosition({100.0f, -20.0f});

        struct Drop
        {
            const ui::NodeBox* box{nullptr};
            math::Vec2 place{0.0f};
        };

        std::vector<Drop> drops;
        nodes.onDropped = [&](const ui::DragData& data, const ui::NodeBox* box, math::Vec2 position)
        {
            REQUIRE(data.get<std::string>());
            CHECK(*data.get<std::string>() == "wood.png");
            drops.push_back({box, nodes.toPlace(position)});
        };

        const auto dropAt = [&](math::Vec2 place)
        {
            const math::Vec2 center(200.0f, 75.0f + top);
            source.dropped = false;
            tester.drag({10.0f, 10.0f}, center + place * nodes.getZoom());
            return source.dropped;
        };

        CHECK_FALSE(dropAt({0.0f, 20.0f}));
        CHECK(drops.empty());

        nodes.canDrop = [&](const ui::DragData&, const ui::NodeBox* box) { return box != &refusing; };

        for(const float turns : {0.0f, -5.0f})
        {
            tester.turnWheel({200.0f, 75.0f + top}, turns);
            drops.clear();

            CHECK(dropAt({0.0f, 20.0f}));
            REQUIRE(drops.size() == 1);
            CHECK(drops[0].box == nullptr);
            CHECK(drops[0].place.x == doctest::Approx(0.0f));
            CHECK(drops[0].place.y == doctest::Approx(20.0f));

            CHECK(dropAt({-190.0f, 0.0f}));
            REQUIRE(drops.size() == 2);
            CHECK(drops[1].box == &accepting);

            CHECK_FALSE(dropAt({130.0f, 0.0f}));
            CHECK(drops.size() == 2);
        }

        CHECK(nodes.getZoom() < 1.0f);
        CHECK(accepting.getPosition() == math::Vec2(-300.0f, -20.0f));
        CHECK(refusing.getPosition() == math::Vec2(100.0f, -20.0f));
    }

    static void checkSame(math::Vec2 value, math::Vec2 expected)
    {
        CHECK(value.x == doctest::Approx(expected.x).epsilon(0.001));
        CHECK(value.y == doctest::Approx(expected.y).epsilon(0.001));
    }

    TEST_CASE("Texture view: the whole texture is shown until somebody zooms")
    {
        UiTester tester;
        auto& view = tester.add<ui::TextureView>();

        view.setTexture(3, {800.0f, 400.0f});
        CHECK(view.getZoom() == doctest::Approx(368.0f / 800.0f));
        checkSame(view.toPixel({200.0f, 150.0f}), {400.0f, 200.0f});
        checkSame(view.toPixel({16.0f, 150.0f}), {0.0f, 200.0f});

        tester.resize({800.0f, 600.0f});
        CHECK(view.getZoom() == doctest::Approx(768.0f / 800.0f));

        tester.turnWheel({400.0f, 300.0f}, -1.0f);
        const float zoom = view.getZoom();
        CHECK(zoom < 768.0f / 800.0f);
        tester.resize({400.0f, 300.0f});
        CHECK(view.getZoom() == zoom);

        view.showAll();
        CHECK(view.getZoom() == doctest::Approx(368.0f / 800.0f));

        view.setTexture(4, {16.0f, 16.0f});
        CHECK(view.getZoom() == doctest::Approx(268.0f / 16.0f));
    }

    TEST_CASE("Texture view: the wheel keeps the pixel under the mouse and stops at full size")
    {
        constexpr math::Vec2 k_mouse(260.0f, 170.0f);

        UiTester tester;
        auto& view = tester.add<ui::TextureView>();
        view.setTexture(3, {800.0f, 400.0f});
        const math::Vec2 pixel = view.toPixel(k_mouse);

        tester.turnWheel(k_mouse, 2.0f);
        CHECK(view.getZoom() == doctest::Approx(368.0f / 800.0f * 1.44f));
        checkSame(view.toPixel(k_mouse), pixel);

        tester.turnWheel(k_mouse, 5.0f);
        CHECK(view.getZoom() == 1.0f);
        checkSame(view.toPixel(k_mouse), pixel);

        tester.turnWheel(k_mouse, 5.0f);
        CHECK(view.getZoom() > 2.0f);
        checkSame(view.toPixel(k_mouse), pixel);

        tester.turnWheel(k_mouse, 100.0f);
        const float largest = view.getZoom();
        tester.turnWheel(k_mouse, 1.0f);
        CHECK(view.getZoom() == largest);

        tester.turnWheel(k_mouse, -100.0f);
        CHECK(view.getZoom() == 1.0f);
        tester.turnWheel(k_mouse, -100.0f);
        const float smallest = view.getZoom();
        CHECK(smallest > 0.0f);
        tester.turnWheel(k_mouse, -1.0f);
        CHECK(view.getZoom() == smallest);
    }

    TEST_CASE("Texture view: dragging moves the picture and a new copy of the texture keeps the place")
    {
        UiTester tester;
        auto& view = tester.add<ui::TextureView>();
        view.setTexture(3, {800.0f, 400.0f});
        tester.turnWheel({200.0f, 150.0f}, 100.0f);
        tester.turnWheel({200.0f, 150.0f}, 100.0f);
        const float zoom = view.getZoom();
        const math::Vec2 pixel = view.toPixel({200.0f, 150.0f});

        tester.drag({200.0f, 150.0f}, {232.0f, 118.0f});
        checkSame(view.toPixel({232.0f, 118.0f}), pixel);

        const math::Vec2 center = view.toPixel({200.0f, 150.0f});
        view.setTexture(4, {800.0f, 400.0f});
        CHECK(view.getZoom() == zoom);
        checkSame(view.toPixel({200.0f, 150.0f}), center);

        for(int i = 0; i < 100; ++i)
            tester.drag({10.0f, 10.0f}, {390.0f, 290.0f});

        checkSame(view.toPixel({200.0f, 150.0f}), {0.0f, 0.0f});

        view.clear();
        view.setTexture(5, {800.0f, 400.0f});
        CHECK(view.getZoom() == doctest::Approx(368.0f / 800.0f));
        checkSame(view.toPixel({200.0f, 150.0f}), {400.0f, 200.0f});
    }
} //namespace vlx::tests
