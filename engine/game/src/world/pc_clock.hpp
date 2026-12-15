#pragma once

#include "../legacy/limits.hpp"

namespace aoe::pc {

// The original time-limit menu pairs 3,000 years with 25 minutes and
// 9,000 with 75. This is a simulation calibration inferred from those
// labels, not a measurement of wall time at any particular PC speed.
inline constexpr unsigned years_per_second = 2;
static_assert(DEFAULT_TICKS_PER_SECOND % years_per_second == 0);
inline constexpr unsigned ticks_per_year = DEFAULT_TICKS_PER_SECOND / years_per_second;

// Microsoft manual, Standard victory: defend a completed Wonder for 2,000 years.
inline constexpr unsigned wonder_years = 2000;
inline constexpr unsigned wonder_duration = wonder_years * ticks_per_year;

} // namespace aoe::pc
