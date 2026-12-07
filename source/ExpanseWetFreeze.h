#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace expansefx::reverb
{
inline constexpr auto freezeId = "wetFreeze";
inline constexpr auto freezeModeId = "wetFreezeToggleMode";

// A shared stereo wet-tail hold. No feedback gain changes or IR rebuilds.
// The last second is retained while live; a short overlap joins the loop seam.
// All storage is allocated in prepare(), never in the audio callback.
class WetFreeze
{
public:
    void prepare(double rate)
    {
        const double sr = std::isfinite(rate) ? std::clamp(rate, 1000.0, 768000.0) : 44100.0;
        const auto length = static_cast<std::size_t>(std::round(sr));
        history.assign(length, {});
        overlap = static_cast<std::size_t>(std::round(sr * 0.080));
        minimumAudible = static_cast<std::size_t>(std::round(sr * 0.020));
        invOverlap = 1.0f / static_cast<float>(overlap - 1);
        fadeSamples = static_cast<int>(std::round(sr * 0.050));
        invFade = 1.0f / static_cast<float>(fadeSamples);
        reset();
    }

    // Logical clear; no large buffer fill on the audio thread.
    void reset() noexcept
    {
        write = valid = audible = play = 0;
        fadePosition = 0;
        held = false;
    }

    bool isHolding() const noexcept { return held; }

    void process(bool requested, float& left, float& right) noexcept
    {
        if (history.empty()) return;
        if (!held)
        {
            // Capture only after a full window with a meaningful wet signal.
            // An enabled but silent/new instance remains armed, not stuck silent.
            if (requested && valid == history.size() && audible >= minimumAudible)
            {
                held = true;
                play = overlap;
            }
            else
            {
                record(left, right);
                return; // exact live bypass (also while waiting for a capture)
            }
        }

        const auto frozen = nextFrozen();
        if (requested) fadePosition = std::min(fadeSamples, fadePosition + 1);
        else fadePosition = std::max(0, fadePosition - 1);
        if (fadePosition == fadeSamples)
        {
            left = frozen.left;
            right = frozen.right;
        }
        else if (fadePosition > 0)
        {
            const float blend = smooth(static_cast<float>(fadePosition) * invFade);
            left += (frozen.left - left) * blend;
            right += (frozen.right - right) * blend;
        }
        if (!requested && fadePosition == 0)
        {
            reset();
            record(left, right); // begin recording the live tail again
        }
    }

private:
    struct Stereo { float left = 0.0f, right = 0.0f; };
    static float smooth(float x) noexcept { return x * x * (3.0f - 2.0f * x); }
    static float safe(float x) noexcept { return std::isfinite(x) ? std::clamp(x, -64.0f, 64.0f) : 0.0f; }
    static bool hasSignal(Stereo x) noexcept
    { return std::max(std::abs(x.left), std::abs(x.right)) >= 0.0001f; }

    void record(float left, float right) noexcept
    {
        if (valid == history.size())
        {
            if (hasSignal(history[write])) --audible;
        }
        else ++valid;
        const Stereo sample { safe(left), safe(right) };
        history[write] = sample;
        if (hasSignal(sample)) ++audible;
        if (++write == history.size()) write = 0;
    }

    Stereo at(std::size_t relative) const noexcept
    {
        const auto index = write + relative;
        return history[index < history.size() ? index : index - history.size()];
    }
    Stereo nextFrozen() noexcept
    {
        auto result = at(play);
        const auto seam = history.size() - overlap;
        if (play >= seam)
        {
            const auto offset = play - seam;
            const auto head = at(offset);
            const float blend = smooth(static_cast<float>(offset) * invOverlap);
            result.left += (head.left - result.left) * blend;
            result.right += (head.right - result.right) * blend;
        }
        if (++play == history.size()) play = overlap;
        return result;
    }

    std::vector<Stereo> history;
    std::size_t write = 0, valid = 0, audible = 0, play = 0, overlap = 2, minimumAudible = 1;
    int fadePosition = 0, fadeSamples = 1;
    float invOverlap = 1.0f, invFade = 1.0f;
    bool held = false;
};
}
