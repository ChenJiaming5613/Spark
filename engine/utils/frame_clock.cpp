#include "frame_clock.h"

namespace spark::utils {

FrameClock::FrameClock(bool fixedStep)
    : m_fixedStep(fixedStep)
{
}

std::pair<double, double> FrameClock::Next()
{
    if(m_fixedStep)
    {
        const double delta   = m_frame == 0 ? 0.0 : 1.0 / 60.0;
        const double elapsed = static_cast<double>(m_frame) / 60.0;
        ++m_frame;
        return {delta, elapsed};
    }

    using Clock    = std::chrono::steady_clock;
    using Seconds  = std::chrono::duration<double>;
    const auto now = Clock::now();
    if(!m_first)
    {
        m_firstTime = now;
        m_previous  = now;
        m_first     = true;
    }
    const double delta   = Seconds(now - m_previous).count();
    const double elapsed = Seconds(now - m_firstTime).count();
    m_previous           = now;
    return {delta, elapsed};
}

}  // namespace spark::utils
