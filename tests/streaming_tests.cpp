#include "test_folder.hpp"

#include "engine/streaming/file_streamer.hpp"
#include "engine/streaming/stream_queue.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <latch>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::FileStreamer;
    using engine::StreamJob;
    using engine::StreamQueue;
    using engine::StreamRank;
    using engine::StreamRequest;

    struct LightBlock
    {
        std::array<char, 4> values{};
    };

    struct TextureLevel
    {
        std::vector<std::byte> pixels;
    };

    struct LevelCell
    {
        std::vector<std::string> objects;
    };

    class NamedJob : public StreamJob
    {
    public:
        NamedJob(std::string jobName, float distance, StreamRank rank) : StreamJob({}, {distance, rank}), name(std::move(jobName))
        {

        }

        std::string name;

    private:
        void unpack(std::span<const std::byte>) override
        {

        }
    };

    static std::string toText(std::span<const std::byte> bytes)
    {
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    static std::optional<std::string> unpackText(std::span<const std::byte> bytes)
    {
        return toText(bytes);
    }

    template<typename T>
    static std::optional<T> finish(StreamRequest<T>& request)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);

        while(!request.isReady() && std::chrono::steady_clock::now() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));

        REQUIRE(request.isReady());
        return request.take();
    }

    TEST_CASE("File streaming: the nearest piece comes first, at the same distance objects, then light, then textures")
    {
        StreamQueue queue;
        const auto moving = std::make_shared<NamedJob>("moving", 500.0f, StreamRank::Textures);
        const auto cancelled = std::make_shared<NamedJob>("cancelled", 0.0f, StreamRank::Objects);

        queue.add(std::make_shared<NamedJob>("far objects", 90.0f, StreamRank::Objects));
        queue.add(std::make_shared<NamedJob>("texture", 17.0f, StreamRank::Textures));
        queue.add(moving);
        queue.add(std::make_shared<NamedJob>("light", 20.0f, StreamRank::Light));
        queue.add(cancelled);
        queue.add(std::make_shared<NamedJob>("objects", 22.0f, StreamRank::Objects));
        queue.add(std::make_shared<NamedJob>("near light", 2.0f, StreamRank::Light));
        queue.add(std::make_shared<NamedJob>("nearest light", 1.0f, StreamRank::Light));

        queue.remove(*cancelled);
        queue.setDistance(*moving, 50.0f);
        CHECK(queue.getWaitingCount() == 7);

        std::vector<std::string> order;

        while(const std::shared_ptr<StreamJob> job = queue.takeNext())
            order.push_back(static_cast<const NamedJob&>(*job).name);

        CHECK(order == std::vector<std::string>{"nearest light", "near light", "objects", "light", "texture", "moving", "far objects"});
    }

    TEST_CASE("File streaming: light, textures and level cells load through the same streamer, each with its own unpack function")
    {
        const TestFolder folder;
        const std::filesystem::path light = folder.write("light", "4321");
        const std::filesystem::path texture = folder.write("texture", std::string(1000, 'a') + std::string(3000, 'b') + std::string(500, 'c'));
        const std::filesystem::path level = folder.write("level", "house,tree,lamp");

        FileStreamer streamer(3);

        StreamRequest<LightBlock> lightRequest = streamer.load<LightBlock>({light}, {5.0f, StreamRank::Light}, [](std::span<const std::byte> bytes)
        {
            LightBlock block;
            std::memcpy(block.values.data(), bytes.data(), block.values.size());
            std::ranges::sort(block.values);
            return std::optional(block);
        });

        StreamRequest<TextureLevel> textureRequest = streamer.load<TextureLevel>({texture, 1000, 3000}, {5.0f, StreamRank::Textures}, [](std::span<const std::byte> bytes)
        {
            return std::optional(TextureLevel{{bytes.begin(), bytes.end()}});
        });

        StreamRequest<LevelCell> levelRequest = streamer.load<LevelCell>({level}, {5.0f, StreamRank::Objects}, [](std::span<const std::byte> bytes)
        {
            LevelCell cell{{""}};

            for(const char letter : toText(bytes))
            {
                if(letter == ',')
                    cell.objects.emplace_back();
                else
                    cell.objects.back() += letter;
            }

            return std::optional(std::move(cell));
        });

        CHECK(finish(lightRequest)->values == std::array{'1', '2', '3', '4'});
        CHECK(finish(levelRequest)->objects == std::vector<std::string>{"house", "tree", "lamp"});

        const std::optional<TextureLevel> pixels = finish(textureRequest);
        REQUIRE(pixels);
        CHECK(pixels->pixels.size() == 3000);
        CHECK(std::ranges::all_of(pixels->pixels, [](std::byte pixel) { return pixel == std::byte{'b'}; }));
        CHECK_FALSE(textureRequest.isActive());
    }

    TEST_CASE("File streaming: who lets go of a request is never served, and a waiting request can become more important")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.write("file", "content");

        std::latch threadIsBusy(1);
        std::latch goOn(1);
        std::atomic<int> next{0};
        std::atomic<bool> unpackedCancelled{false};

        FileStreamer streamer(1);

        StreamRequest<int> blocker = streamer.load<int>({file}, {0.0f}, [&](std::span<const std::byte>)
        {
            threadIsBusy.count_down();
            goOn.wait();
            return std::optional(0);
        });

        threadIsBusy.wait();

        const auto takeNumber = [&next](std::span<const std::byte>) { return std::optional(++next); };
        const auto neverUnpack = [&unpackedCancelled](std::span<const std::byte>)
        {
            unpackedCancelled = true;
            return std::optional(-1);
        };

        StreamRequest<int> near = streamer.load<int>({file}, {10.0f}, takeNumber);
        StreamRequest<int> far = streamer.load<int>({file}, {900.0f}, takeNumber);
        StreamRequest<int> becomesNear = streamer.load<int>({file}, {500.0f}, takeNumber);
        StreamRequest<int> replaced = streamer.load<int>({file}, {1.0f}, neverUnpack);

        {
            const StreamRequest<int> dropped = streamer.load<int>({file}, {1.0f}, neverUnpack);
            CHECK(streamer.getWaitingCount() == 5);
        }

        replaced = {};
        CHECK(streamer.getWaitingCount() == 3);

        becomesNear.setDistance(0.0f);
        CHECK_FALSE(near.isReady());
        goOn.count_down();

        CHECK(finish(far) == 3);
        CHECK(finish(near) == 2);
        CHECK(finish(becomesNear) == 1);
        CHECK_FALSE(unpackedCancelled);
        CHECK(streamer.getWaitingCount() == 0);
    }

    TEST_CASE("File streaming: a missing file, a part that is not there and damaged content give nothing")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.write("file", "0123456789");
        FileStreamer streamer(2);

        StreamRequest<std::string> missing = streamer.load<std::string>({folder.getPath() / "missing"}, {}, unpackText);
        StreamRequest<std::string> tooLong = streamer.load<std::string>({file, 5, 6}, {}, unpackText);
        StreamRequest<std::string> behindEnd = streamer.load<std::string>({file, 11}, {}, unpackText);
        StreamRequest<std::string> damaged = streamer.load<std::string>({file}, {}, [](std::span<const std::byte>) { return std::optional<std::string>(); });
        StreamRequest<std::string> rest = streamer.load<std::string>({file, 7}, {}, unpackText);

        CHECK_FALSE(finish(missing));
        CHECK_FALSE(finish(tooLong));
        CHECK_FALSE(finish(behindEnd));
        CHECK_FALSE(finish(damaged));
        CHECK(finish(rest) == "789");
    }
} //namespace vlx::tests
