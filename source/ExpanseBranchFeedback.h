#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace expansefx::reverb
{
// Independent, delayed wet-to-input return. No allocation or clearing of
// buffers on the audio thread. The convolution caller reads a chunk (no
// longer than the delay), then writes exactly the same number of samples.
class BranchFeedback
{
public:
    static constexpr float maximumGain = 0.85f;
    static constexpr double delaySeconds = 0.040;
    void prepare(double rate)
    {
        history.assign(static_cast<std::size_t>(std::max(1.0, std::round(rate * delaySeconds))), {});
        gainStep = maximumGain / static_cast<float>(std::max(1.0, rate * 0.020));
        reset();
    }
    void reset() noexcept { position = valid = 0; gain = target = 0.0f; active = false; }
    void beginBlock(float percent, bool available) noexcept
    {
        if (!available || history.empty()) { reset(); return; }
        target = maximumGain * std::clamp(std::isfinite(percent) ? percent : 0.0f, 0.0f, 100.0f) * 0.01f;
        if (target == 0.0f && gain == 0.0f) { reset(); return; }
        active = true;
    }
    bool isActive() const noexcept { return active; }
    int maxChunk(int requested) const noexcept
    { return active ? std::min(requested, static_cast<int>(history.size())) : requested; }
    void add(float& left, float& right, int offset = 0) noexcept
    {
        if (!active) return;
        gain += std::clamp(target - gain, -gainStep, gainStep);
        const auto advance = static_cast<std::size_t>(offset);
        if (gain == 0.0f || valid + advance < history.size()) return;
        auto index = position + advance;
        if (index >= history.size()) index -= history.size();
        left += gain * history[index].left;
        right += gain * history[index].right;
    }
    void write(float left, float right) noexcept
    {
        if (!active) return;
        if (!std::isfinite(left)) left = 0.0f;
        if (!std::isfinite(right)) right = 0.0f;
        const float peak = std::max(std::abs(left), std::abs(right));
        // Shared soft knee: linear for quiet returns; asymptotically bounded
        // to 0.5 before the feedback gain. Preserve stereo balance.
        if (peak > 0.25f)
        {
            const float scale = (0.5f - 0.0625f / peak) / peak;
            left *= scale; right *= scale;
        }
        history[position] = {left, right};
        if (++position == history.size()) position = 0;
        if (valid < history.size()) ++valid;
    }
private:
    struct Frame { float left = 0.0f, right = 0.0f; };
    std::vector<Frame> history;
    std::size_t position = 0, valid = 0;
    float gain = 0.0f, target = 0.0f, gainStep = 1.0f;
    bool active = false;
};
}
