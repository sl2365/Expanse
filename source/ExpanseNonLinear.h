#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
// Gated digital reverb: independent diffused stereo comb banks, followed
// by a retriggerable hold/release envelope driven by the pre-delayed input.
// DECAY is the gate duration after the excitation, not an exponential RT60.
class NonLinear
{
public:
    void prepare(double sampleRate, const Settings& settings)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.075f) + 4);
        for (std::size_t i = 0; i < comb.size(); ++i)
            comb[i].prepare(static_cast<std::size_t>(rate * times[i] * 1.55f) + 4);
        for (std::size_t i = 0; i < scatter.size(); ++i)
        {
            scatterDelay[i] = std::max(1.0f, std::round(rate * scatterTimes[i]));
            scatter[i].prepare(static_cast<std::size_t>(scatterDelay[i]) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        peakRelease = std::exp(-1.0f / (0.15f * rate));
        openStep = 1.0f / (0.003f * rate);
        configured = false;
        setSettings(settings);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        clearTank();
        current = target;
        elapsed = 0; peak = envelope = 0.0f;
    }
    void setSettings(const Settings& values) noexcept
    {
        if (configured && values == previous) return;
        const auto percent = [&](std::size_t i) { return std::clamp(values[i] * 0.01f, 0.0f, 1.0f); };
        if (!configured || values[0] != previous[0] || values[1] != previous[1])
        {
            target.duration = std::clamp(values[0], 0.1f, 30.0f) * rate;
            target.size = 0.45f + 1.10f * percent(1);
            // Keep energy present until the gate shuts, with stable loop gains.
            const float rt = 3.0f * target.duration / rate;
            for (std::size_t i = 0; i < comb.size(); ++i)
            {
                target.gain[i] = std::exp(-6.907755279f * times[i] * target.size / rt);
                target.excite[i] = 0.6f * std::sqrt(std::max(0.015f, 1.0f - target.gain[i]*target.gain[i]));
            }
        }
        target.pre = rate * std::clamp(values[2], 0.0f, 500.0f) * 0.001f;
        target.diffusion = 0.08f + 0.65f * percent(3);
        target.density = 0.12f + 0.88f * percent(4);
        if (!configured || values[5] != previous[5])
        {
            const float damping = percent(5);
            const float cutoff = std::min(rate * 0.45f, 16000.0f * std::pow(0.065f, damping));
            target.damping = damping == 0.0f ? 1.0f : 1.0f - std::exp(-6.283185307f * cutoff / rate);
        }
        target.width = std::clamp(values[6] * 0.01f, 0.0f, 2.0f);
        target.balance = percent(7);
        previous = values; configured = true;
    }
    Stereo process(float left, float right) noexcept
    {
        const auto smooth = [](float& x, float y, float k) { x += (y-x)*k; };
        smooth(current.duration,target.duration,slow);
        smooth(current.size,target.size,slow);
        current.pre += std::clamp((target.pre-current.pre)*slow,-0.45f,0.45f);
        smooth(current.diffusion,target.diffusion,fast);
        smooth(current.density,target.density,fast);
        smooth(current.damping,target.damping,fast);
        smooth(current.width,target.width,fast);
        smooth(current.balance,target.balance,fast);
        for (std::size_t i=0;i<comb.size();++i)
        { smooth(current.gain[i],target.gain[i],fast); smooth(current.excite[i],target.excite[i],fast); }
        const auto predelay = [&](DelayLine& d,float x)
        {
            const float y = current.pre < 1.0f ? x+current.pre*(d.read(1.0f)-x) : d.read(current.pre);
            d.push(x); return y;
        };
        const float l=predelay(pre[0],left), r=predelay(pre[1],right);
        const float magnitude=std::max(std::abs(l),std::abs(r));
        peak=std::max(magnitude,peak*peakRelease);
        if (magnitude > std::max(1.0e-12f,0.001f*peak)) { elapsed=0; tankAwake=true; }
        else if (elapsed < static_cast<int>(rate*31.0f)) ++elapsed;
        if (!tankAwake) return {};
        // Hold until the last short release. Retriggering opens smoothly.
        const float release=std::min(current.duration*0.22f,rate*0.080f);
        const float desired=std::clamp((current.duration-static_cast<float>(elapsed))/release,0.0f,1.0f);
        envelope += std::clamp(desired-envelope,-1.0f,openStep);
        if (desired == 0.0f && envelope == 0.0f) { clearTank(); return {}; }
        const float scale=current.size*rate;
        float el=0,er=0;
        for (std::size_t i=0;i<earlyTimes.size();++i)
        {
            const float a=early[0].read(earlyTimes[i]*scale), b=early[1].read(earlyTimes[i]*scale*1.06f);
            const float w=earlyWeights[i]*(i<2?1.0f:current.density);
            el+=w*(0.8f*a+0.2f*b); er+=w*(0.8f*b+0.2f*a);
        }
        early[0].push(l); early[1].push(r);
        float dl=l,dr=r;
        for (std::size_t i=0;i<3;++i)
        {
            const auto allpass = [&](std::size_t k,float x)
            {
                const float delayed=scatter[k].read(scatterDelay[k]);
                const float y=delayed-current.diffusion*x;
                scatter[k].push(x+current.diffusion*y); return y;
            };
            dl=allpass(i,dl); dr=allpass(i+3,dr);
        }
        float ll=0,lr=0;
        for (std::size_t i=0;i<comb.size();++i)
        {
            const float y=comb[i].read(times[i]*scale);
            low[i]+=current.damping*(y-low[i]);
            const bool a=i%2==0;
            const float input=a?0.83f*dl+0.17f*dr:0.17f*dl+0.83f*dr;
            const float weight=i<2?1.0f:current.density;
            comb[i].push(std::clamp(current.excite[i]*input*weight+current.gain[i]*low[i],-32.0f,32.0f));
            ll+=(a?0.68f:0.24f)*weight*y;
            lr+=(a?0.24f:0.68f)*weight*y;
        }
        const float wl=el+current.balance*(ll-el), wr=er+current.balance*(lr-er);
        const float mid=0.5f*(wl+wr),side=0.5f*(wl-wr)*current.width;
        return {2.0f*envelope*(mid+side),2.0f*envelope*(mid-side)};
    }
private:
    void clearTank() noexcept
    {
        for(auto& d:early) d.reset();
        for(auto& d:comb) d.reset();
        for(auto& d:scatter) d.reset();
        low.fill(0.0f); tankAwake=false;
    }
    static constexpr std::array<float,4> times {{0.0197f,0.0271f,0.0353f,0.0439f}};
    static constexpr std::array<float,6> scatterTimes {{0.0037f,0.0061f,0.0097f,0.0043f,0.0073f,0.0113f}};
    static constexpr std::array<float,6> earlyTimes {{0.0031f,0.0073f,0.0127f,0.0193f,0.0259f,0.0391f}};
    static constexpr std::array<float,6> earlyWeights {{0.31f,-0.24f,0.21f,-0.17f,0.13f,-0.09f}};
    struct Coefficients
    {
        float duration=88200,size=1,pre=0,diffusion=0.5f,density=0.75f,damping=1,width=1,balance=0.7f;
        std::array<float,4> gain {},excite {};
    } current,target;
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,4> comb;
    std::array<DelayLine,6> scatter;
    std::array<float,6> scatterDelay {};
    std::array<float,4> low {};
    Settings previous {};
    float rate=44100,fast=0.001f,slow=0.0002f,peakRelease=0.999f,openStep=0.01f,peak=0,envelope=0;
    int elapsed=0;
    bool configured=false,tankAwake=false;
};
}
