#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include "ExpanseIrImport.h"

namespace expansefx::reverb
{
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
