#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace expansefx::reverb
{
// Worker owns publication and destruction; the audio thread owns current and
// outgoing. At most two kernels are processed, and no pointer is destroyed on
// the audio thread. A new edit waits until the current transition has ended.
template<class Kernel>
class ConvolutionHandoff
{
public:
    static_assert(std::atomic<Kernel*>::is_always_lock_free, "IR handoff must be lock-free");
    ~ConvolutionHandoff()
    {
        delete ready.exchange(nullptr); delete retired.exchange(nullptr);
        delete active; delete previous;
    }
    void publish(Kernel* next) noexcept { delete ready.exchange(next, std::memory_order_acq_rel); }
    void collect() noexcept { delete retired.exchange(nullptr, std::memory_order_acq_rel); }
    Kernel* current() const noexcept { return active; }
    Kernel* outgoing() const noexcept { return previous; }
    int remaining() const noexcept { return fadeLength - fadePosition; }
    // Worker reads only these atomics, never the audio-owned kernel pointers.
    // Read ready first: beginEdit marks the transition before consuming ready.
    bool busyForWorker() const noexcept
    { return ready.load(std::memory_order_acquire) != nullptr || transitioning.load(std::memory_order_acquire); }
    std::uint64_t workerProgress() const noexcept { return progress.load(std::memory_order_acquire); }
    void noteProcessedChunk() noexcept { progress.fetch_add(1, std::memory_order_release); }

    // Audio/lifecycle only. The retirement slot is reserved for the outgoing
    // kernel throughout a fade, so cancellation never overwrites a pointer.
    void cancelTransition() noexcept
    {
        if (previous != nullptr)
        {
            retired.store(previous, std::memory_order_release);
            previous = nullptr;
        }
        fadeLength = fadePosition = 0;
        transitioning.store(false, std::memory_order_release);
    }
    void adoptReady() noexcept
    {
        if (previous != nullptr || retired.load(std::memory_order_acquire) != nullptr) return;
        if (auto* next = ready.exchange(nullptr, std::memory_order_acq_rel))
        {
            auto* old = active; active = next;
            if (old != nullptr) retired.store(old, std::memory_order_release);
        }
    }
    void beginEdit(std::uint64_t ticket, double rate) noexcept
    {
        if (active == nullptr || active->ticket != ticket || previous != nullptr
            || retired.load(std::memory_order_acquire) != nullptr
            || ready.load(std::memory_order_acquire) == nullptr) return;
        transitioning.store(true, std::memory_order_release);
        if (auto* next = ready.exchange(nullptr, std::memory_order_acq_rel))
        {
            // A file or host configuration request may race this block. Do not
            // crossfade incompatible generations. Return the candidate unless
            // a newer publication already occupies the slot.
            if (next->ticket != ticket)
            {
                Kernel* empty = nullptr;
                if (!ready.compare_exchange_strong(empty, next, std::memory_order_acq_rel))
                    retired.store(next, std::memory_order_release);
                transitioning.store(false, std::memory_order_release);
                return;
            }
            previous = active; active = next;
            fadeLength = std::max(2, static_cast<int>(std::lround(0.250 * rate)));
            fadePosition = 0;
            noteProcessedChunk();
        }
        else transitioning.store(false, std::memory_order_release);
    }
    // Complementary smoothstep: exact endpoints, no gain bump for identical
    // signals, one shared ramp for both channels, zero work outside a fade.
    void blend(float& left, float& right, float oldLeft, float oldRight) noexcept
    {
        if (previous == nullptr) return;
        const float t = static_cast<float>(fadePosition) / static_cast<float>(fadeLength - 1);
        const float a = t * t * (3.0f - 2.0f * t);
        if (fadePosition == 0) { left = oldLeft; right = oldRight; }
        else if (fadePosition < fadeLength - 1)
        {
            left = oldLeft * (1.0f - a) + left * a;
            right = oldRight * (1.0f - a) + right * a;
        }
        if (++fadePosition >= fadeLength) cancelTransition();
    }
private:
    std::atomic<Kernel*> ready { nullptr }, retired { nullptr };
    static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free,
                  "IR activity markers must be lock-free");
    std::atomic<bool> transitioning { false };
    std::atomic<std::uint64_t> progress { 0 };
    Kernel* active = nullptr;
    Kernel* previous = nullptr;
    int fadeLength = 0, fadePosition = 0;
};
}
