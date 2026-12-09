#pragma once

#include <chrono>
#include <cstdint>
#include <utility>

namespace spark::utils {

class FrameClock
{
public:
    explicit FrameClock(bool fixedStep);

    std::pair<double, double> Next();

private:
    bool                                  m_fixedStep = false;
    uint64_t                              m_frame     = 0;
    bool                                  m_first     = false;
    std::chrono::steady_clock::time_point m_firstTime{};
    std::chrono::steady_clock::time_point m_previous{};
};

}  // namespace spark::utils
