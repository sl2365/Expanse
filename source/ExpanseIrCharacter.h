#pragma once
#include "ExpanseIrShape.h"

namespace expansefx::reverb
{
// Offline character only. No state, allocation or realtime processing.
// A shared peak reference makes the result independent of WAV recording level.
// The original sample path is untouched when the controls are neutral.
template<class Buffer> void applyIrCharacter(Buffer& ir, double rate, const IrShape& s)
{
    const int n = ir.getNumSamples(), channels = ir.getNumChannels();
    if (n < 1 || channels < 1 || !std::isfinite(rate) || rate < 8000.0) return;
    const bool drive = s[15] > 0.0f, quantise = s[16] < irBitsOff;
    const bool reduceRate = s[17] > 0.0f;
    if (!drive && !quantise && !reduceRate) return;
    if (drive || quantise)
    {
        double peak = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const auto* x = ir.getWritePointer(c);
            for (int i = 0; i < n; ++i) peak = std::max(peak, std::abs(double(x[i])));
        }
        if (peak > 0.0 && std::isfinite(peak))
        {
            const double gain = 12.0 * s[15] * 0.01;
            const double norm = drive ? 1.0 / std::tanh(gain) : 1.0;
            const double levels = quantise ? std::ldexp(1.0, int(s[16])-1) - 1.0 : 1.0;
            for (int c = 0; c < channels; ++c)
            {
                auto* x = ir.getWritePointer(c);
                for (int i = 0; i < n; ++i)
                {
                    double y = double(x[i]) / peak;
                    if (drive) y = std::tanh(gain * y) * norm;
                    if (quantise) y = std::round(y * levels) / levels;
                    x[i] = static_cast<float>(std::clamp(y, -1.0, 1.0) * peak);
                }
            }
        }
    }
    if (reduceRate)
    {
        // Logarithmic reduction towards 2 kHz. Average each block before
        // holding it, rather than dropping isolated impulse peaks entirely.
        const int stride = std::clamp(int(std::lround(std::pow(rate / 2000.0, s[17]*0.01))), 1, n);
        if (stride <= 1) return;
        for (int c = 0; c < channels; ++c)
        {
            auto* x = ir.getWritePointer(c);
            for (int i = 0; i < n; i += stride)
            {
                const int count = std::min(stride, n-i);
                double sum = 0.0;
                for (int j = 0; j < count; ++j) sum += x[i+j];
                std::fill_n(x+i, count, static_cast<float>(sum / count));
            }
        }
    }
}
}
