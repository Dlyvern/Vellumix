#ifndef VLX_ENGINE_EVENTS_EVENTS_HPP
#define VLX_ENGINE_EVENTS_EVENTS_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vlx::engine
{
    class Events;

    namespace detail
    {
        struct EventListener
        {
            Events* events{nullptr};
            std::function<void(const void*)> call;
        };
    } //namespace detail

    class Connection
    {
    public:
        Connection() = default;
        ~Connection();
        Connection(Connection&& other) noexcept;
        Connection& operator=(Connection&& other) noexcept;
        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;

        void disconnect();
        bool isConnected() const;

    private:
        friend class Events;

        explicit Connection(std::shared_ptr<detail::EventListener> listener);

        std::shared_ptr<detail::EventListener> m_listener;
    };

    class Events
    {
    public:
        Events() = default;
        ~Events();
        Events(const Events&) = delete;
        Events& operator=(const Events&) = delete;

        template<typename T, typename Fn> [[nodiscard]] Connection on(Fn&& listener);
        template<typename T> void send(T event);

        void deliver();

    private:
        friend class Connection;

        struct Channel
        {
            virtual ~Channel() = default;
            virtual void begin() = 0;
            virtual const void* take() = 0;
            virtual void end() = 0;

            std::vector<std::shared_ptr<detail::EventListener>> listeners;
        };

        template<typename T>
        struct TypedChannel : Channel
        {
            void begin() override;
            const void* take() override;
            void end() override;

            std::vector<T> queued;
            std::vector<T> current;
            size_t position{0};
        };

        template<typename T> TypedChannel<T>* findChannel();
        template<typename T> TypedChannel<T>& channel();

        void disconnect(detail::EventListener& listener);
        void removeDisconnected();

        std::unordered_map<std::type_index, std::unique_ptr<Channel>> m_channels;
        std::vector<Channel*> m_order;
        std::vector<Channel*> m_currentOrder;
        bool m_delivering{false};
        bool m_hasDisconnected{false};
    };

    template<typename T, typename Fn>
    Connection Events::on(Fn&& listener)
    {
        auto created = std::make_shared<detail::EventListener>();
        created->events = this;
        created->call = [listener = std::forward<Fn>(listener)](const void* event) mutable
        {
            listener(*static_cast<const T*>(event));
        };

        channel<T>().listeners.push_back(created);

        return Connection(std::move(created));
    }

    template<typename T>
    void Events::send(T event)
    {
        TypedChannel<T>* target = findChannel<T>();

        if(!target || target->listeners.empty())
            return;

        target->queued.push_back(std::move(event));
        m_order.push_back(target);
    }

    template<typename T>
    Events::TypedChannel<T>* Events::findChannel()
    {
        auto it = m_channels.find(std::type_index(typeid(T)));

        if(it == m_channels.end())
            return nullptr;

        return static_cast<TypedChannel<T>*>(it->second.get());
    }

    template<typename T>
    Events::TypedChannel<T>& Events::channel()
    {
        if(auto* existing = findChannel<T>())
            return *existing;

        auto created = std::make_unique<TypedChannel<T>>();
        auto& result = *created;
        m_channels.emplace(std::type_index(typeid(T)), std::move(created));

        return result;
    }

    template<typename T>
    void Events::TypedChannel<T>::begin()
    {
        current.swap(queued);
        position = 0;
    }

    template<typename T>
    const void* Events::TypedChannel<T>::take()
    {
        return &current[position++];
    }

    template<typename T>
    void Events::TypedChannel<T>::end()
    {
        current.clear();
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_EVENTS_EVENTS_HPP
