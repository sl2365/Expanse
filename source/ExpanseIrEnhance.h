#pragma once
#include "ExpanseIrShape.h"
#include <limits>
#include <vector>

namespace expansefx::reverb
{
// Fixed, deterministic IR enhancement. All work runs on the existing IR worker.
// No extra IR frames or channels, no feedback in the live convolution path.
// DIFF spreads the response with cascaded short allpasses; DENS adds a separate
// sparse, signed reflection network (seven two-tap FIR stages = up to 128 taps).
// A common energy correction retains the original stereo level relationship.
template<class Buffer> void applyIrEnhancement(Buffer& ir, double rate, const IrShape& s)
{
    const float diff = s[irDiffusionIndex] * 0.01f;
    const float dens = s[irDensityIndex] * 0.01f;
    if (diff == 0.0f && dens == 0.0f) return; // exact legacy path
    const int n = ir.getNumSamples(), channels = ir.getNumChannels();
    if (n < 4 || channels < 1 || !std::isfinite(rate) || rate < 8000.0 || rate > 384000.0) return;
    const double scale = std::min(1.0, double(n) / (0.35 * rate));
    const auto delayFrames = [=](double ms, int ch)
    {
        const double offset = ch % 2 == 0 ? 1.0 : 1.127;
        return std::clamp(int(std::lround(ms * 0.001 * rate * scale * offset)), 1, n - 1);
    };
    const auto finiteFloat = [](double value) noexcept
    {
        constexpr double limit = std::numeric_limits<float>::max();
        return static_cast<float>(std::clamp(value, -limit, limit));
    };
    const auto energy = [&]()
    {
        double sum = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const auto* x = ir.getReadPointer(c);
            for (int i = 0; i < n; ++i) sum += double(x[i]) * x[i];
        }
        return sum;
    };
    const double originalEnergy = energy();
    if (!(originalEnergy > 0.0) || !std::isfinite(originalEnergy)) return;
    // Fade the delayed contribution near the end, not the original dry tap.
    // Keep LENGTH/ATTACK/RELEASE and export duration under the user's control.
    const int fade = std::min(n / 4, int(std::lround(rate * 0.005)));
    const auto tailGain = [=](int i) noexcept
    {
        return fade > 0 && i >= n - fade ? double(n - 1 - i) / fade : 1.0;
    };
    constexpr std::array<double, 6> diffusionMs {{ 3.7, 7.9, 13.1, 23.3, 35.7, 47.9 }};
    constexpr std::array<double, 7> densityMs {{ 3.1, 5.3, 8.9, 13.7, 21.1, 31.7, 47.3 }};
    constexpr std::array<double, 7> signs {{ 1.0, -1.0, 1.0, 1.0, -1.0, -1.0, 1.0 }};
    // At low DIFF the allpass approaches an identity transfer; at full DIFF
    // the direct tap is much weaker and energy is spread into the short tail.
    const double g = 1.0 - 0.78 * diff;
    const double direct = std::cos(0.7853981633974483 * dens), delayed = std::sin(0.7853981633974483 * dens);
    std::vector<double> memory;
    for (int c = 0; c < channels; ++c)
    {
        auto* x = ir.getWritePointer(c);
        if (diff > 0.0f)
            for (const auto ms : diffusionMs)
            {
                const int d = delayFrames(ms, c);
                memory.assign(static_cast<std::size_t>(d), 0.0);
                int pos = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double in = x[i], z = memory[static_cast<std::size_t>(pos)];
                    const double y = g * in + z;
                    memory[static_cast<std::size_t>(pos)] = in - g * y;
                    x[i] = finiteFloat(g * in + z * tailGain(i));
                    if (++pos == d) pos = 0;
                }
            }
        if (dens > 0.0f)
            for (std::size_t stage = 0; stage < densityMs.size(); ++stage)
            {
                const int d = delayFrames(densityMs[stage], c);
                // Backwards iteration reads the unmodified input at i-d.
                const double tap = signs[stage] * delayed;
                for (int i = n - 1; i >= 0; --i)
                    x[i] = finiteFloat(direct * x[i] + (i >= d ? tap * x[i-d] * tailGain(i) : 0.0));
            }
    }
    const double newEnergy = energy();
    if (newEnergy > 0.0 && std::isfinite(newEnergy))
    {
        // Bounded correction for pathological short/tonal IRs. JUCE retains
        // its own normalisation and the existing live wet peak protection.
        const double gain = std::clamp(std::sqrt(originalEnergy / newEnergy), 0.25, 4.0);
        for (int c = 0; c < channels; ++c)
        {
            auto* x = ir.getWritePointer(c);
            for (int i = 0; i < n; ++i) x[i] = finiteFloat(double(x[i]) * gain);
        }
    }
}
}
