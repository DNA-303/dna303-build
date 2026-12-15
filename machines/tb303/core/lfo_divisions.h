#pragma once

#include <array>

namespace tb303::lfo {

struct Division {
    double beats;
    const char *label;
};

// One shared table for DSP timing and the front-panel readout.
inline constexpr std::array<Division, 16> divisions{{
    {16.0, "4 BARS"},
    {8.0, "2 BARS"},
    {4.0, "1 BAR"},
    {2.0, "1/2"},
    {3.0, "1/2."},
    {4.0 / 3.0, "1/2T"},
    {1.0, "1/4"},
    {1.5, "1/4."},
    {2.0 / 3.0, "1/4T"},
    {0.5, "1/8"},
    {0.75, "1/8."},
    {1.0 / 3.0, "1/8T"},
    {0.25, "1/16"},
    {0.375, "1/16."},
    {1.0 / 6.0, "1/16T"},
    {0.125, "1/32"}
}};

inline int divisionIndex(double normalizedRate)
{
    return static_cast<int>(normalizedRate * 15.0 + 0.5);
}

} // namespace tb303::lfo
