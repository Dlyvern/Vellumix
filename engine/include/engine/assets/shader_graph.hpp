#ifndef VLX_ENGINE_ASSETS_SHADER_GRAPH_HPP
#define VLX_ENGINE_ASSETS_SHADER_GRAPH_HPP

#include "engine/assets/asset_reference.hpp"

#include "vellumix/math/math.hpp"

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace vlx::engine::assets
{
    using ShaderValue = std::variant<float, math::Vec3, AssetReference>;

    enum class ShaderNodeType
    {
        Surface,
        Texture,
        Color,
        Number,
        Multiply,
        Add,
        Mix,
        Time,
        MoveTexture,
        Noise,
        EdgeGlow
    };

    enum class SurfaceInput : uint32_t
    {
        BaseColor,
        Normal,
        Roughness,
        Metallic,
        Occlusion,
        Glow,
        Subsurface,
        CutOut,
        Opacity
    };

    enum class TextureInput : uint32_t
    {
        Place
    };

    enum class TextureOutput : uint32_t
    {
        Color,
        Red,
        Green,
        Blue,
        Alpha
    };

    enum class MoveTextureInput : uint32_t
    {
        Sideways,
        UpAndDown,
        Repeat
    };

    enum class ShaderValueType
    {
        Number,
        Color,
        Place
    };

    enum class TextureContent
    {
        Color,
        Normal,
        Numbers
    };

    enum class LineProblem
    {
        None,
        Unknown,
        Circle,
        ColorIntoNumber,
        NeedsPlace,
        PlaceIntoOther
    };

    struct NumberRange
    {
        float min{0.0f};
        float max{1.0f};

        bool operator==(const NumberRange&) const = default;
    };

    struct ShaderPin
    {
        std::string_view key;
        std::string_view name;
        std::optional<ShaderValueType> type;
        float normalValue{0.0f};
        std::optional<NumberRange> range;
        float dragSpeed{0.005f};

        bool hasNumber() const;
        NumberRange getRange() const;
    };

    struct ShaderNodeKind
    {
        ShaderNodeType type{ShaderNodeType::Surface};
        std::string_view key;
        std::string_view name;
        std::span<const ShaderPin> inputs;
        std::span<const ShaderPin> outputs;
        bool hasValue{false};
        bool canSwapInputs{false};

        static const ShaderNodeKind& get(ShaderNodeType type);
        static const ShaderNodeKind* find(std::string_view key);
    };

    struct ShaderNode
    {
        uint32_t id{0};
        ShaderNodeType type{ShaderNodeType::Surface};
        std::string name;
        math::Vec2 place{0.0f};
        math::Vec3 color{1.0f};
        float number{1.0f};
        std::optional<AssetReference> texture;
        TextureContent content{TextureContent::Color};
        std::map<uint32_t, float> inputNumbers;

        void setInputNumber(uint32_t input, float value);
        float getInputNumber(uint32_t input) const;

        bool accepts(const ShaderValue& value) const;
        void setValue(const ShaderValue& value);

        bool operator==(const ShaderNode&) const = default;
    };

    struct ShaderEnd
    {
        uint32_t node{0};
        uint32_t pin{0};

        auto operator<=>(const ShaderEnd&) const = default;
    };

    struct ShaderLine
    {
        ShaderEnd from;
        ShaderEnd to;

        bool operator==(const ShaderLine&) const = default;
    };

    class ShaderGraph
    {
    public:
        static constexpr uint32_t k_surface = 0;
        static constexpr float k_largestNumber = 100000.0f;

        ShaderGraph();

        uint32_t add(ShaderNode node);
        void remove(uint32_t id);
        void setName(uint32_t id, std::string_view name);
        void join(const ShaderLine& line);
        void cut(const ShaderEnd& input);

        ShaderNode* find(uint32_t id);
        const ShaderNode* find(uint32_t id) const;
        ShaderNode* findNamed(std::string_view name);
        const std::vector<ShaderNode>& getNodes() const;
        const std::vector<ShaderLine>& getLines() const;

        std::optional<ShaderEnd> findSource(const ShaderEnd& input) const;
        bool isJoined(SurfaceInput input) const;
        NumberRange findRange(const ShaderEnd& output) const;
        float findSmallestRepeat(uint32_t texture) const;
        std::optional<uint32_t> findCutOutTexture() const;
        LineProblem check(const ShaderLine& line) const;

        std::vector<uint32_t> sortUpTo(uint32_t id) const;
        std::unordered_map<uint32_t, ShaderValueType> findResults() const;
        ShaderValueType getType(const ShaderEnd& output) const;

        bool operator==(const ShaderGraph&) const = default;

    private:
        static ShaderValueType findType(const ShaderNode& node, uint32_t pin, const std::unordered_map<uint32_t, ShaderValueType>& results);
        std::string makeFreeName(uint32_t id, std::string_view name) const;

        std::vector<ShaderNode> m_nodes;
        std::vector<ShaderLine> m_lines;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHADER_GRAPH_HPP
