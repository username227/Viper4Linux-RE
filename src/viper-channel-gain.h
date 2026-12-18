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
// GUI slider uses a *linear* percentage axis, not a logarithmic dB axis.
// One slider unit is 0.001 percentage point; the fine internal resolution
// guarantees that every supported 0.01-dB entry round-trips without loss.
inline constexpr int sliderMinimum = 1000;   // 1%
inline constexpr int sliderUnity = 100000;   // 100%
inline constexpr int sliderMaximum = 200000; // 200%
inline int toSlider(int db100) {
    return std::clamp(static_cast<int>(std::lround(linear(db100) * sliderUnity)),
                      sliderMinimum, sliderMaximum);
}
inline int fromSlider(int position) {
    position = std::clamp(position, sliderMinimum, sliderMaximum);
    if (position == sliderMinimum) return minimum;
    if (position == sliderMaximum) return maximum;
    if (position == sliderUnity) return 0;
    return std::clamp(static_cast<int>(std::lround(
        2000.0 * std::log10(static_cast<double>(position) / sliderUnity))),
        minimum, maximum);
}
} // namespace viper_channel_gain
