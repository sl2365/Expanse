#pragma once
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// JUCE already energy-normalises the edited IR at kernel preparation.
// Recalibrate the resulting wet signal without changing the IR or the live
// character effects. One linked gain preserves the stereo image. This is a
// wet-branch safeguard, not a final-output limiter; MIX and OUT remain free.
template<bool calibrate = true> class WetLevel
{
public:
    static constexpr float wetGain = calibrate ? 2.0f : 1.0f;
    static constexpr float ceiling = 0.78f;
    void prepare(double rate) noexcept
    {
        recovery = -std::expm1(-1.0 / (0.120 * std::max(1.0, rate)));
        reset();
    }
    void reset() noexcept { gain = wetGain; }
    void process(float& left, float& right) noexcept
    {
        if (!std::isfinite(left)) left = 0.0f;
        if (!std::isfinite(right)) right = 0.0f;
        const float peak = std::max(std::abs(left), std::abs(right));
        // Calculate the safe gain before multiplication (also avoids overflow
        // for exceptionally large but finite samples).
        const double safe = peak > ceiling / wetGain ? static_cast<double>(ceiling) / peak : wetGain;
        gain = std::min(safe, gain + (wetGain - gain) * recovery);
        left = static_cast<float>(left * gain);
        right = static_cast<float>(right * gain);
    }
private:
    double gain = wetGain, recovery = 0.0;
};
using ConvolutionLevel = WetLevel<true>;
// Final wet playback gain is deliberately outside the feedback and peak guards.
// Preserve headroom rather than silently cancel the calibration with a limiter.
inline constexpr float wetPlaybackGain = 1.584893192f; // 4 dB
inline void calibrateWetPlayback(float& left, float& right) noexcept
{
    left = std::isfinite(left) ? left * wetPlaybackGain : 0.0f;
    right = std::isfinite(right) ? right * wetPlaybackGain : 0.0f;
}
struct MixGains { float dry, wet; };
inline MixGains equalPowerMix(float mix) noexcept
{
    mix = std::clamp(mix, 0.0f, 1.0f);
    // Constant power for uncorrelated dry/wet audio; exact unity at endpoints.
    return {std::sqrt(1.0f - mix), std::sqrt(mix)};
}
}
