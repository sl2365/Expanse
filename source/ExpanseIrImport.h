#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <limits>
#include <vector>

namespace expansefx::reverb
{
// Bound memory and the host-rate FFT size, not the length of the file on disk.
inline constexpr int irFrameBudget = 12000000;
inline constexpr double irSecondsBudget = 120.0;
inline constexpr unsigned irChannelBudget = 256;
inline int irFrameLimit(double rate, double hostRate) noexcept
{
    if (!std::isfinite(rate) || rate <= 0 || !std::isfinite(hostRate) || hostRate <= 0) return 0;
    const double seconds = std::min(irSecondsBudget, irFrameBudget / std::max(rate, hostRate));
    return std::max(1, static_cast<int>(std::min(double(irFrameBudget), std::floor(seconds * rate))));
}
struct IrImportPlan
{
    double rate = 0;
    int readFrames = 0, outputFrames = 0;
    bool cropped = false;
    IrImportPlan(std::uint64_t frames, double fileRate, double hostRate) noexcept
    {
        if (!frames || !std::isfinite(fileRate) || fileRate < 1.0 || !std::isfinite(hostRate) || hostRate <= 0) return;
        rate = std::clamp(fileRate, 8000.0, 384000.0);
        const int outputLimit = irFrameLimit(rate, hostRate);
        const auto inputLimit = std::max(1.0, std::min(double(irFrameBudget), std::floor(outputLimit * fileRate / rate)));
        readFrames = static_cast<int>(std::min<double>(static_cast<double>(frames), inputLimit));
        outputFrames = std::clamp(static_cast<int>(std::lround(readFrames * rate / fileRate)), 1, outputLimit);
        cropped = static_cast<std::uint64_t>(readFrames) < frames;
    }
};
// Stream and bound memory for arbitrary channel layouts. Preserve mono and
// stereo exactly; fold additional interleaved channel pairs into stereo by
// averaging each side (odd/even channel order, not a surround decoder).
template<class Buffer, class Read>
bool readIrSamples(Buffer& out, int frames, unsigned channels, Read read)
{
    if (frames < 1 || channels < 1 || channels > irChannelBudget) return false;
    const int outputChannels = channels == 1 ? 1 : 2;
    out.setSize(outputChannels, frames);
    if (channels <= 2)
    {
        auto* left = out.getWritePointer(0);
        auto* right = channels == 2 ? out.getWritePointer(1) : nullptr;
        constexpr int chunkSize = 65536;
        for (int start = 0; start < frames; start += chunkSize)
        {
            std::array<float*, 3> dest {{left + start, right != nullptr ? right + start : nullptr, nullptr}};
            if (!read(dest.data(), static_cast<int>(channels), start, std::min(chunkSize, frames - start))) return false;
        }
    }
    else
    {
        constexpr int chunkSize = 1024;
        std::vector<float> scratch(static_cast<std::size_t>(channels) * chunkSize);
        std::vector<float*> ptrs(static_cast<std::size_t>(channels) + 1, nullptr);
        for (unsigned c = 0; c < channels; ++c) ptrs[c] = scratch.data() + c * chunkSize;
        auto* left = out.getWritePointer(0);
        auto* right = out.getWritePointer(1);
        for (int start = 0; start < frames; start += chunkSize)
        {
            const int count = std::min(chunkSize, frames - start);
            if (!read(ptrs.data(), static_cast<int>(channels), start, count)) return false;
            for (int i = 0; i < count; ++i)
            {
                double sum[2] {};
                for (unsigned c = 0; c < channels; ++c)
                {
                    if (!std::isfinite(ptrs[c][i])) return false;
                    sum[c % 2] += ptrs[c][i];
                }
                left[start + i] = static_cast<float>(sum[0] / ((channels + 1) / 2));
                right[start + i] = static_cast<float>(sum[1] / (channels / 2));
            }
        }
    }
    for (int c = 0; c < outputChannels; ++c)
        for (int i = 0; i < frames; ++i)
            if (!std::isfinite(out.getReadPointer(c)[i])) return false;
    return true;
}

template<class Buffer> void fadeIrEnd(Buffer& buffer, double rate) noexcept
{
    const int n = buffer.getNumSamples();
    const int fade = std::min((n - 1) / 2, static_cast<int>(std::lround(rate * 0.005)));
    if (fade < 1) return;
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        for (int i = 0; i < fade; ++i)
            buffer.getWritePointer(c)[n - 1 - i] *= float(i) / float(fade);
}

// Independent fallback for uncompressed WAVE, including 64-bit float and
// files with ancillary chunks JUCE cannot parse. All offsets are checked
// against physical file size; no allocation uses an unchecked chunk size.
class IrWaveReader
{
public:
    explicit IrWaveReader(std::istream& input) : stream(input) { valid = parse(); }
    bool valid = false;
    unsigned channels = 0, bits = 0;
    double rate = 0;
    std::uint64_t frames = 0;
    bool read(float* const* output, int countChannels, int start, int count)
    {
        if (!valid || start < 0 || count < 0 || countChannels != static_cast<int>(channels)
            || std::uint64_t(start) + std::uint64_t(count) > frames) return false;
        constexpr int block = 1024;
        std::vector<unsigned char> bytes(static_cast<std::size_t>(block) * alignment);
        for (int done = 0; done < count;)
        {
            const int n = std::min(block, count - done);
            if (!at(dataOffset + (std::uint64_t(start) + std::uint64_t(done)) * alignment,
                    bytes.data(), static_cast<std::size_t>(n) * alignment)) return false;
            for (int i = 0; i < n; ++i)
                for (unsigned c = 0; c < channels; ++c)
                {
                    const auto* p = bytes.data() + static_cast<std::size_t>(i) * alignment + c * (bits / 8);
                    const auto word = number(p, bits / 8);
                    double sample = 0;
                    if (format == 3)
                    {
                        if (bits == 32) { const auto raw = static_cast<std::uint32_t>(word); float v; std::memcpy(&v, &raw, 4); sample = v; }
                        else { double v; std::memcpy(&v, &word, 8); sample = v; }
                    }
                    else if (bits == 8) sample = (double(word) - 128.0) / 128.0;
                    else
                    {
                        const auto sign = std::uint64_t(1) << (bits - 1);
                        const double scale = std::ldexp(1.0, static_cast<int>(bits) - 1);
                        // Avoid signed overflow, including a 64-bit negative full scale.
                        const auto magnitude = word & (sign - 1);
                        sample = double(magnitude) / scale - ((word & sign) ? 1.0 : 0.0);
                    }
                    if (!std::isfinite(sample) || std::abs(sample) > std::numeric_limits<float>::max()) return false;
                    output[c][done + i] = static_cast<float>(sample);
                }
            done += n;
        }
        return true;
    }
private:
    std::istream& stream;
    std::uint64_t fileSize = 0, dataOffset = 0;
    unsigned alignment = 0, format = 0;
    bool bigEndian = false;
    bool at(std::uint64_t pos, unsigned char* dest, std::size_t size)
    {
        if (pos > fileSize || size > fileSize - pos) return false;
        stream.clear(); stream.seekg(static_cast<std::streamoff>(pos), std::ios::beg);
        return bool(stream.read(reinterpret_cast<char*>(dest), static_cast<std::streamsize>(size)));
    }
    std::uint64_t number(const unsigned char* p, unsigned n) const noexcept
    {
        std::uint64_t v = 0;
        for (unsigned i = 0; i < n; ++i) v |= std::uint64_t(p[bigEndian ? n - 1 - i : i]) << (8 * i);
        return v;
    }
    static bool tag(const unsigned char* p, const char* s) noexcept { return std::memcmp(p, s, 4) == 0; }
    bool plausible(std::uint64_t pos)
    {
        std::array<unsigned char, 8> h {};
        if (!at(pos, h.data(), h.size())) return false;
        for (int i = 0; i < 4; ++i) if (h[i] < 32 || h[i] > 126) return false;
        return number(h.data() + 4, 4) <= fileSize - pos - 8 || tag(h.data(), "data");
    }
    bool parse()
    {
        static_assert(sizeof(float) == 4 && sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
        stream.clear(); stream.seekg(0, std::ios::end);
        const auto size = stream.tellg();
        if (size < 12) return false;
        fileSize = static_cast<std::uint64_t>(size);
        std::array<unsigned char, 40> h {};
        if (!at(0, h.data(), 12) || !tag(h.data() + 8, "WAVE")) return false;
        bigEndian = tag(h.data(), "RIFX");
        const bool rf64 = tag(h.data(), "RF64") || tag(h.data(), "BW64");
        if (!bigEndian && !rf64 && !tag(h.data(), "RIFF")) return false;
        std::uint64_t largeData = 0, dataSize = 0;
        bool haveFormat = false, haveData = false;
        for (std::uint64_t pos = 12; pos <= fileSize - 8;)
        {
            if (!at(pos, h.data(), 8)) return false;
            auto length = number(h.data() + 4, 4);
            const auto body = pos + 8;
            if (tag(h.data(), "ds64") && rf64)
            {
                if (length < 28 || !at(body, h.data(), 28)) return false;
                largeData = number(h.data() + 8, 8);
            }
            else if (tag(h.data(), "fmt ") && !haveFormat)
            {
                if (length < 16 || !at(body, h.data(), static_cast<std::size_t>(std::min<std::uint64_t>(length, 40)))) return false;
                format = static_cast<unsigned>(number(h.data(), 2));
                channels = static_cast<unsigned>(number(h.data() + 2, 2));
                rate = static_cast<double>(number(h.data() + 4, 4));
                alignment = static_cast<unsigned>(number(h.data() + 12, 2));
                bits = static_cast<unsigned>(number(h.data() + 14, 2));
                if (format == 0xfffe)
                {
                    constexpr unsigned char guidTail[] {0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
                    if (bigEndian || length < 40 || number(h.data() + 16, 2) < 22 || std::memcmp(h.data() + 28, guidTail, 12)) return false;
                    format = static_cast<unsigned>(number(h.data() + 24, 4));
                }
                if (channels < 1 || channels > irChannelBudget || rate < 1 ||
                    (format == 1 ? !(bits == 8 || bits == 16 || bits == 24 || bits == 32 || bits == 64)
                                 : format != 3 || !(bits == 32 || bits == 64)) || alignment != channels * (bits / 8)) return false;
                haveFormat = true;
            }
            else if (tag(h.data(), "data") && !haveData)
            {
                if (rf64 && length == 0xffffffffu) { if (!largeData) return false; length = largeData; }
                if (length > fileSize - body) return false;
                dataOffset = body; dataSize = length; haveData = true;
            }
            if (haveFormat && haveData) { frames = dataSize / alignment; return frames > 0 && dataSize % alignment == 0; }
            if (length > fileSize - body) return false;
            const auto end = body + length;
            pos = end + (length & 1u);
            // Some recorders omit the mandatory odd-sized chunk pad byte.
            if ((length & 1u) && !plausible(pos) && plausible(end)) pos = end;
        }
        return false;
    }
};
}
