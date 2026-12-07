#pragma once
#include "ExpanseIrShape.h"
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// Live stereo character on the wet signal. No allocation, delay, or lookahead.
class LiveCharacter
{
public:
    void prepare(double sampleRate) noexcept
    {
        rate = std::max(1.0, sampleRate);
        smoothing = float(1.0 - std::exp(-1.0 / (0.012 * rate)));
        peakRelease = float(std::exp(-1.0 / (0.18 * rate)));
        reset();
    }
    void reset() noexcept
    {
        drive = targetDrive = bitsMix = targetBitsMix = loFi = targetLoFi = 0.0f;
        levels = 127.0f; peak = 0.015f; phase = 1.0;
        heldL = heldR = 0.0f; lastReduction = -1.0f; increment = 1.0;
    }
    void setControls(float d, float b, float f) noexcept
    {
        targetDrive = std::clamp(d * 0.01f, 0.0f, 1.0f);
        const int bits = int(std::lround(std::clamp(b, irBitsMin, irBitsOff)));
        targetBitsMix = bits < irBitsOff ? 1.0f : 0.0f;
        if (bits < irBitsOff) levels = std::ldexp(1.0f, bits - 1) - 1.0f;
        targetLoFi = std::clamp(f * 0.01f, 0.0f, 1.0f);
        if (targetLoFi != lastReduction)
        {
            // Rate reduction is logarithmic, with a 1.5 kHz minimum at full.
            // No per-sample exponentiation; preserve rate on fade-out.
            if (targetLoFi > 0.0f)
                increment = std::pow(std::min(1.0, 1500.0 / rate), double(targetLoFi));
            lastReduction = targetLoFi;
        }
    }
    bool needsProcessing() const noexcept
    { return targetDrive > 0 || drive > 0 || targetBitsMix > 0 || bitsMix > 0 || targetLoFi > 0 || loFi > 0; }
    void process(float& l, float& r) noexcept
    {
        if (!needsProcessing()) return;
        const auto smooth = [this](float& current, float target) noexcept
        {
            current += smoothing * (target - current);
            if (target == 0.0f && current < 0.00001f) current = 0.0f;
        };
        smooth(drive, targetDrive); smooth(bitsMix, targetBitsMix); smooth(loFi, targetLoFi);
        if (drive > 0.0f || bitsMix > 0.0f)
        {
            // Shared, instant-attack peak reference with slow release. Makes
            // crushing audible on quiet reverb tails without amplifying silence.
            peak = std::max({0.015f, peak * peakRelease, std::abs(l), std::abs(r)});
            if (drive > 0.0f)
            {
                const float gain = 18.0f * drive * drive;
                const auto shape = [this, gain](float x) noexcept
                { return x * (1.0f + gain) / (1.0f + gain * std::abs(x) / peak); };
                l = shape(l); r = shape(r);
            }
            if (bitsMix > 0.0f)
            {
                // Reserve 6 dB of virtual converter headroom: real bit counts,
                // larger steps relative to the quiet, adaptive wet signal.
                const float reference = 2.0f * peak;
                const float scale = levels / reference, step = reference / levels;
                const auto crush = [this, scale, step](float x) noexcept
                { return x + bitsMix * (std::round(x * scale) * step - x); };
                l = crush(l); r = crush(r);
            }
        }
        else peak = 0.015f;
        if (loFi > 0.0f)
        {
            if (phase >= 1.0) { heldL = l; heldR = r; phase -= 1.0; }
            // Smooth entry/exit only; full strength uses unfiltered sample hold.
            const float blend = std::min(1.0f, loFi * 4.0f);
            l += blend * (heldL - l); r += blend * (heldR - r);
            phase += increment;
        }
        else { phase = 1.0; heldL = heldR = 0.0f; }
    }
private:
    double rate = 44100.0, phase = 1.0, increment = 1.0;
    float smoothing = 0.0f, peakRelease = 0.0f, peak = 0.015f;
    float drive = 0, targetDrive = 0, bitsMix = 0, targetBitsMix = 0, levels = 127.0f;
    float loFi = 0, targetLoFi = 0, lastReduction = -1, heldL = 0, heldR = 0;
};
}
