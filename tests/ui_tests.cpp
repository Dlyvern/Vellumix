#include "test_input.hpp"

#include "property_list.hpp"

#include "vellumix/ui/action.hpp"
#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/drag_data.hpp"
#include "vellumix/ui/grid_view.hpp"
#include "vellumix/ui/node_view.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/texture_view.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using platform::Key;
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

        template<typename T, typename... Args>
        T& add(Args&&... args)
        {
            T& widget = m_root.add<T>(std::forward<Args>(args)...);
            widget.setStretch(1.0f);
            m_root.handleInput(m_input.get());
            return widget;
        }

        ui::Root& getRoot()
        {
            return m_root;
        }

        void move(math::Vec2 position)
        {
            step([&] { m_input.moveMouse(position); });
        }

        void press(math::Vec2 position, MouseButton button = MouseButton::Left)
        {
            move(position);
            step([&] { m_input.press(button); });
        }

        void release(math::Vec2 position, MouseButton button = MouseButton::Left)
        {
            move(position);
            step([&] { m_input.release(button); });
        }

        void drag(math::Vec2 from, math::Vec2 to, MouseButton button = MouseButton::Left)
        {
            press(from, button);
            release(to, button);
        }

        void type(std::u32string_view text)
        {
            step([&] { m_input.type(text); });
        }

        void press(Key key)
        {
            step([&] { m_input.press(key); });
            step([&] { m_input.release(key); });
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

    TEST_CASE("Docking: a panel that a saved layout does not know can be put behind another one")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");
        ui::DockPanel& browser = dock.addPanel("Browser", DockSide::Bottom);
        const std::string saved = dock.saveLayout();

        ui::DockPanel& map = dock.addPanel("Map", DockSide::Center, browser);
        REQUIRE(dock.loadLayout(saved));
        dock.movePanel(map, DockSide::Center, browser);

        CHECK(viewport.isVisible());
        CHECK(browser.isVisible());
        CHECK(map.isOpen());
        CHECK(!map.isVisible());

        browser.close();
        CHECK(map.isVisible());
        CHECK(viewport.isVisible());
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

    TEST_CASE("Docking: the command of a panel that cannot be closed only shows it")
    {
        UiTester tester;
        auto& dock = tester.add<ui::DockArea>();
        ui::DockPanel& viewport = dock.addPanel("Viewport");
        viewport.setClosable(false);
        dock.addPanel("Material", DockSide::Center, viewport).open();
        REQUIRE(!viewport.isVisible());
        REQUIRE(dock.getActions().size() == 2);

        ui::Action& show = *dock.getActions().front();
        CHECK(&show == &viewport.getToggleAction());

        show.trigger();
        CHECK(viewport.isVisible());

        show.trigger();
        CHECK(viewport.isVisible());
    }

    TEST_CASE("Dialogs: the open one is found and cancelling it is the same as Escape")
    {
        UiTester tester;
        auto& settings = tester.add<ui::Dialog>("Settings");
        auto& question = tester.add<ui::Dialog>("Save changes?");
        CHECK(tester.getRoot().findOpenDialog() == nullptr);

        int cancelled = 0;
        settings.onCancelled = [&cancelled] { ++cancelled; };

        question.open();
        settings.open();
        CHECK(tester.getRoot().findOpenDialog() == &settings);

        settings.cancel();
        CHECK(!settings.isOpen());
        CHECK(cancelled == 1);
        CHECK(tester.getRoot().findOpenDialog() == &question);

        settings.open();
        tester.press(Key::Escape);
        CHECK(!settings.isOpen());
        CHECK(cancelled == 2);

        question.cancel();
        CHECK(tester.getRoot().findOpenDialog() == nullptr);
    }

    TEST_CASE("Tiles: the grid knows which tiles can be seen")
    {
        constexpr size_t k_count = 60;

        UiTester tester;
        auto& grid = tester.add<ui::GridView>();
        CHECK(grid.getVisibleItems().empty());

        for(size_t i = 0; i < k_count; ++i)
            grid.addItem(std::to_string(i)).setId(i);

        tester.update();
        const std::vector<ui::GridItem*> top = grid.getVisibleItems();
        REQUIRE(!top.empty());
        CHECK(top.size() < k_count / 2);
        CHECK(top.front()->getId() == 0);
        CHECK(top.back()->getId() == top.size() - 1);

        tester.turnWheel({200.0f, 150.0f}, -4.0f);
        const std::vector<ui::GridItem*> middle = grid.getVisibleItems();
        REQUIRE(!middle.empty());
        CHECK(middle.front()->getId() > 0);
        CHECK(middle.front()->getId() < top.size());
        CHECK(middle.back()->getId() > top.back()->getId());

        tester.turnWheel({200.0f, 150.0f}, -1000.0f);
        const std::vector<ui::GridItem*> bottom = grid.getVisibleItems();
        REQUIRE(!bottom.empty());
        CHECK(bottom.size() < k_count / 2);
        CHECK(bottom.back()->getId() == k_count - 1);

        grid.setFilter([](const ui::GridItem& item) { return item.getId() == 41; });
        tester.update();
        REQUIRE(grid.getVisibleItems().size() == 1);
        CHECK(grid.getVisibleItems().front()->getId() == 41);

        grid.clear();
        CHECK(grid.getVisibleItems().empty());
    }

    TEST_CASE("Lists: higher rows show fewer items and a click still finds the right one")
    {
        constexpr size_t k_count = 60;
        constexpr float k_rowHeight = 50.0f;

        UiTester tester;
        auto& list = tester.add<ui::TreeView>();
        CHECK(list.getVisibleItems().empty());

        for(size_t i = 0; i < k_count; ++i)
            list.addItem(std::to_string(i)).setId(i);

        tester.update();
        const size_t lowRows = list.getVisibleItems().size();
        CHECK(lowRows < k_count / 2);

        list.setRowHeight(k_rowHeight);
        tester.update();
        const std::vector<ui::TreeItem*> top = list.getVisibleItems();
        CHECK(list.getRowHeight() == k_rowHeight);
        CHECK(top.size() >= 6);
        CHECK(top.size() < lowRows);
        CHECK(top.front()->getId() == 0);
        CHECK(top.back()->getId() == top.size() - 1);

        tester.drag({200.0f, 125.0f}, {200.0f, 125.0f});
        REQUIRE(list.getSelected());
        CHECK(list.getSelected()->getId() == 2);

        tester.turnWheel({200.0f, 150.0f}, -1000.0f);
        const std::vector<ui::TreeItem*> bottom = list.getVisibleItems();
        REQUIRE(!bottom.empty());
        CHECK(bottom.front()->getId() > k_count / 2);
        CHECK(bottom.back()->getId() == k_count - 1);

        const auto isVisible = [&list](uint64_t id) { return std::ranges::any_of(list.getVisibleItems(), [id](const ui::TreeItem* item) { return item->getId() == id; }); };

        list.setSelected(&list.getItem(30));
        tester.update();
        CHECK(isVisible(30));

        list.setRowHeight(k_rowHeight * 3.0f);
        tester.update();
        CHECK(isVisible(30));

        list.setFilter([](const ui::TreeItem& item) { return item.getId() == 41; });
        tester.update();
        REQUIRE(list.getVisibleItems().size() == 1);
        CHECK(list.getVisibleItems().front()->getId() == 41);

        list.clear();
        CHECK(list.getVisibleItems().empty());
    }

    TEST_CASE("Pictures in the ui: smaller copies keep the size and the color")
    {
        constexpr uint32_t k_width = 8;
        constexpr uint32_t k_height = 3;
        constexpr size_t k_allPixels = 8 * 3 + 4 * 1 + 2 * 1 + 1;

        for(int value = 0; value < 256; ++value)
        {
            CAPTURE(value);
            const std::array<uint8_t, 4> color{static_cast<uint8_t>(value), static_cast<uint8_t>(255 - value), static_cast<uint8_t>(value / 2), 255};
            std::vector<uint8_t> pixels;

            for(uint32_t i = 0; i < k_width * k_height; ++i)
                pixels.insert(pixels.end(), color.begin(), color.end());

            const auto bitmap = ui::Bitmap::create(k_width, k_height, std::move(pixels));
            REQUIRE(bitmap);
            CHECK(bitmap->getMipLevels() == 4);

            const std::vector<uint8_t> levels = bitmap->makeMipmaps();
            REQUIRE(levels.size() == k_allPixels * 4);
            bool isSame = true;

            for(size_t i = 0; i < levels.size(); ++i)
                isSame &= levels[i] == color[i % 4];

            CHECK(isSame);
        }
    }

    TEST_CASE("Pictures in the ui: smaller copies mix light, and holes add no color")
    {
        const auto mix = [](std::array<uint8_t, 4> first, std::array<uint8_t, 4> second)
        {
            std::vector<uint8_t> pixels(first.begin(), first.end());
            pixels.insert(pixels.end(), second.begin(), second.end());

            const std::vector<uint8_t> levels = ui::Bitmap::create(2, 1, std::move(pixels))->makeMipmaps();
            REQUIRE(levels.size() == 12);
            return std::array<uint8_t, 4>{levels[8], levels[9], levels[10], levels[11]};
        };

        CHECK(mix({0, 0, 0, 255}, {255, 255, 255, 255}) == std::array<uint8_t, 4>{188, 188, 188, 255});
        CHECK(mix({255, 0, 0, 0}, {0, 0, 255, 255}) == std::array<uint8_t, 4>{0, 0, 255, 128});
        CHECK(mix({200, 100, 50, 0}, {200, 100, 50, 0}) == std::array<uint8_t, 4>{200, 100, 50, 0});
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

    struct WireTester
    {
        static constexpr math::Vec2 k_color{100.0f, 190.0f};
        static constexpr math::Vec2 k_alpha{100.0f, 214.0f};
        static constexpr math::Vec2 k_base{250.0f, 190.0f};
        static constexpr math::Vec2 k_glow{250.0f, 214.0f};
        static constexpr math::Vec2 k_result{380.0f, 190.0f};
        static constexpr math::Vec2 k_nothing{180.0f, 60.0f};

        WireTester()
        {
            texture.setPosition({-230.0f, 0.0f});
            surface.setPosition({50.0f, 0.0f});
            nodes.setWiresEditable(true);
        }

        UiTester tester;
        ui::NodeView& nodes{tester.add<ui::NodeView>()};
        ui::NodeBox& texture{nodes.addBox("Texture")};
        ui::NodeBox& surface{nodes.addBox("Surface")};
        ui::NodePin& color{texture.addOutput("Color")};
        ui::NodePin& alpha{texture.addOutput("Alpha")};
        ui::NodePin& base{surface.addInput("Base color")};
        ui::NodePin& glow{surface.addInput("Glow")};
        ui::NodePin& result{surface.addOutput("Result")};
    };

    TEST_CASE("Nodes: a wire can be pulled from both ends")
    {
        WireTester wires;

        wires.tester.drag(WireTester::k_color, WireTester::k_glow + 5.0f);
        CHECK(wires.nodes.isJoined(wires.color));
        CHECK(wires.nodes.isJoined(wires.glow));
        CHECK_FALSE(wires.nodes.isJoined(wires.base));

        wires.tester.drag(WireTester::k_base - 5.0f, WireTester::k_alpha);
        CHECK(wires.nodes.isJoined(wires.alpha));
        CHECK(wires.nodes.isJoined(wires.base));

        wires.tester.drag(WireTester::k_base, WireTester::k_nothing);
        CHECK_FALSE(wires.nodes.isJoined(wires.alpha));
        CHECK_FALSE(wires.nodes.isJoined(wires.base));

        CHECK(wires.texture.getPosition() == math::Vec2(-230.0f, 0.0f));
        CHECK(wires.surface.getPosition() == math::Vec2(50.0f, 0.0f));
        CHECK(wires.nodes.getSelected() == nullptr);
    }

    TEST_CASE("Nodes: a wire that is being pulled is gone with its box")
    {
        WireTester wires;

        wires.tester.press(WireTester::k_color);
        wires.nodes.removeBox(wires.texture);
        wires.tester.release(WireTester::k_base);
        CHECK_FALSE(wires.nodes.isJoined(wires.base));
    }

    TEST_CASE("Nodes: an input has one wire, which can be moved or pulled off")
    {
        WireTester wires;
        wires.nodes.connect(wires.color, wires.base);

        wires.tester.drag(WireTester::k_alpha, WireTester::k_base);
        CHECK(wires.nodes.isJoined(wires.alpha));
        CHECK_FALSE(wires.nodes.isJoined(wires.color));

        wires.tester.drag(WireTester::k_base, WireTester::k_base);
        CHECK(wires.nodes.isJoined(wires.base));

        wires.tester.drag(WireTester::k_base, WireTester::k_glow);
        CHECK_FALSE(wires.nodes.isJoined(wires.base));
        CHECK(wires.nodes.isJoined(wires.glow));
        CHECK(wires.nodes.isJoined(wires.alpha));

        wires.tester.drag(WireTester::k_glow, WireTester::k_nothing);
        CHECK_FALSE(wires.nodes.isJoined(wires.glow));
        CHECK_FALSE(wires.nodes.isJoined(wires.alpha));
    }

    TEST_CASE("Nodes: wires that make no sense are not made")
    {
        WireTester wires;

        SUBCASE("output to output")
        {
            wires.tester.drag(WireTester::k_color, WireTester::k_result);
        }

        SUBCASE("a box to itself")
        {
            wires.tester.drag(WireTester::k_result, WireTester::k_base);
        }

        SUBCASE("a pin that is off")
        {
            wires.base.setEnabled(false);
            wires.tester.drag(WireTester::k_color, WireTester::k_base);
        }

        SUBCASE("a pin under another box")
        {
            wires.nodes.addBox("Upper").setPosition({20.0f, 20.0f});
            wires.tester.drag(WireTester::k_color, WireTester::k_base);
        }

        SUBCASE("outside of the view")
        {
            wires.surface.setPosition({250.0f, 0.0f});
            wires.tester.drag(WireTester::k_color, WireTester::k_base + math::Vec2(200.0f, 0.0f));
        }

        for(const ui::NodePin* pin : {&wires.color, &wires.alpha, &wires.base, &wires.glow, &wires.result})
            CHECK_FALSE(wires.nodes.isJoined(*pin));
    }

    TEST_CASE("Nodes: locked wires stay, a drag on a pin moves the box")
    {
        WireTester wires;
        wires.nodes.connect(wires.color, wires.base);
        wires.nodes.setWiresEditable(false);

        wires.tester.drag(WireTester::k_base + math::Vec2(3.0f, 0.0f), WireTester::k_base + math::Vec2(13.0f, 0.0f));
        CHECK(wires.nodes.isJoined(wires.base));
        CHECK(wires.surface.getPosition() == math::Vec2(60.0f, 0.0f));
    }

    TEST_CASE("Nodes: wires can be pulled in a small view, the nearest pin counts")
    {
        constexpr math::Vec2 k_center(200.0f, 150.0f);
        constexpr math::Vec2 k_beside(0.0f, 1.0f);

        for(const float turns : {-5.0f, -100.0f})
        {
            WireTester wires;
            wires.tester.turnWheel(k_center, turns);
            const float zoom = wires.nodes.getZoom();
            REQUIRE(zoom < 1.0f);

            const auto toView = [&](math::Vec2 point) { return k_center + (point - k_center) * zoom + k_beside; };
            wires.tester.drag(toView(WireTester::k_color), toView(WireTester::k_base));
            CHECK(wires.nodes.isJoined(wires.color));
            CHECK(wires.nodes.isJoined(wires.base));
            CHECK_FALSE(wires.nodes.isJoined(wires.alpha));
            CHECK_FALSE(wires.nodes.isJoined(wires.glow));
        }
    }

    TEST_CASE("Nodes: a pulled wire is reported once, when it is let go")
    {
        WireTester wires;
        std::vector<ui::WireMove> moves;
        wires.nodes.onWireMoved = [&moves](const ui::WireMove& move) { moves.push_back(move); };

        const auto check = [&](const ui::NodePin* output, const ui::NodePin* oldInput, const ui::NodePin* newInput)
        {
            REQUIRE(moves.size() == 1);
            CHECK(moves.front().output == output);
            CHECK(moves.front().oldInput == oldInput);
            CHECK(moves.front().newInput == newInput);
            moves.clear();
        };

        wires.tester.press(WireTester::k_color);
        CHECK(moves.empty());
        wires.tester.release(WireTester::k_base);
        check(&wires.color, nullptr, &wires.base);

        wires.tester.drag(WireTester::k_base, WireTester::k_glow);
        check(&wires.color, &wires.base, &wires.glow);

        wires.tester.drag(WireTester::k_base, WireTester::k_alpha);
        check(&wires.alpha, nullptr, &wires.base);

        wires.tester.drag(WireTester::k_glow, WireTester::k_nothing);
        check(&wires.color, &wires.glow, nullptr);

        wires.tester.drag(WireTester::k_base, WireTester::k_base);
        wires.tester.drag(WireTester::k_color, WireTester::k_nothing);
        CHECK(moves.size() <= 1);
        CHECK(std::ranges::all_of(moves, [](const ui::WireMove& move) { return !move.oldInput && !move.newInput; }));
    }

    TEST_CASE("Nodes: a wire that does not fit goes back to where it was")
    {
        WireTester wires;
        wires.nodes.connect(wires.color, wires.base);

        size_t moveCount = 0;
        std::vector<const ui::NodePin*> asked;
        wires.nodes.onWireMoved = [&moveCount](const ui::WireMove&) { ++moveCount; };
        wires.nodes.findProblem = [&](const ui::NodePin& output, const ui::NodePin& input)
        {
            asked = {&output, &input};
            return &input == &wires.glow ? std::string("No") : std::string();
        };

        wires.tester.drag(WireTester::k_base, WireTester::k_glow);
        CHECK(asked == std::vector<const ui::NodePin*>{&wires.color, &wires.glow});
        CHECK(wires.nodes.isJoined(wires.base));
        CHECK_FALSE(wires.nodes.isJoined(wires.glow));

        wires.tester.drag(WireTester::k_glow, WireTester::k_alpha);
        CHECK(asked == std::vector<const ui::NodePin*>{&wires.alpha, &wires.glow});
        CHECK_FALSE(wires.nodes.isJoined(wires.alpha));
        CHECK(moveCount == 0);

        wires.tester.drag(WireTester::k_alpha, WireTester::k_base);
        CHECK(wires.nodes.isJoined(wires.alpha));
        CHECK(moveCount == 1);
    }

    TEST_CASE("Nodes: a moved box is reported when it is let go, a click is not")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");

        std::vector<const ui::NodeBox*> moved;
        nodes.onBoxMoved = [&moved](const ui::NodeBox& other) { moved.push_back(&other); };

        tester.press({210.0f, 160.0f});
        CHECK(nodes.getDragged() == &box);
        tester.release({210.0f, 160.0f});
        CHECK(moved.empty());
        CHECK(nodes.getDragged() == nullptr);

        tester.drag({10.0f, 10.0f}, {30.0f, 10.0f});
        CHECK(moved.empty());

        tester.drag({230.0f, 160.0f}, {250.0f, 160.0f});
        CHECK(moved == std::vector<const ui::NodeBox*>{&box});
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

    TEST_CASE("Nodes: the left button moves a box, the held wheel moves the view")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");

        tester.drag({210.0f, 160.0f}, {240.0f, 180.0f});
        CHECK(box.getPosition() == math::Vec2(30.0f, 20.0f));
        CHECK(nodes.getSelected() == &box);

        const math::Vec2 corner = nodes.toPlace({0.0f, 0.0f});
        tester.drag({10.0f, 10.0f}, {60.0f, 10.0f});
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner);
        CHECK(nodes.getSelected() == nullptr);

        tester.drag({10.0f, 10.0f}, {60.0f, 10.0f}, MouseButton::Middle);
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner - math::Vec2(50.0f, 0.0f));

        tester.move({200.0f, 10.0f});
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner - math::Vec2(50.0f, 0.0f));

        tester.drag({380.0f, 175.0f}, {380.0f, 195.0f}, MouseButton::Middle);
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner - math::Vec2(50.0f, 20.0f));
        CHECK(box.getPosition() == math::Vec2(30.0f, 20.0f));
        CHECK(nodes.getSelected() == nullptr);

        tester.drag({380.0f, 195.0f}, {390.0f, 195.0f});
        CHECK(box.getPosition() == math::Vec2(40.0f, 20.0f));

        tester.turnWheel({200.0f, 10.0f}, -1.0f);
        CHECK(nodes.getZoom() < 1.0f);

        nodes.showAll();
        tester.drag({200.0f, 150.0f}, {200.0f, 155.0f});
        CHECK(box.getPosition() == math::Vec2(40.0f, 25.0f));
    }

    TEST_CASE("Nodes: only one mouse button does something at a time")
    {
        constexpr math::Vec2 k_title(210.0f, 160.0f);

        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        const math::Vec2 corner = nodes.toPlace({0.0f, 0.0f});

        tester.press(k_title, MouseButton::Middle);
        tester.drag(k_title, k_title + 20.0f);
        CHECK(box.getPosition() == math::Vec2(0.0f));
        CHECK(nodes.getSelected() == nullptr);
        tester.release(k_title, MouseButton::Middle);
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner);

        tester.press(k_title);
        tester.drag(k_title, k_title + 20.0f, MouseButton::Middle);
        CHECK(nodes.toPlace({0.0f, 0.0f}) == corner);
        tester.release(k_title + 20.0f);
        CHECK(box.getPosition() == math::Vec2(20.0f));
    }

    struct NumberTester
    {
        static constexpr math::Vec2 k_number{316.0f, 190.0f};
        static constexpr math::Vec2 k_far{1000.0f, 0.0f};

        NumberTester()
        {
            box.setWidth(130.0f);
            pin.setNumber({.value = 0.5f, .speed = 0.01f});
            nodes.onNumberChanged = [this](const ui::NodePin& changed, float number)
            {
                CHECK(&changed == &pin);
                numbers.push_back(number);
            };
        }

        void dragBy(float distance)
        {
            tester.press(k_number);
            tester.move(k_number + math::Vec2(5.0f, 0.0f));
            tester.move(k_number + math::Vec2(5.0f + distance, 0.0f));
        }

        void type(std::u32string_view text)
        {
            tester.drag(k_number, k_number);
            tester.type(text);
        }

        UiTester tester;
        ui::NodeView& nodes{tester.add<ui::NodeView>()};
        ui::NodeBox& box{nodes.addBox("Test")};
        ui::NodePin& pin{box.addInput("Roughness")};
        std::vector<float> numbers;
    };

    TEST_CASE("Nodes: a number is dragged sideways and its box stays")
    {
        NumberTester test;
        test.dragBy(10.0f);
        CHECK(test.numbers == std::vector<float>{0.6f});
        CHECK(test.pin.getValue() == "0.60");
        CHECK(test.nodes.getDragged() == nullptr);

        test.tester.move(NumberTester::k_number + math::Vec2(15.0f, 50.0f));
        CHECK(test.numbers.size() == 1);

        test.tester.move(NumberTester::k_number + NumberTester::k_far);
        CHECK(test.numbers.back() == 1.0f);
        test.tester.move(NumberTester::k_number - NumberTester::k_far);
        CHECK(test.numbers.back() == 0.0f);

        test.tester.release(NumberTester::k_number);
        const size_t count = test.numbers.size();
        test.tester.move(NumberTester::k_number + math::Vec2(5.0f, 0.0f));
        test.tester.type(U"0.25");
        test.tester.press(Key::Enter);
        CHECK(test.numbers.size() == count);
        CHECK(test.box.getPosition() == math::Vec2(0.0f));
        CHECK(test.nodes.getSelected() == &test.box);
    }

    TEST_CASE("Nodes: a dragged number has no more decimals than it shows")
    {
        NumberTester test;
        test.pin.setNumber({.value = 0.5f, .speed = 0.003f});
        test.dragBy(4.0f);
        CHECK(test.numbers == std::vector<float>{0.51f});
    }

    TEST_CASE("Nodes: a click on a number lets you type")
    {
        NumberTester test;

        SUBCASE("Enter keeps it")
        {
            test.type(U"0,25");
            CHECK(test.numbers.empty());
            test.tester.press(Key::Enter);
            CHECK(test.numbers == std::vector<float>{0.25f});
            CHECK(test.pin.getValue() == "0.25");

            test.tester.type(U"0.7");
            test.tester.press(Key::Enter);
            CHECK(test.numbers.size() == 1);
        }

        SUBCASE("the keys belong to the view again after Enter")
        {
            int removed = 0;
            test.nodes.addAction("Remove", {Key::Delete}).onTriggered = [&] { ++removed; };

            test.type(U"0.25");
            test.tester.press(Key::Delete);
            CHECK(removed == 0);
            test.tester.press(Key::Enter);
            test.tester.press(Key::Delete);
            CHECK(removed == 1);
        }

        SUBCASE("a click beside it keeps it")
        {
            test.type(U"0.25");
            test.tester.drag({10.0f, 10.0f}, {10.0f, 10.0f});
            CHECK(test.numbers == std::vector<float>{0.25f});
        }

        SUBCASE("Escape does not")
        {
            test.type(U"0.25");
            test.tester.press(Key::Escape);
            test.tester.drag({10.0f, 10.0f}, {10.0f, 10.0f});
            CHECK(test.numbers.empty());
            CHECK(test.pin.getValue() == "0.50");
        }

        SUBCASE("a number that is too large becomes the largest")
        {
            test.type(U"7");
            test.tester.press(Key::Enter);
            CHECK(test.numbers == std::vector<float>{1.0f});
        }

        SUBCASE("a hand that is not quite still clicks too")
        {
            const math::Vec2 beside = NumberTester::k_number + math::Vec2(2.0f, 0.0f);
            test.tester.press(NumberTester::k_number);
            test.tester.move(beside);
            test.tester.release(beside);
            test.tester.type(U"0.25");
            test.tester.press(Key::Enter);
            CHECK(test.numbers == std::vector<float>{0.25f});
        }

        SUBCASE("a number that is gone before the click ends can not be typed")
        {
            bool isRemoved = false;
            test.nodes.addAction("Remove", {Key::Delete}).onTriggered = [&] { isRemoved = true; };

            test.tester.press(NumberTester::k_number);
            test.pin.setValue({});
            test.tester.release(NumberTester::k_number);
            test.tester.press(Key::Delete);
            CHECK(isRemoved);
            CHECK(test.numbers.empty());
        }

        SUBCASE("words change nothing")
        {
            test.type(U"rough");
            test.tester.press(Key::Enter);
            CHECK(test.numbers.empty());
            CHECK(test.pin.getValue() == "0.50");
        }

        SUBCASE("moving and zooming the view do not end it")
        {
            test.type(U"0.25");
            test.tester.drag({10.0f, 10.0f}, {60.0f, 10.0f}, MouseButton::Middle);
            test.tester.turnWheel({10.0f, 10.0f}, -3.0f);
            CHECK(test.numbers.empty());
            test.tester.press(Key::Enter);
            CHECK(test.numbers == std::vector<float>{0.25f});
        }

        CHECK(test.box.getPosition() == math::Vec2(0.0f));
    }

    TEST_CASE("Nodes: a number that disappears while it is dragged comes back")
    {
        NumberTester test;
        test.nodes.onNumberChanged = [&test](const ui::NodePin&, float number)
        {
            test.numbers.push_back(number);

            if(number == 1.0f)
                test.pin.setValue({});
        };

        test.dragBy(100.0f);
        CHECK(test.numbers == std::vector<float>{1.0f});
        CHECK_FALSE(test.pin.getNumber());

        test.tester.move(NumberTester::k_number + math::Vec2(85.0f, 0.0f));
        CHECK(test.numbers.back() == 0.8f);
        CHECK(test.pin.getValue() == "0.80");

        test.tester.release(NumberTester::k_number + NumberTester::k_far);
        CHECK(test.numbers.back() == 1.0f);
        CHECK(test.pin.getValue().empty());

        const size_t count = test.numbers.size();
        test.tester.drag(NumberTester::k_number, NumberTester::k_number);
        test.tester.type(U"0.25");
        test.tester.press(Key::Enter);
        CHECK(test.numbers.size() == count);
    }

    TEST_CASE("Nodes: a number is gone with its box")
    {
        NumberTester test;

        SUBCASE("while the mouse is on it")
        {
            test.tester.move(NumberTester::k_number);
            CHECK_FALSE(test.nodes.getTooltip().empty());
            test.nodes.removeBox(test.box);
            CHECK(test.nodes.getTooltip().empty());
        }

        SUBCASE("while it is dragged")
        {
            test.dragBy(10.0f);
            test.nodes.removeBox(test.box);
            test.tester.move(NumberTester::k_number);
            test.tester.release(NumberTester::k_number);
            CHECK(test.numbers.size() == 1);
        }

        SUBCASE("while somebody types")
        {
            test.type(U"0.25");
            test.nodes.removeBox(test.box);
            test.tester.press(Key::Enter);
            test.tester.drag({10.0f, 10.0f}, {10.0f, 10.0f});
            CHECK(test.numbers.empty());
        }
    }

    TEST_CASE("Nodes: a number can be changed in a small view, a fixed text can not")
    {
        constexpr math::Vec2 k_center(200.0f, 150.0f);

        NumberTester test;
        test.tester.turnWheel(k_center, -5.0f);
        const math::Vec2 number = k_center + (NumberTester::k_number - k_center) * test.nodes.getZoom();
        const math::Vec2 right(10.0f, 0.0f);

        test.tester.drag(number, number);
        test.tester.type(U"0.25");
        test.tester.press(Key::Enter);
        CHECK(test.numbers == std::vector<float>{0.25f});
        CHECK(test.box.getPosition() == math::Vec2(0.0f));

        const math::Vec2 below = number + math::Vec2(0.0f, 7.0f);
        test.tester.drag(below, below + right);
        CHECK(test.numbers.size() == 1);
        CHECK(test.box.getPosition() == glm::round(right / test.nodes.getZoom()));

        test.box.setPosition({0.0f, 0.0f});
        test.pin.setValue("0.25");
        test.tester.drag(number, number + right);
        CHECK(test.numbers.size() == 1);
        CHECK(test.box.getPosition() == glm::round(right / test.nodes.getZoom()));
    }

    TEST_CASE("Nodes: a click on the color lets you choose one, a drag on it moves the box")
    {
        constexpr math::Vec2 k_swatch(436.0f, 140.0f);
        constexpr math::Vec2 k_inPicker(440.0f, 180.0f);
        constexpr math::Vec2 k_nothing(20.0f, 20.0f);
        constexpr ui::Color k_red{255, 0, 0, 255};

        UiTester tester;
        tester.resize({800.0f, 600.0f});
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& box = nodes.addBox("Test");
        box.addOutput("Color");
        box.setPosition({0.0f, -200.0f});
        box.setColor(k_red);

        std::vector<ui::Color> colors;
        nodes.onColorChanged = [&](const ui::NodeBox& changed, ui::Color color)
        {
            CHECK(&changed == &box);
            colors.push_back(color);
        };

        tester.drag(k_swatch, k_swatch);
        CHECK(colors.empty());
        CHECK(nodes.containsFocus());

        tester.drag(k_inPicker, k_inPicker);
        REQUIRE(colors.size() == 1);
        CHECK(colors.front() != k_red);
        CHECK(box.getColor() == colors.front());

        SUBCASE("a click beside it closes it")
        {
            tester.drag(k_nothing, k_nothing);
        }

        SUBCASE("moving the view closes it")
        {
            tester.drag(k_nothing, k_nothing, MouseButton::Middle);
        }

        SUBCASE("it is gone with its box")
        {
            nodes.removeBox(box);
            tester.update();
            tester.drag(k_inPicker + 40.0f, k_inPicker + 40.0f);
            CHECK(colors.size() == 1);
            return;
        }

        tester.drag(k_inPicker + 40.0f, k_inPicker + 40.0f);
        CHECK(colors.size() == 1);
        CHECK(box.getPosition() == math::Vec2(0.0f, -200.0f));

        tester.drag(k_swatch, k_swatch + 20.0f);
        CHECK(box.getPosition() == math::Vec2(20.0f, -180.0f));
        CHECK(colors.size() == 1);
    }

    TEST_CASE("Nodes: a pressed box comes to the front")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        ui::NodeBox& lower = nodes.addBox("Lower");
        ui::NodeBox& upper = nodes.addBox("Upper");
        upper.setPosition({40.0f, 0.0f});

        tester.drag({250.0f, 160.0f}, {250.0f, 166.0f});
        CHECK(lower.getPosition() == math::Vec2(0.0f, 0.0f));
        CHECK(upper.getPosition() == math::Vec2(40.0f, 6.0f));

        tester.drag({210.0f, 160.0f}, {210.0f, 165.0f});
        tester.drag({250.0f, 165.0f}, {250.0f, 170.0f});
        CHECK(lower.getPosition() == math::Vec2(0.0f, 10.0f));
        CHECK(upper.getPosition() == math::Vec2(40.0f, 6.0f));
    }

    struct RenameTester
    {
        static constexpr math::Vec2 k_title{230.0f, 164.0f};
        static constexpr math::Vec2 k_nothing{10.0f, 10.0f};

        RenameTester()
        {
            box.addOutput("Color");
            nodes.onRenamed = [this](const ui::NodeBox& renamed, const std::string& name)
            {
                CHECK(&renamed == &box);
                names.push_back(name);
            };
        }

        void doubleClick(math::Vec2 position)
        {
            tester.drag(position, position);
            tester.drag(position, position);
        }

        UiTester tester;
        ui::NodeView& nodes{tester.add<ui::NodeView>()};
        ui::NodeBox& box{nodes.addBox("Color")};
        std::vector<std::string> names;
    };

    TEST_CASE("Nodes: a double click on the title gives the box a name")
    {
        RenameTester test;

        SUBCASE("Enter keeps it")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.type(U"Fire color");
            CHECK(test.names.empty());
            test.tester.press(Key::Enter);
            CHECK(test.names == std::vector<std::string>{"Fire color"});
            CHECK(test.nodes.containsFocus());

            test.tester.type(U"more");
            test.tester.press(Key::Enter);
            CHECK(test.names.size() == 1);
        }

        SUBCASE("a click beside it keeps it")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.type(U"Fire color");
            test.tester.drag(RenameTester::k_nothing, RenameTester::k_nothing);
            CHECK(test.names == std::vector<std::string>{"Fire color"});
        }

        SUBCASE("Escape does not")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.type(U"Fire color");
            test.tester.press(Key::Escape);
            test.tester.drag(RenameTester::k_nothing, RenameTester::k_nothing);
            CHECK(test.names.empty());
        }

        SUBCASE("the same title is no name")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.press(Key::Enter);
            CHECK(test.names.empty());
        }

        SUBCASE("an empty title takes the name away")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.press(Key::Delete);
            test.tester.press(Key::Enter);
            CHECK(test.names == std::vector<std::string>{""});
        }

        SUBCASE("a key can start it too")
        {
            test.nodes.startRename(test.box);
            test.tester.type(U"Fire color");
            test.tester.press(Key::Enter);
            CHECK(test.names == std::vector<std::string>{"Fire color"});
        }

        SUBCASE("only on the title, and only when this box can have a name")
        {
            test.doubleClick(RenameTester::k_title + math::Vec2(0.0f, 40.0f));
            test.tester.type(U"Fire color");
            test.tester.press(Key::Enter);

            test.nodes.canRename = [](const ui::NodeBox&) { return false; };
            test.doubleClick(RenameTester::k_title);
            test.nodes.startRename(test.box);
            test.tester.type(U"Fire color");
            test.tester.press(Key::Enter);
            CHECK(test.names.empty());
        }

        SUBCASE("it is gone with its box")
        {
            test.doubleClick(RenameTester::k_title);
            test.tester.type(U"Fire color");
            test.nodes.removeBox(test.box);
            test.tester.press(Key::Enter);
            CHECK(test.names.empty());
            return;
        }

        CHECK(test.box.getPosition() == math::Vec2(0.0f));
    }

    TEST_CASE("Nodes: a hand that is not quite still moves no box")
    {
        RenameTester test;
        int moves = 0;
        test.nodes.onBoxMoved = [&moves](const ui::NodeBox&) { ++moves; };

        test.tester.drag(RenameTester::k_title, RenameTester::k_title + 2.0f);
        test.tester.press(RenameTester::k_title);
        test.tester.move(RenameTester::k_title + 30.0f);
        test.tester.release(RenameTester::k_title + 30.0f);
        CHECK(moves == 0);
        CHECK(test.box.getPosition() == math::Vec2(0.0f));

        test.tester.type(U"Fire color");
        test.tester.press(Key::Enter);
        CHECK(test.names == std::vector<std::string>{"Fire color"});
    }

    TEST_CASE("Property list: a text counts when somebody is done with it")
    {
        std::string value = "Fire";
        std::vector<std::string> changes;

        const auto change = [&](const std::string& text)
        {
            changes.push_back(text);
            value = text == "Smoke" ? "Smoke 2" : text;
        };

        UiTester tester;
        auto& list = tester.add<editor::PropertyList>(100.0f);
        list.addTextField("Name", "No name", [&] { return value; }, change);
        list.update();

        tester.press(Key::Tab);
        tester.type(U"Smoke");
        list.update();
        CHECK(changes.empty());

        SUBCASE("Enter keeps it and shows what really came out")
        {
            tester.press(Key::Enter);
            CHECK(changes == std::vector<std::string>{"Smoke"});

            tester.type(U"x");
            tester.press(Key::Enter);
            CHECK(changes == std::vector<std::string>{"Smoke", "Smoke 2x"});
        }

        SUBCASE("a value that somebody took back is not written again")
        {
            tester.press(Key::Enter);
            value = "Fire";
            list.update();
            list.requestFocus();
            CHECK(changes.size() == 1);
        }

        SUBCASE("leaving it keeps it")
        {
            list.requestFocus();
            CHECK(changes == std::vector<std::string>{"Smoke"});
        }

        SUBCASE("Escape does not")
        {
            tester.press(Key::Escape);
            list.requestFocus();
            CHECK(changes.empty());
        }
    }

    TEST_CASE("Property list: a value that was changed can be brought back")
    {
        constexpr math::Vec2 k_arrow{386.0f, 14.0f};
        bool isChanged = false;
        int resets = 0;

        UiTester tester;
        auto& list = tester.add<editor::PropertyList>(100.0f);
        list.addTextField("Name", "No name", [] { return std::string("Fire"); }, [](const std::string&) {})
            .canReset("Back to normal", [&] { return isChanged; }, [&] { ++resets; });

        list.update();
        tester.update();
        tester.press(k_arrow);
        tester.release(k_arrow);
        CHECK(resets == 0);

        isChanged = true;
        list.update();
        tester.update();
        tester.press(k_arrow);
        tester.release(k_arrow);
        CHECK(resets == 1);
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

    TEST_CASE("Nodes: an input stands below the picture, without one at the top")
    {
        UiTester tester;
        auto& nodes = tester.add<ui::NodeView>();
        nodes.setWiresEditable(true);

        ui::NodeBox& texture = nodes.addBox("Texture");
        texture.setPosition({50.0f, 0.0f});
        const ui::NodePin& place = texture.addInput("Place");

        ui::NodeBox& move = nodes.addBox("Move");
        move.setPosition({-230.0f, 0.0f});
        const ui::NodePin& output = move.addOutput("Place");
        nodes.onWireMoved = [&](const ui::WireMove& wire) { nodes.connect(*wire.output, *wire.newInput); };

        const float plain = nodes.getBoxSize(texture).y;
        tester.drag({100.0f, 190.0f}, {250.0f, 190.0f});
        CHECK(nodes.isJoined(place));
        nodes.clearWires();

        texture.setPicture(ui::NodePicture{nullptr, "water.png"});
        CHECK(nodes.getBoxSize(texture).y > plain);
        tester.drag({100.0f, 190.0f}, {250.0f, 190.0f});
        CHECK_FALSE(nodes.isJoined(place));
        tester.drag({100.0f, 190.0f}, {250.0f, 262.0f});
        CHECK(nodes.isJoined(place));
        CHECK(nodes.isJoined(output));
        nodes.clearWires();

        for(int i = 0; i < 4; ++i)
            texture.addOutput("Color");

        CHECK(nodes.getBoxSize(texture).y == ui::NodeView::getBoxHeight(4));
        texture.addOutput("Alpha");
        CHECK(nodes.getBoxSize(texture).y == ui::NodeView::getBoxHeight(5));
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

        tester.drag({400.0f, 300.0f}, {410.0f, 300.0f}, MouseButton::Middle);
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

    TEST_CASE("Texture view: nine copies fit into the view and all of them can be reached")
    {
        UiTester tester;
        auto& view = tester.add<ui::TextureView>();
        view.setTexture(3, {800.0f, 400.0f});

        view.setLook({.copies = 3});
        CHECK(view.getZoom() == doctest::Approx(368.0f / 2400.0f));
        checkSame(view.toPixel({200.0f, 150.0f}), {400.0f, 200.0f});
        checkSame(view.toPixel({16.0f, 150.0f}), {-800.0f, 200.0f});
        checkSame(view.toPixel({384.0f, 150.0f}), {1600.0f, 200.0f});

        tester.turnWheel({200.0f, 150.0f}, 3.0f);
        const float zoom = view.getZoom();
        view.setLook({.level = 1, .tiling = gpu::TextureTiling::Off, .copies = 3});
        CHECK(view.getZoom() == zoom);

        for(int i = 0; i < 100; ++i)
            tester.drag({10.0f, 10.0f}, {390.0f, 290.0f});

        checkSame(view.toPixel({200.0f, 150.0f}), {-800.0f, -400.0f});

        for(int i = 0; i < 100; ++i)
            tester.drag({390.0f, 290.0f}, {10.0f, 10.0f});

        checkSame(view.toPixel({200.0f, 150.0f}), {1600.0f, 800.0f});

        view.setLook({});
        CHECK(view.getZoom() == doctest::Approx(368.0f / 800.0f));
        checkSame(view.toPixel({200.0f, 150.0f}), {400.0f, 200.0f});
    }

    TEST_CASE("Texture view: the copies lie around the texture")
    {
        ui::Canvas canvas;
        canvas.drawTexture(3, {0.0f, 0.0f}, {300.0f, 300.0f}, ui::TextureLook{.copies = 3});
        canvas.drawTexture(3, {0.0f, 0.0f}, {300.0f, 300.0f}, ui::TextureLook{});

        const std::vector<ui::DrawQuad>& quads = canvas.getDrawData().quads;
        REQUIRE(quads.size() == 2);
        CHECK(quads[0].uvMin == math::Vec2(-1.0f));
        CHECK(quads[0].uvMax == math::Vec2(2.0f));
        CHECK(quads[1].uvMin == math::Vec2(0.0f));
        CHECK(quads[1].uvMax == math::Vec2(1.0f));
    }
} //namespace vlx::tests
