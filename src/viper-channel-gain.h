#pragma once
#include <algorithm>
#include <cmath>

namespace viper_channel_gain {
// IPC/preset units are hundredths of a dB. The rounded upper endpoint
// represents exactly 2.0 linear; the lower endpoint is exactly 0.01.
inline constexpr int minimum = -4000;
inline constexpr int maximum = 602;
inline float linear(int db100) {
    db100 = std::clamp(db100, minimum, maximum);
    if (db100 == maximum) return 2.0f;
    if (db100 == minimum) return 0.01f;
    if (db100 == 0) return 1.0f;
    return static_cast<float>(std::pow(10.0, db100 / 2000.0));
}
} // namespace viper_channel_gain
