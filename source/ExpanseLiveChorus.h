#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace expansefx::reverb
{
// Stereo modulated delays, no feedback. All storage is allocated in prepare.
class LiveChorus
{
public:
    void prepare(double sampleRate)
    {
        rate = std::max(1.0, sampleRate);
        size = std::max(8, int(std::ceil(rate * 0.045)) + 4);
        for (auto& channel : delay) channel.assign(static_cast<std::size_t>(size), 0.0f);
        smoothing = float(1.0 - std::exp(-1.0 / (0.015 * rate)));
        reset();
    }
    void reset() noexcept { pos = valid = 0; phase = 0; amount = target = 0; }
    void setControls(float mix, float hz, float depth) noexcept
    {
        target = std::clamp(mix * 0.008f, 0.0f, 0.8f);
        targetHz = std::clamp(hz, 0.05f, 5.0f);
        targetDepth = std::clamp(depth * 0.01f, 0.0f, 1.0f);
        if (valid == 0 && amount == 0) { speed = targetHz; intensity = targetDepth; }
    }
    bool needsProcessing() const noexcept { return target > 0 || amount > 0; }
    void process(float& l, float& r) noexcept
    {
        if (size == 0 || !needsProcessing()) return;
        amount += smoothing * (target - amount);
        if (target == 0 && amount < 0.00001f) { reset(); return; }
        speed += smoothing * (targetHz - speed);
        intensity += smoothing * (targetDepth - intensity);
        delay[0][pos] = l; delay[1][pos] = r;
        valid = std::min(valid + 1, size);
        constexpr double tau = 6.2831853071795864769;
        const double a = std::sin(phase), b = std::cos(phase);
        const double depth = 0.012 * rate * intensity, base = 0.018 * rate;
        const float wl = 0.65f * tap(0, base + depth*a) + 0.35f * tap(1, base + depth*b);
        const float wr = 0.65f * tap(1, base - depth*a) + 0.35f * tap(0, base - depth*b);
        // Fade in while the delay fills; avoid exposing stale history after sleep.
        const float blend = amount * std::min(1.0f, float(valid) / float(std::max(1.0, rate * 0.030)));
        l += blend * (wl - l); r += blend * (wr - r);
        if (++pos == size) pos = 0;
        phase += tau * speed / rate;
        if (phase >= tau) phase -= tau;
    }
private:
    float tap(int c, double samples) const noexcept
    {
        const int d = int(samples); const float f = float(samples - d);
        const auto read = [this,c](int age) noexcept
        {
            if (age < 0 || age >= valid) return 0.0f;
            int index = pos - age; if (index < 0) index += size;
            return delay[c][index];
        };
        const float a = read(d-1), b = read(d), c2 = read(d+1), e = read(d+2);
        return b + 0.5f*f*(c2-a+f*(2*a-5*b+4*c2-e+f*(3*(b-c2)+e-a)));
    }
    std::vector<float> delay[2];
    int size = 0, pos = 0, valid = 0;
    double rate = 44100, phase = 0;
    float amount = 0, target = 0, smoothing = 0, speed = 0.7f, targetHz = 0.7f, intensity = 0.5f, targetDepth = 0.5f;
};
}
