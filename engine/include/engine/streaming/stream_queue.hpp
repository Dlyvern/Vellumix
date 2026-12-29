#ifndef VLX_ENGINE_STREAMING_STREAM_QUEUE_HPP
#define VLX_ENGINE_STREAMING_STREAM_QUEUE_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace vlx::engine
{
    struct FilePlace
    {
        static constexpr uint64_t k_wholeFile = UINT64_MAX;

        std::filesystem::path path;
        uint64_t offset{0};
        uint64_t size{k_wholeFile};
    };

    enum class StreamRank
    {
        Objects,
        Light,
        Textures
    };

    struct StreamPriority
    {
        float distance{0.0f};
        StreamRank rank{StreamRank::Objects};

        bool isBefore(const StreamPriority& other) const;
    };

    class StreamJob
    {
    public:
        StreamJob(FilePlace place, const StreamPriority& priority);
        virtual ~StreamJob() = default;
        StreamJob(const StreamJob&) = delete;
        StreamJob& operator=(const StreamJob&) = delete;

        void run();
        bool isFinished() const;

    private:
        friend class StreamQueue;

        virtual void unpack(std::span<const std::byte> bytes) = 0;

        FilePlace m_place;
        StreamPriority m_priority;
        std::atomic<bool> m_finished{false};
    };

    class StreamQueue
    {
    public:
        void add(std::shared_ptr<StreamJob> job);
        void remove(const StreamJob& job);
        void clear();
        void setDistance(StreamJob& job, float distance);

        std::shared_ptr<StreamJob> takeNext();
        size_t getWaitingCount() const;

    private:
        mutable std::mutex m_mutex;
        std::vector<std::shared_ptr<StreamJob>> m_waiting;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_STREAMING_STREAM_QUEUE_HPP
