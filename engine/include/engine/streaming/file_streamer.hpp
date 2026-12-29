#ifndef VLX_ENGINE_STREAMING_FILE_STREAMER_HPP
#define VLX_ENGINE_STREAMING_FILE_STREAMER_HPP

#include "engine/streaming/stream_queue.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>

namespace vlx::engine
{
    template<typename T>
    using StreamUnpack = std::function<std::optional<T>(std::span<const std::byte> bytes)>;

    template<typename T>
    class StreamRequest
    {
    public:
        StreamRequest() = default;

        StreamRequest(StreamRequest&& other) noexcept : m_queue(std::move(other.m_queue)), m_job(std::move(other.m_job))
        {

        }

        StreamRequest& operator=(StreamRequest&& other) noexcept
        {
            if(this == &other)
                return *this;

            cancel();
            m_queue = std::move(other.m_queue);
            m_job = std::move(other.m_job);
            return *this;
        }

        ~StreamRequest()
        {
            cancel();
        }

        bool isActive() const
        {
            return m_job != nullptr;
        }

        bool isReady() const
        {
            return m_job && m_job->isFinished();
        }

        void setDistance(float distance)
        {
            if(m_job)
                m_queue->setDistance(*m_job, distance);
        }

        std::optional<T> take()
        {
            if(!isReady())
                return std::nullopt;

            m_queue.reset();
            return std::move(std::exchange(m_job, nullptr)->result);
        }

    private:
        friend class FileStreamer;

        struct Job : StreamJob
        {
            Job(FilePlace place, const StreamPriority& priority, StreamUnpack<T> unpackResult) : StreamJob(std::move(place), priority), unpackResult(std::move(unpackResult))
            {

            }

            void unpack(std::span<const std::byte> bytes) override
            {
                result = unpackResult(bytes);
            }

            StreamUnpack<T> unpackResult;
            std::optional<T> result;
        };

        StreamRequest(std::shared_ptr<StreamQueue> queue, std::shared_ptr<Job> job) : m_queue(std::move(queue)), m_job(std::move(job))
        {

        }

        void cancel()
        {
            if(m_job)
                m_queue->remove(*m_job);

            m_job.reset();
            m_queue.reset();
        }

        std::shared_ptr<StreamQueue> m_queue;
        std::shared_ptr<Job> m_job;
    };

    class FileStreamer
    {
    public:
        explicit FileStreamer(uint32_t threadCount = 4);
        ~FileStreamer();
        FileStreamer(const FileStreamer&) = delete;
        FileStreamer& operator=(const FileStreamer&) = delete;

        template<typename T>
        StreamRequest<T> load(FilePlace place, const StreamPriority& priority, StreamUnpack<T> unpack)
        {
            auto job = std::make_shared<typename StreamRequest<T>::Job>(std::move(place), priority, std::move(unpack));
            start(job);
            return StreamRequest<T>(m_queue, std::move(job));
        }

        size_t getWaitingCount() const;

    private:
        void start(std::shared_ptr<StreamJob> job);

        std::shared_ptr<StreamQueue> m_queue;
        core::ThreadPool m_threads;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_STREAMING_FILE_STREAMER_HPP
