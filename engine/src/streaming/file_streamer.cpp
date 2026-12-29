#include "engine/streaming/file_streamer.hpp"

namespace vlx::engine
{
    FileStreamer::FileStreamer(uint32_t threadCount) : m_queue(std::make_shared<StreamQueue>()), m_threads(threadCount)
    {

    }

    FileStreamer::~FileStreamer()
    {
        m_queue->clear();
    }

    size_t FileStreamer::getWaitingCount() const
    {
        return m_queue->getWaitingCount();
    }

    void FileStreamer::start(std::shared_ptr<StreamJob> job)
    {
        m_queue->add(std::move(job));

        m_threads.submit([queue = m_queue]
        {
            if(const std::shared_ptr<StreamJob> next = queue->takeNext())
                next->run();
        });
    }
} //namespace vlx::engine
