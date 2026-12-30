#ifndef VLX_TESTS_WAIT_FOR_HPP
#define VLX_TESTS_WAIT_FOR_HPP

#include <chrono>
#include <functional>
#include <thread>

namespace vlx::tests
{
    inline bool waitFor(const std::function<bool()>& condition)
    {
        constexpr std::chrono::seconds k_longest{60};
        const auto start = std::chrono::steady_clock::now();

        while(!condition())
        {
            if(std::chrono::steady_clock::now() - start > k_longest)
                return false;

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return true;
    }
} //namespace vlx::tests

#endif //VLX_TESTS_WAIT_FOR_HPP
