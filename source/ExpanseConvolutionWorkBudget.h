#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace expansefx::reverb
{
// Worker-only pacing. Short previews keep the normal 100 ms polling rate;
// expensive measurements get breathing room. Never change the actual IR data.
class ConvolutionWorkBudget
{
public:
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    using Milliseconds = std::chrono::milliseconds;

    bool mayStart(Time now, bool handoffBusy, std::uint64_t progress) noexcept
    {
        if (!handoffBusy)
            waitingForHandoff = false;
        else if (!waitingForHandoff || progress != lastProgress)
        {
            waitingForHandoff = true;
            lastProgress = progress;
            lastHandoffActivity = now;
        }
        // A host that stops callbacks mid-transition must not permanently
        // block edits/export. Resume after a bounded period without progress.
        return now >= nextWork && (!waitingForHandoff
            || now - lastHandoffActivity >= Milliseconds(500));
    }

    void completed(Time start, Time finish) noexcept
    {
        // Aim for roughly one third worker duty cycle during expensive edits.
        // The existing polling wait supplies at least 100 ms of this pause.
        // Cap the extra delay so long IRs still make visible progress.
        const auto work = std::chrono::duration_cast<Milliseconds>(finish - start);
        nextWork = finish + std::clamp(work * 2, Milliseconds(100), Milliseconds(750));
    }
private:
    Time nextWork = Time::min(), lastHandoffActivity {};
    std::uint64_t lastProgress = 0;
    bool waitingForHandoff = false;
};
}
