#include "engine/events/events.hpp"

namespace vlx::engine
{
    Connection::Connection(std::shared_ptr<detail::EventListener> listener)
        : m_listener(std::move(listener))
    {
    }

    Connection::~Connection()
    {
        disconnect();
    }

    Connection::Connection(Connection&& other) noexcept
        : m_listener(std::move(other.m_listener))
    {
    }

    Connection& Connection::operator=(Connection&& other) noexcept
    {
        if(this != &other)
        {
            disconnect();
            m_listener = std::move(other.m_listener);
        }

        return *this;
    }

    void Connection::disconnect()
    {
        if(m_listener && m_listener->events)
            m_listener->events->disconnect(*m_listener);

        m_listener.reset();
    }

    bool Connection::isConnected() const
    {
        return m_listener && m_listener->events;
    }

    Events::~Events()
    {
        for(auto& [type, channel] : m_channels)
        {
            for(const auto& listener : channel->listeners)
            {
                listener->events = nullptr;
                listener->call = nullptr;
            }
        }
    }

    void Events::deliver()
    {
        if(m_delivering)
            return;

        if(m_hasDisconnected)
            removeDisconnected();

        if(m_order.empty())
            return;

        m_delivering = true;
        m_currentOrder.swap(m_order);

        for(auto& [type, channel] : m_channels)
            channel->begin();

        for(Channel* channel : m_currentOrder)
        {
            const void* event = channel->take();
            const size_t count = channel->listeners.size();

            for(size_t i = 0; i < count; ++i)
            {
                detail::EventListener* listener = channel->listeners[i].get();

                if(listener->events)
                    listener->call(event);
            }
        }

        for(auto& [type, channel] : m_channels)
            channel->end();

        m_currentOrder.clear();
        m_delivering = false;

        if(m_hasDisconnected)
            removeDisconnected();
    }

    void Events::disconnect(detail::EventListener& listener)
    {
        listener.events = nullptr;
        m_hasDisconnected = true;

        if(!m_delivering)
            listener.call = nullptr;
    }

    void Events::removeDisconnected()
    {
        for(auto& [type, channel] : m_channels)
        {
            std::erase_if(channel->listeners, [](const std::shared_ptr<detail::EventListener>& listener)
            {
                return listener->events == nullptr;
            });
        }

        m_hasDisconnected = false;
    }
} //namespace vlx::engine
