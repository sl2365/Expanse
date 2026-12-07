#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
// Wet-only stereo micro-delay modulation. No recirculation or dry/wet comb
// blend. Zero depth is an exact bypass; history and LFO sleep at that endpoint.
class AlgorithmicModulation
{
public:
    void prepare(double sampleRate)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& line : delay) line.prepare(static_cast<std::size_t>(rate * 0.008f) + 8);
        for (std::size_t i = 0; i < sine.size(); ++i)
            sine[i] = std::sin(tau * static_cast<float>(i) / static_cast<float>(sine.size()));
        ramp = std::max(1, static_cast<int>(rate * 0.100f));
        target = {}; current = {}; step = {}; reset();
    }
    void set(float hz, float depth, float width) noexcept
    {
        hz = std::clamp(hz, 0.05f, 5.0f);
        // Limit delay slew at fast rates to keep pitch movement musical.
        const float excursion = std::min(0.004f, 0.06f / (tau * hz));
        const Values next { hz / rate, rate * excursion * std::clamp(depth * 0.01f, 0.0f, 1.0f),
                            0.25f * std::clamp(width * 0.01f, 0.0f, 1.0f) };
        if (next == target) return;
        target = next;
        if (current[1] == 0.0f && target[1] == 0.0f)
        { current = target; remaining = 0; return; }
        remaining = ramp;
        for (std::size_t i = 0; i < current.size(); ++i)
            step[i] = (target[i] - current[i]) / static_cast<float>(ramp);
    }
    void reset() noexcept
    {
        for (auto& line : delay) line.reset();
        current = target; phase = 0.0; remaining = 0;
    }
    Stereo process(Stereo wet) noexcept
    {
        if (remaining > 0)
        {
            if (--remaining == 0) current = target;
            else for (std::size_t i = 0; i < current.size(); ++i) current[i] += step[i];
            if (remaining == 0 && current[1] == 0.0f) reset();
        }
        if (current[1] <= 0.0f) return wet;
        delay[0].push(wet.left); delay[1].push(wet.right);
        const float p = static_cast<float>(phase);
        const float l = current[1] * (1.0f + wave(p));
        const float r = current[1] * (1.0f + wave(p + current[2]));
        phase += static_cast<double>(current[0]);
        if (phase >= 1.0) phase -= 1.0;
        return {tap(delay[0], l), tap(delay[1], r)};
    }
private:
    using Values = std::array<float, 3>;
    static constexpr float tau = 6.283185307179586f;
    static constexpr std::size_t tableSize = 2048;
    float wave(float p) const noexcept
    {
        if (p >= 1.0f) p -= 1.0f;
        const float index = p * static_cast<float>(tableSize);
        const auto i = static_cast<std::size_t>(index);
        const float a = sine[i & (tableSize - 1)], b = sine[(i + 1) & (tableSize - 1)];
        return a + (index - static_cast<float>(i)) * (b - a);
    }
    static float tap(const DelayLine& line, float samples) noexcept
    {
        // Age one is the just-written sample. Use linear interpolation only
        // below one sample of delay; otherwise use four-point cubic interpolation.
        const float age = 1.0f + std::max(0.0f, samples);
        if (age < 2.0f) return line.read(age);
        const float n = std::floor(age), f = age - n;
        const float a = line.read(n - 1.0f), b = line.read(n);
        const float c = line.read(n + 1.0f), d = line.read(n + 2.0f);
        return b + 0.5f * f * (c - a + f * (2.0f*a - 5.0f*b + 4.0f*c - d + f*(3.0f*(b-c)+d-a)));
    }
    std::array<DelayLine, 2> delay;
    std::array<float, tableSize> sine {};
    Values current {}, target {}, step {};
    float rate = 44100.0f;
    double phase = 0.0;
    int ramp = 4410, remaining = 0;
};
}
