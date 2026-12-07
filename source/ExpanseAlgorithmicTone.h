#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
// Independent wet-only 12 dB/octave Butterworth filters. TPT topology,
// coefficient and bypass ramps; no allocation or transcendental per sample.
class AlgorithmicTone
{
    struct Section
    {
        struct State { float s1 = 0, s2 = 0; };
        std::array<State, 2> states {};
        float g = 0, targetG = 0, deltaG = 0;
        float mix = 0, targetMix = 0, deltaMix = 0;
        float a1 = 1, a2 = 0, a3 = 0;
        int remaining = 0;
        static constexpr float k = 1.41421356237f;
        void coefficients() noexcept
        {
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        void set(float nextG, float nextMix, int samples) noexcept
        {
            if (nextG == targetG && nextMix == targetMix) return;
            targetG = nextG; targetMix = nextMix;
            remaining = samples;
            deltaG = (targetG - g) / static_cast<float>(samples);
            deltaMix = (targetMix - mix) / static_cast<float>(samples);
        }
        void reset() noexcept
        {
            states = {}; g = targetG; mix = targetMix; remaining = 0; coefficients();
        }
        float processChannel(float x, State& state, bool highPass) const noexcept
        {
            const float v3 = x - state.s2;
            const float v1 = a1 * state.s1 + a2 * v3;
            const float v2 = state.s2 + a2 * state.s1 + a3 * v3;
            state.s1 = 2.0f * v1 - state.s1;
            state.s2 = 2.0f * v2 - state.s2;
            const float y = highPass ? x - k * v1 - v2 : v2;
            return mix == 1.0f ? y : x + mix * (y - x);
        }
        Stereo process(Stereo x, bool highPass) noexcept
        {
            if (remaining > 0)
            {
                if (--remaining == 0) { g = targetG; mix = targetMix; }
                else { g += deltaG; mix += deltaMix; }
                coefficients();
                if (remaining == 0 && mix == 0.0f) states = {};
            }
            if (mix == 0.0f) return x;
            return {processChannel(x.left, states[0], highPass), processChannel(x.right, states[1], highPass)};
        }
    } lowCut, highCut;
public:
    void prepare(double sampleRate) noexcept
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        ramp = std::max(1, static_cast<int>(rate * 0.025f));
        lowCut = {}; highCut = {}; lastLow = lastHigh = -1.0f;
    }
    void set(float lo, float hi) noexcept
    {
        lo = std::clamp(lo, 20.0f, 2000.0f);
        hi = std::clamp(hi, 1000.0f, 20000.0f);
        const auto coefficient = [this](float hz) { return std::tan(3.14159265359f * std::min(hz / rate, 0.45f)); };
        if (lo != lastLow) { lowCut.set(coefficient(lo), lo > 20.0f ? 1.0f : 0.0f, ramp); lastLow = lo; }
        if (hi != lastHigh) { highCut.set(coefficient(hi), hi < 20000.0f ? 1.0f : 0.0f, ramp); lastHigh = hi; }
    }
    void reset() noexcept { lowCut.reset(); highCut.reset(); }
    Stereo process(Stereo x) noexcept { return highCut.process(lowCut.process(x, true), false); }
private:
    float rate = 44100.0f, lastLow = -1.0f, lastHigh = -1.0f;
    int ramp = 1102;
};
}
