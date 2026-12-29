#include "engine/streaming/stream_queue.hpp"

#include <algorithm>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        std::optional<std::vector<std::byte>> readBytes(const FilePlace& place)
        {
            std::ifstream stream(place.path, std::ios::binary);
            std::error_code error;
            const uint64_t fileSize = std::filesystem::file_size(place.path, error);

            if(!stream || error || place.offset > fileSize)
                return std::nullopt;

            const uint64_t rest = fileSize - place.offset;
            const uint64_t size = place.size == FilePlace::k_wholeFile ? rest : place.size;

            if(size > rest)
                return std::nullopt;

            std::vector<std::byte> bytes(static_cast<size_t>(size));
            stream.seekg(static_cast<std::streamoff>(place.offset));
            stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));

            return stream ? std::optional(std::move(bytes)) : std::nullopt;
        }
    } //namespace

    bool StreamPriority::isBefore(const StreamPriority& other) const
    {
        constexpr float k_stepsPerMetre = 1.0f / 8.0f;

        const auto step = static_cast<int64_t>(distance * k_stepsPerMetre);
        const auto otherStep = static_cast<int64_t>(other.distance * k_stepsPerMetre);

        if(step != otherStep)
            return step < otherStep;

        return rank != other.rank ? rank < other.rank : distance < other.distance;
    }

    StreamJob::StreamJob(FilePlace place, const StreamPriority& priority) : m_place(std::move(place)), m_priority(priority)
    {

    }

    void StreamJob::run()
    {
        if(const std::optional<std::vector<std::byte>> bytes = readBytes(m_place))
            unpack(*bytes);

        m_finished.store(true, std::memory_order_release);
    }

    bool StreamJob::isFinished() const
    {
        return m_finished.load(std::memory_order_acquire);
    }

    void StreamQueue::add(std::shared_ptr<StreamJob> job)
    {
        const std::lock_guard lock(m_mutex);
        m_waiting.push_back(std::move(job));
    }

    void StreamQueue::remove(const StreamJob& job)
    {
        const std::lock_guard lock(m_mutex);
        std::erase_if(m_waiting, [&job](const std::shared_ptr<StreamJob>& waiting) { return waiting.get() == &job; });
    }

    void StreamQueue::clear()
    {
        const std::lock_guard lock(m_mutex);
        m_waiting.clear();
    }

    void StreamQueue::setDistance(StreamJob& job, float distance)
    {
        const std::lock_guard lock(m_mutex);
        job.m_priority.distance = distance;
    }

    std::shared_ptr<StreamJob> StreamQueue::takeNext()
    {
        const std::lock_guard lock(m_mutex);
        const auto next = std::ranges::min_element(m_waiting, [](const std::shared_ptr<StreamJob>& a, const std::shared_ptr<StreamJob>& b) { return a->m_priority.isBefore(b->m_priority); });

        if(next == m_waiting.end())
            return nullptr;

        std::shared_ptr<StreamJob> job = std::move(*next);
        *next = std::move(m_waiting.back());
        m_waiting.pop_back();
        return job;
    }

    size_t StreamQueue::getWaitingCount() const
    {
        const std::lock_guard lock(m_mutex);
        return m_waiting.size();
    }
} //namespace vlx::engine
