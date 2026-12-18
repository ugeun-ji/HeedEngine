#pragma once

#include <chrono>

namespace heed
{

class HTimer
{
public:
    HTimer() : Start(std::chrono::steady_clock::now()) {}

    double Seconds() const
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
    }

private:
    std::chrono::steady_clock::time_point Start;
};

} // namespace heed
