#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include "ExpanseIrImport.h"
#include "ExpanseLiveChorus.h"
#include "ExpanseLiveCharacter.h"
#include <utility>

namespace expansefx::reverb
{
// A static, deterministic rendering of the current base FX settings. A WAV
// cannot reproduce a time-varying/nonlinear live system or host sequencing.
// Keep neutral export sample-exact; otherwise use the same live DSP, primed
// at its chosen settings, with a peak-relative reference for arbitrary WAVs.
template<class Buffer>
void renderIrExportFx(Buffer& ir, double rate, IrShape shape)
{
    shape = sanitiseIrShape(shape);
    const bool chorusOn = shape[10] > 0.0f;
    const bool characterOn = shape[15] > 0.0f || shape[16] < irBitsOff || shape[17] > 0.0f;
    const int n = ir.getNumSamples(), channels = ir.getNumChannels();
    if ((!chorusOn && !characterOn) || n < 1 || channels < 1 || channels > 2
        || !std::isfinite(rate) || rate < 8000.0 || rate > 384000.0) return;
    double peak = 0.0;
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            peak = std::max(peak, std::abs(double(ir.getReadPointer(c)[i])));
    if (peak == 0.0 || !std::isfinite(peak)) return;
    LiveChorus chorus;
    LiveCharacter character;
    if (chorusOn) { chorus.prepare(rate); chorus.setControls(shape[10], shape[11], shape[12]); }
    if (characterOn) { character.prepare(rate); character.setControls(shape[15], shape[16], shape[17]); }
    // Pre-roll silence to settle smoothing and fill the chorus delay without
    // cutting off the first reflections. No host/audio-thread state is used.
    for (int i = 0; i < int(rate * 0.2); ++i)
    {
        float l = 0.0f, r = 0.0f;
        if (chorusOn) chorus.process(l, r);
        if (characterOn) character.process(l, r);
    }
    Buffer rendered(chorusOn ? 2 : channels, n);
    const auto restore = [peak](float sample) noexcept
    {
        const double bound = std::numeric_limits<float>::max();
        return static_cast<float>(std::clamp(double(sample) * peak, -bound, bound));
    };
    const auto* left = ir.getReadPointer(0);
    const auto* right = ir.getReadPointer(channels - 1);
    auto* outL = rendered.getWritePointer(0);
    auto* outR = rendered.getNumChannels() == 2 ? rendered.getWritePointer(1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        float l = static_cast<float>(double(left[i]) / peak), r = static_cast<float>(double(right[i]) / peak);
        if (chorusOn) chorus.process(l, r);
        if (characterOn) character.process(l, r);
        outL[i] = restore(l);
        if (outR != nullptr) outR[i] = restore(r);
    }
    ir = std::move(rendered);
}

// IEEE float WAV, preserving the edited IR before convolution normalisation.
// Explicit little-endian encoding, bounded scratch space; worker thread only.
template<class Stream, class Buffer>
bool writeIrWav(Stream& out, const Buffer& ir, double rate)
{
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    const int n = ir.getNumSamples(), channels = ir.getNumChannels();
    if (n < 1 || channels < 1 || channels > 2 || !std::isfinite(rate)
        || rate < 8000.0 || rate > 384000.0 || n > irFrameLimit(rate, rate)) return false;
    const auto hz = static_cast<std::uint32_t>(std::lround(rate));
    const auto bytes = static_cast<std::uint32_t>(n) * static_cast<std::uint32_t>(channels) * 4u;
    std::array<unsigned char, 58> header {};
    auto tag = [&header](std::size_t pos, const char* text) { std::memcpy(header.data() + pos, text, 4); };
    auto put = [](unsigned char* dst, std::uint32_t v, int count)
    { for (int i = 0; i < count; ++i) dst[i] = static_cast<unsigned char>(v >> (8*i)); };
    auto h = [&header, &put](std::size_t pos, std::uint32_t v, int count) { put(header.data()+pos, v, count); };
    tag(0,"RIFF"); h(4, bytes + 50u,4); tag(8,"WAVE");
    tag(12,"fmt "); h(16,18,4); h(20,3,2); h(22,static_cast<std::uint32_t>(channels),2);
    h(24,hz,4); h(28,hz * static_cast<std::uint32_t>(channels) * 4u,4);
    h(32,static_cast<std::uint32_t>(channels)*4u,2); h(34,32,2); h(36,0,2);
    tag(38,"fact"); h(42,4,4); h(46,static_cast<std::uint32_t>(n),4);
    tag(50,"data"); h(54,bytes,4);
    if (!out.write(header.data(), header.size())) return false;
    std::array<unsigned char, 8192> chunk {};
    std::size_t used = 0;
    for (int i = 0; i < n; ++i)
        for (int ch = 0; ch < channels; ++ch)
        {
            const float sample = ir.getSample(ch, i);
            if (!std::isfinite(sample)) return false;
            std::uint32_t bits; std::memcpy(&bits, &sample, sizeof(bits));
            put(chunk.data()+used, bits, 4); used += 4;
            if (used == chunk.size()) { if (!out.write(chunk.data(), used)) return false; used = 0; }
        }
    return used == 0 || out.write(chunk.data(), used);
}
}
