// Verify upstream native stereo scaling at low levels (below limiting).
#include "viperdsp_compat.h"
#include "viper/ViPER.h"
#include "viper-channel-gain.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
void require(bool pass, const char* message) {
    if (!pass) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void near(float actual, float expected) {
    require(std::isfinite(actual) && std::abs(actual - expected) < 0.0001f,
            "incorrect native channel gain");
}
void check(unsigned rate, unsigned frames) {
    ViPER dsp;
    dsp.SetSamplingRate(rate);
    dsp.ResetAllEffects();
    viper::MasterLimiterParams params{};
    params.threshold = 0.8f;
    params.output_volume = 1.f;
    params.channel_pan = 0.f;
    const auto evaluate = [&](float leftExpected, float rightExpected) {
        dsp.ApplyMasterLimiter(params);
        // Allow the existing 256-frame limiter delay to drain.
        std::vector<float> samples(frames * 2);
        for (int block = 0; block < 8; ++block) {
            for (unsigned i = 0; i < frames; ++i) {
                samples[i * 2] = 0.04f;
                samples[i * 2 + 1] = -0.02f;
            }
            dsp.Process(samples, frames);
        }
        for (unsigned i = 0; i < frames; ++i) {
            near(samples[i * 2], leftExpected);
            near(samples[i * 2 + 1], rightExpected);
        }
    };
    evaluate(0.04f, -0.02f);
    params.left_gain = viper_channel_gain::linear(602);
    params.right_gain = viper_channel_gain::linear(-600);
    evaluate(0.08f, -0.02f * params.right_gain);
    params.channel_pan = 0.5f;
    params.output_volume = 0.5f;
    evaluate(0.02f, -0.01f * params.right_gain);
    params.channel_pan = 0.f;
    params.output_volume = 1.f;
    params.left_gain = viper_channel_gain::linear(-4000);
    params.right_gain = viper_channel_gain::linear(602);
    evaluate(0.04f * 0.01f, -0.04f);
    params.left_gain = params.right_gain = 1.f;
    evaluate(0.04f, -0.02f);
}
}
int main() {
    require(viper_channel_gain::linear(0) == 1.f, "unity");
    require(viper_channel_gain::linear(-5000) == 0.01f, "lower bound");
    require(viper_channel_gain::linear(700) == 2.f, "upper bound");
    using namespace viper_channel_gain;
    require(toSlider(0) == sliderUnity && fromSlider(sliderUnity) == 0, "center unity");
    require(toSlider(minimum) == sliderMinimum && toSlider(maximum) == sliderMaximum, "linear endpoints");
    require(std::abs((sliderUnity - sliderMinimum) / double(sliderMaximum - sliderMinimum) - 0.5) < 0.003,
            "100% visually centered on linear range");
    for (int db = minimum; db <= maximum; ++db)
        require(fromSlider(toSlider(db)) == db, "exact dB entry survives linear slider mapping");
    for (unsigned rate : {44100u, 48000u, 96000u})
        for (unsigned frames : {193u, 512u}) check(rate, frames);
    std::puts("PASS: native independent stereo gain, unity/reset, bounds, pan and output gain");
}
