#pragma once
#include "ExpanseReverbParameters.h"
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// Shared wet-output dynamics, driven by the selected detector input, never by feedback.
inline constexpr auto duckSourceId = "duckSource";
inline constexpr std::array<ParameterSpec, 4> duckParameters {{
    { "duckAmount", "Ducking Amount", "AMOUNT", "Maximum wet gain reduction. Zero disables ducking.", "dB", 0.0f, 24.0f, 0.1f, 0.0f, 12.0f, 1 },
    { "duckThreshold", "Ducking Threshold", "THRESH", "Selected source peak level above which wet gain is reduced.", "dB", -60.0f, 0.0f, 0.1f, -24.0f, -24.0f, 1 },
    { "duckAttack", "Ducking Attack", "ATTACK", "Time constant for reducing the wet gain.", "ms", 1.0f, 200.0f, 0.1f, 10.0f, 20.0f, 1 },
    { "duckRelease", "Ducking Release", "RELEASE", "Time constant for recovering the wet gain after the selected source becomes quieter.", "ms", 10.0f, 2000.0f, 1.0f, 250.0f, 250.0f, 0 }
}};
using DuckSettings = std::array<float, duckParameters.size()>;
inline constexpr DuckSettings defaultDuckSettings {{ 0.0f, -24.0f, 10.0f, 250.0f }};

class WetDucking
{
public:
    void prepare(double rate, DuckSettings settings = defaultDuckSettings) noexcept
    {
        sampleRate = std::isfinite(rate) ? std::max(1.0, rate) : 44100.0;
        offCoeff = coefficient(5.0f);
        configured = false;
        set(settings);
        reset();
    }
    void reset() noexcept { gain = 1.0f; }
    void set(DuckSettings settings) noexcept
    {
        for (std::size_t i = 0; i < settings.size(); ++i)
        {
            const auto& spec = duckParameters[i];
            settings[i] = std::isfinite(settings[i]) ? std::clamp(settings[i], spec.minimum, spec.maximum) : spec.initial;
        }
        if (configured && settings == controls) return;
        if (!configured || controls[0] != settings[0]) minimumGain = std::pow(10.0f, -settings[0] * 0.05f);
        if (!configured || controls[1] != settings[1]) threshold = std::pow(10.0f, settings[1] * 0.05f);
        if (!configured || controls[2] != settings[2]) attackCoeff = coefficient(settings[2]);
        if (!configured || controls[3] != settings[3]) releaseCoeff = coefficient(settings[3]);
        controls = settings;
        configured = true;
    }
    bool needsProcessing() const noexcept { return controls[0] > 0.0f || gain != 1.0f; }
    float reductionDb() const noexcept { return gain == 1.0 ? 0.0f : static_cast<float>(std::max(0.0, -20.0 * std::log10(gain))); }
    void apply(float dryL, float dryR, float& wetL, float& wetR) noexcept
    {
        if (!needsProcessing()) return; // exact bypass, no detector or multiplication
        float target = 1.0f;
        if (controls[0] > 0.0f)
        {
            const float peak = std::max(std::isfinite(dryL) ? std::abs(dryL) : 0.0f,
                                        std::isfinite(dryR) ? std::abs(dryR) : 0.0f);
            if (peak > threshold) target = std::max(minimumGain, threshold / peak);
        }
        const float coeff = controls[0] == 0.0f ? offCoeff : target < gain ? attackCoeff : releaseCoeff;
        gain += coeff * (target - gain);
        // Snap only when the *target* is unity, avoiding a permanently active near-unity state.
        if (target == 1.0f && gain > 0.99999f) gain = 1.0f;
        if (gain != 1.0) { const float applied = static_cast<float>(gain); wetL *= applied; wetR *= applied; }
    }
private:
    float coefficient(float ms) const noexcept
    { return static_cast<float>(-std::expm1(-1000.0 / (sampleRate * static_cast<double>(ms)))); }
    double sampleRate = 44100.0;
    DuckSettings controls = defaultDuckSettings;
    double gain = 1.0;
    float minimumGain = 1.0f, threshold = 0.0630957f;
    float attackCoeff = 0.0f, releaseCoeff = 0.0f, offCoeff = 0.0f;
    bool configured = false;
};
}
