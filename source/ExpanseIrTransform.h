#pragma once
#include "ExpanseIrTone.h"
#include "ExpanseIrMod.h"
#include "ExpanseIrCharacter.h"
#include <vector>
#include <cstdint>
#include <utility>

namespace expansefx::reverb
{
// Offline, stereo-linked transformations. Never called by processBlock.
// Windowed-sinc interpolation includes a low-pass cutoff for pitch-up resampling.
inline constexpr double irPi = 3.14159265358979323846;
class IrResampler
{
public:
    static constexpr int radius = 24, phases = 1024, taps = 2 * radius;
    explicit IrResampler(double step) : weights(static_cast<std::size_t>(phases + 1) * taps)
    {
        const double cutoff = std::min(1.0, 1.0 / step) * 0.96;
        for (int p = 0; p <= phases; ++p)
        {
            const double frac = double(p) / phases;
            double sum = 0.0;
            auto* w = weights.data() + p * taps;
            for (int k = 0; k < taps; ++k)
            {
                const double x = k - radius + 1 - frac;
                const double z = irPi * x * cutoff;
                const double window = std::abs(x) < radius ? 0.42 + 0.5 * std::cos(irPi * x / radius)
                    + 0.08 * std::cos(2.0 * irPi * x / radius) : 0.0;
                w[k] = static_cast<float>(cutoff * (std::abs(z) < 1.0e-12 ? 1.0 : std::sin(z) / z) * window);
                sum += w[k];
            }
            for (int k = 0; k < taps; ++k) w[k] = static_cast<float>(w[k] / sum);
        }
    }
    float sample(const float* src, int count, double position) const noexcept
    {
        int base = static_cast<int>(position);
        int phase = std::clamp(static_cast<int>(std::lround((position - base) * phases)), 0, phases);
        const auto* w = weights.data() + phase * taps;
        const int start = base - radius + 1;
        double sum = 0;
        for (int k = std::max(0, -start); k < std::min(taps, count - start); ++k)
            sum += double(src[start + k]) * w[k];
        return static_cast<float>(sum);
    }
private:
    std::vector<float> weights;
};

template<class Buffer> Buffer resampleIr(Buffer& src, int count, double step)
{
    Buffer out(src.getNumChannels(), count);
    IrResampler filter(step);
    for (int c = 0; c < src.getNumChannels(); ++c)
    {
        const auto* in = src.getWritePointer(c);
        auto* dst = out.getWritePointer(c);
        for (int i = 0; i < count; ++i) dst[i] = filter.sample(in, src.getNumSamples(), i * step);
    }
    return out;
}

// Linear, time-aligned composite at a common sample rate; shorter IRs are zero-padded.
// Mono is duplicated into stereo only when needed. This runs on the worker.
template<class Buffer> Buffer blendIr(const Buffer& a, const Buffer& b, float mix)
{
    const int n = std::max(a.getNumSamples(), b.getNumSamples());
    const int channels = std::max(a.getNumChannels(), b.getNumChannels());
    Buffer out(channels, n); out.clear();
    for (int c = 0; c < channels; ++c)
    {
        const auto* x = a.getReadPointer(std::min(c, a.getNumChannels() - 1));
        const auto* y = b.getReadPointer(std::min(c, b.getNumChannels() - 1));
        auto* dst = out.getWritePointer(c);
        for (int i = 0; i < n; ++i)
            dst[i] = (i < a.getNumSamples() ? (1.0f - mix) * x[i] : 0.0f)
                   + (i < b.getNumSamples() ? mix * y[i] : 0.0f);
    }
    return out;
}

// Waveform-similarity overlap-add. A shared search offset for both channels
// preserves stereo coherence. Search is bounded and decimated, with a local
// refinement; no per-frame allocation. Absolute nominal positions prevent drift.
// Very short sources have no reliable pitch period; use a bounded sinc resize.
template<class Buffer> Buffer stretchIr(Buffer& src, int count, double rate)
{
    const int n = src.getNumSamples(), channels = src.getNumChannels();
    if (n == count) return std::move(src);
    const int hop = std::min({ std::max(16, int(rate * 0.012)), n / 2, count / 2 });
    if (hop < 16) return resampleIr(src, count, double(n) / count);
    const int frame = 2 * hop, last = n - frame;
    Buffer out(channels, count); out.clear();
    for (int c = 0; c < channels; ++c)
        std::copy_n(src.getWritePointer(c), frame, out.getWritePointer(c));
    const int search = std::min(hop / 2, std::max(1, int(rate * 0.006)));
    const int stride = std::max(1, hop / 96), coarse = std::max(1, search / 24);
    for (int pos = hop; pos + hop < count; pos += hop)
    {
        // Anchor first and final frames to source endpoints. Only interior frames search.
        const int nominal = std::clamp(int(std::lround(double(pos) * last / (count - frame > 0 ? count - frame : 1))), 0, last);
        int best = nominal;
        if (pos + frame < count && last > 0)
        {
            const int lo = std::max(0, nominal - search), hi = std::min(last, nominal + search);
            auto score = [&](int offset, int decimation)
            {
                double dot = 0, a = 0, b = 0;
                for (int c = 0; c < channels; ++c)
                {
                    const auto* x = out.getWritePointer(c) + pos;
                    const auto* y = src.getWritePointer(c) + offset;
                    for (int j = 0; j < hop; j += decimation)
                    { dot += double(x[j]) * y[j]; a += double(x[j]) * x[j]; b += double(y[j]) * y[j]; }
                }
                if (a < 1.0e-24 || b < 1.0e-24) return -2.0;
                return dot / std::sqrt(a * b) - 0.002 * std::abs(offset - nominal) / std::max(1, search);
            };
            double bestScore = score(best, stride);
            for (int candidate = lo; candidate <= hi; candidate += coarse)
            {
                const double s = score(candidate, stride);
                if (s > bestScore) { best = candidate; bestScore = s; }
            }
            const int from = std::max(lo, best - coarse), to = std::min(hi, best + coarse);
            const int fineStride = std::max(1, stride / 2);
            bestScore = score(best, fineStride);
            for (int candidate = from; candidate <= to; candidate += std::max(1, coarse / 8))
            {
                const double s = score(candidate, fineStride);
                if (s > bestScore) { best = candidate; bestScore = s; }
            }
        }
        // Blend the overlap and copy the new half. A partial last frame is
        // source-end aligned so the original tail is not silently discarded.
        const int available = std::min(frame, count - pos);
        if (pos + frame >= count) best = n - available;
        for (int c = 0; c < channels; ++c)
        {
            auto* dst = out.getWritePointer(c) + pos;
            const auto* in = src.getWritePointer(c) + best;
            for (int j = 0; j < hop; ++j)
            {
                const float t = float(j) / float(hop);
                dst[j] += t * (in[j] - dst[j]);
            }
            std::copy_n(in + hop, available - hop, dst + hop);
        }
    }
    return out;
}

inline int transformedIrLength(int cropped, IrShape settings) noexcept
{
    settings = sanitiseIrShape(settings);
    return std::max(1, int(std::lround(double(cropped) * (settings[4] * 0.01) / std::exp2(settings[3] / 12.0))));
}

// Keep the original v0.1.9 envelope path exact when new controls are neutral.
// Crop first, transform, reverse, then shape the resulting duration.
template<class Buffer> Buffer editIr(const Buffer& source, double rate, IrShape settings, int maximumFrames = 2147483647)
{
    settings = sanitiseIrShape(settings);
    const double factor = (settings[4] * 0.01) / std::exp2(settings[3] / 12.0);
    const int cropLimit = static_cast<int>(std::floor(maximumFrames / std::max(1.0, factor)));
    const IrEnvelope original(source.getNumSamples(), rate, settings, cropLimit);
    const int channels = source.getNumChannels();
    Buffer ir(channels, original.length);
    for (int c = 0; c < channels; ++c) ir.copyFrom(c, 0, source, c, original.start, original.length);
    const bool transformed = settings[3] != 0 || settings[4] != 100 || settings[5] >= 0.5f;
    if (transformed)
    {
        const double step = std::exp2(settings[3] / 12.0), stretch = settings[4] * 0.01;
        const int target = transformedIrLength(original.length, settings);
        // Shrink first when possible to avoid a needlessly oversized intermediate.
        if (step < 1.0 && stretch < 1.0)
        {
            ir = stretchIr(ir, std::max(1, int(std::lround(original.length * stretch))), rate);
            if (step != 1.0) ir = resampleIr(ir, target, step);
        }
        else
        {
            if (step != 1.0) ir = resampleIr(ir, std::max(1, int(std::lround(original.length / step))), step);
            if (stretch != 1.0) ir = stretchIr(ir, target, rate);
        }
        if (settings[5] >= 0.5f)
            for (int c = 0; c < channels; ++c)
                std::reverse(ir.getWritePointer(c), ir.getWritePointer(c) + ir.getNumSamples());
    }
    IrEnvelope envelope = original;
    if (transformed)
    {
        auto shape = settings; shape[0] = 100; shape[18] = 0;
        envelope = IrEnvelope(ir.getNumSamples(), rate, shape);
        if (original.length < source.getNumSamples() - original.start && envelope.length > 2)
        {
            const int fade = std::min((envelope.length - 1) / 2, int(std::lround(rate * 0.005)));
            if (settings[5] >= 0.5f) envelope.attack = std::max(envelope.attack, fade);
            else envelope.release = std::max(envelope.release, fade);
        }
    }
    applyIrTone(ir, rate, settings);
    applyIrMod(ir, rate, settings);
    applyIrCharacter(ir, rate, settings);
    if (envelope.attack || envelope.release)
        for (int c = 0; c < ir.getNumChannels(); ++c)
            for (int i = 0; i < envelope.length; ++i) ir.getWritePointer(c)[i] *= envelope.gain(i);
    return ir;
}
}
