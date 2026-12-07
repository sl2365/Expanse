#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>

namespace expansefx::reverb
{
// Compact, peak-preserving display data; no full audio buffer on the GUI.
struct IrWaveform
{
    static constexpr std::size_t bins = 207;
    struct Range { float low = 0.0f, high = 0.0f; };
    std::array<std::array<Range, bins>, 2> lanes {};
    int channels = 0;
    double seconds = 0.0;
    float peak = 0.0f;

    template<class Buffer>
    static IrWaveform measure(const Buffer& buffer, double rate)
    {
        IrWaveform result;
        const int n = buffer.getNumSamples(), c = buffer.getNumChannels();
        if (n <= 0 || c < 1 || c > 2 || !std::isfinite(rate) || rate <= 0.0) return result;
        result.channels = c;
        result.seconds = n / rate;
        for (int ch = 0; ch < c; ++ch)
        {
            const auto* samples = buffer.getReadPointer(ch);
            for (std::size_t b = 0; b < bins; ++b)
            {
                const int start = static_cast<int>(std::int64_t(n) * b / bins);
                const int end = std::min(n, std::max(start + 1, static_cast<int>(std::int64_t(n) * (b + 1) / bins)));
                float lo = 0.0f, hi = 0.0f;
                for (int i = start; i < end; ++i)
                {
                    const float x = samples[i];
                    if (!std::isfinite(x)) return {};
                    lo = std::min(lo, x); hi = std::max(hi, x);
                }
                result.lanes[ch][b] = {lo, hi};
                result.peak = std::max(result.peak, std::max(-lo, hi));
            }
        }
        return result;
    }
};
}
