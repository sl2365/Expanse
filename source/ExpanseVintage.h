#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class VintageSpace { seventies, eighties, nineties, digital };
inline constexpr int vintageSpaceCount = 4;
inline constexpr auto vintageSpaceParameterId = "vintageSpace";
inline constexpr std::array<const char*, vintageSpaceCount> vintageSpaceNames {{"1970s", "1980s", "1990s", "Digital"}};
struct VintageProfile
{
    float scale, highRatio, bandwidth, modulationMs, densityPower, width, earlyLevel, lateLevel, trim;
    float recurrenceScale, earlySpread, diffusionPower, extraDiffusion;
    std::array<float,8> pathScale;
};
inline constexpr std::array<VintageProfile,vintageSpaceCount> vintageProfiles {{
    {0.72f,0.38f,1800.0f,0.05f,3.5f,0.28f,1.65f,0.75f,2.55f,1.8f,0.72f,3.0f,0.0f,{0.92f,1.13f,0.89f,1.03f,1.08f,0.96f,1.12f,0.91f}},
    {1.0f,0.82f,8200.0f,1.25f,1.0f,1.35f,0.75f,1.0f,1.0f,1.0f,1.0f,1.0f,0.0f,{1,1,1,1,1,1,1,1}},
    {0.95f,1.10f,12500.0f,0.23f,0.22f,1.60f,0.30f,1.20f,0.72f,0.50f,0.9f,0.40f,1.0f,{1.09f,0.91f,1.13f,0.94f,0.89f,1.11f,0.97f,1.04f}},
    {1.55f,1.35f,20000.0f,0.0f,1.8f,1.05f,1.8f,0.65f,0.78f,1.0f,1.25f,1.8f,0.0f,{0.87f,1.15f,1.06f,0.94f,1.12f,0.93f,1.08f,0.96f}}
}};
// Eight independently recirculating classic digital combs; era-specific input
// bandwidth, modulation, path geometry and absorption. Separate output diffusion.
// No historical hardware emulation or proprietary algorithm reproduction.
class Vintage
{
public:
    void prepare(double sampleRate, const Settings& initial, VintageSpace space = VintageSpace::eighties, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.37f) + 4);
        for (std::size_t i = 0; i < comb.size(); ++i)
            comb[i].prepare(static_cast<std::size_t>(rate * (combSeconds[i] * 14.0f + 0.002f)) + 4);
        for (std::size_t i = 0; i < ap.size(); ++i)
        {
            apDelay[i] = std::max(1.0f, std::round(rate * apSeconds[i]));
            ap[i].prepare(static_cast<std::size_t>(apDelay[i]*3.0f) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured = false;
        setSettings(initial, space, lowTime, highTime);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : comb) d.reset();
        for (auto& d : ap) d.reset();
        extraAwake = false;
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.0f); inputLow.fill(0.0f); inputLow2.fill(0.0f);
        phase = {{0.13f, 0.61f}};
        current = target;
    }
    void setSettings(const Settings& values, VintageSpace space = VintageSpace::eighties, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<VintageSpace>(std::clamp(static_cast<int>(space), 0, vintageSpaceCount-1));
        lowTime = std::clamp(lowTime*0.01f,0.5f,2.0f); highTime = std::clamp(highTime*0.01f,0.5f,2.0f);
        if (configured && values == previous && space == previousSpace && lowTime == previousLow && highTime == previousHigh) return;
        const auto& p = vintageProfiles[static_cast<std::size_t>(space)];
        const auto percent = [&](std::size_t i) { return std::clamp(values[i]*0.01f,0.0f,1.0f); };
        const float damp = percent(5), density = std::pow(percent(4),p.densityPower * 0.82f);
        target.size = acousticSize(percent(1))*p.scale;
        const float rt = std::clamp(values[0],0.1f,30.0f);
        const float rtLow = std::clamp(rt*lowTime,0.05f,30.0f);
        const float rtHigh = std::clamp(rt*highTime*p.highRatio*(1.0f-0.80f*damp*damp),0.05f,30.0f);
        for (std::size_t i=0;i<comb.size();++i)
        {
            target.delay[i] = std::max(1.0f,std::round(rate*combSeconds[i]*target.size*p.pathScale[i]*(1.0f+2.0f*(1.0f-density)*(1.0f-density))*p.recurrenceScale));
            const float seconds = target.delay[i]/rate;
            target.gain[i] = std::exp(-6.907755279f*seconds/rtLow);
            target.highGain[i] = std::exp(-6.907755279f*seconds/rtHigh);
        }
        target.excitation = acousticExcitation(target.gain,target.highGain,0.025f,0.015f);
        target.pre = rate*std::clamp(values[2],0.0f,500.0f)*0.001f;
        const float diffusion = p.diffusionPower == 1.0f ? percent(3) : std::pow(percent(3),p.diffusionPower);
        target.direct = std::cos(1.570796327f*diffusion); target.diffuse = std::sin(1.570796327f*diffusion);
        target.earlySpread = p.earlySpread;
        target.extraDiffusion = p.extraDiffusion * diffusion;
        target.density = density; target.extra = density*(0.5f+0.5f*density);
        target.norm = 0.70f/std::sqrt(2.0f+2.0f*target.extra*target.extra);
        target.damping = 1.0f-std::exp(-6.283185307f*std::min(rate*0.4f,6500.0f-5300.0f*damp*damp)/rate);
        target.inputCoeff = 1.0f-std::exp(-6.283185307f*std::min(rate*0.42f,p.bandwidth*(1.0f-0.42f*damp*damp))/rate);
        target.modSamples = rate*p.modulationMs*0.001f;
        const float width = std::clamp(values[6]*0.01f,0.0f,2.0f);
        target.width = (width<=1.0f?width:1.0f+1.4f*(width-1.0f))*p.width;
        target.widthNorm = target.width>1.0f?std::sqrt(2.0f/(1.0f+target.width*target.width)):1.0f;
        target.balance=percent(7); target.earlyLevel=p.earlyLevel; target.lateLevel=p.lateLevel; target.trim=p.trim;
        previous=values; previousSpace=space; previousLow=lowTime; previousHigh=highTime; configured=true;
    }
    Stereo process(float left, float right) noexcept
    {
        const auto smooth = [](float& a, float b, float k) { a += (b - a) * k; };
        smooth(current.size, target.size, slow);
        smooth(current.excitation,target.excitation,fast);
        current.pre += std::clamp((target.pre - current.pre) * slow, -0.45f, 0.45f);
        smooth(current.direct,target.direct,fast); smooth(current.diffuse,target.diffuse,fast); smooth(current.density, target.density, fast);
        smooth(current.extra, target.extra, fast); smooth(current.norm, target.norm, fast);
        smooth(current.damping, target.damping, fast); smooth(current.width, target.width, fast);
        smooth(current.balance, target.balance, fast);
        smooth(current.inputCoeff,target.inputCoeff,fast); smooth(current.modSamples,target.modSamples,fast);
        smooth(current.widthNorm,target.widthNorm,fast); smooth(current.earlyLevel,target.earlyLevel,fast);
        smooth(current.lateLevel,target.lateLevel,fast); smooth(current.trim,target.trim,fast);
        smooth(current.earlySpread,target.earlySpread,slow);
        smooth(current.extraDiffusion,target.extraDiffusion,fast);
        const auto predelay = [&](DelayLine& d, float x)
        {
            const float y = current.pre < 1.0f ? x + current.pre * (d.read(1.0f) - x) : d.read(current.pre);
            d.push(x); return y;
        };
        const float pl = predelay(pre[0], left), pr = predelay(pre[1], right);
        inputLow[0] += current.inputCoeff * (pl - inputLow[0]);
        inputLow[1] += current.inputCoeff * (pr - inputLow[1]);
        inputLow2[0] += current.inputCoeff * (inputLow[0]-inputLow2[0]);
        inputLow2[1] += current.inputCoeff * (inputLow[1]-inputLow2[1]);
        const float sizeSamples = rate * current.size;
        float el = 0.0f, er = 0.0f;
        for (std::size_t i = 0; i < earlySeconds.size(); ++i)
        {
            const float t = earlySeconds[i] * sizeSamples * current.earlySpread;
            const float l = early[0].read(t), r = early[1].read(t * 1.071f);
            const float w = earlyWeights[i] * (i < 3 ? 1.0f : current.density);
            el += w * (0.76f*l + 0.24f*r); er += w * (0.76f*r + 0.24f*l);
        }
        early[0].push(inputLow2[0]); early[1].push(inputLow2[1]);
        const auto allpass = [&](std::size_t i, float x, float g)
        {
            const float d = ap[i].read(std::max(1.0f,apDelay[i]*(0.40f+0.60f*std::min(current.size,4.0f))));
            const float y = d - g*x;
            ap[i].push(x + g*y); return y;
        };
        const auto scattered = inputDiffusion.process(inputLow2[0],inputLow2[1],current.diffuse,std::min(current.size,4.0f));
        const float xl=0.78f*scattered.left+0.22f*scattered.right;
        const float xr=0.78f*scattered.right+0.22f*scattered.left;
        // Two continuous triangle LFOs; delay excursions are bounded and
        // interpolation retains the feedback gain bound. No per-sample trig.
        phase[0] += 0.31f / rate; if (phase[0] >= 1.0f) phase[0] -= 1.0f;
        phase[1] += 0.43f / rate; if (phase[1] >= 1.0f) phase[1] -= 1.0f;
        const float ml = (1.0f - 4.0f*std::abs(phase[0] - 0.5f)) * current.modSamples;
        const float mr = (1.0f - 4.0f*std::abs(phase[1] - 0.5f)) * current.modSamples;
        std::array<float, 8> y {};
        for (std::size_t i = 0; i < comb.size(); ++i)
        {
            smooth(current.gain[i], target.gain[i], fast);
            smooth(current.highGain[i],target.highGain[i],fast);
            const float delta=target.delay[i]-current.delay[i];
            if (std::abs(delta)<0.002f) current.delay[i]=target.delay[i];
            else current.delay[i]+=std::clamp(delta*slow,-0.45f,0.45f);
            const bool rightBank = i >= 4;
            const float mod = (rightBank ? mr : ml) * ((i & 1u) ? -0.72f : 1.0f);
            y[i] = comb[i].read(std::max(1.0f,current.delay[i]+mod));
            low[i] += current.damping * (y[i] - low[i]);
            const float feedback=current.highGain[i]*y[i]+(current.gain[i]-current.highGain[i])*low[i];
            comb[i].push(std::clamp(0.24f*current.excitation*levelControl.excitationGain()*(rightBank?xr:xl)+feedback,-32.0f,32.0f));
        }
        const float ll=current.norm*(y[0]-y[1]+current.extra*(y[2]+y[3]));
        const float lr=current.norm*(y[4]-y[5]+current.extra*(y[6]+y[7]));
        const float dl=(1.0f-current.balance)*el*current.earlyLevel+current.balance*ll*current.lateLevel;
        const float dr=(1.0f-current.balance)*er*current.earlyLevel+current.balance*lr*current.lateLevel;
        float sl=allpass(2,allpass(1,allpass(0,dl,0.68f),-0.61f),0.54f);
        float sr=allpass(5,allpass(4,allpass(3,dr,0.68f),-0.61f),0.54f);
        // The 1990s voicing has two additional scattering stages per channel.
        // Run only while selected or fading; other eras omit these two stages.
        if (target.extraDiffusion > 0.0f || current.extraDiffusion > 0.0001f)
        {
            if (!extraAwake)
            {
                for (std::size_t i=6;i<ap.size();++i) ap[i].reset();
                extraAwake=true;
            }
            const float xl2=allpass(7,allpass(6,sl,0.73f),-0.69f);
            const float xr2=allpass(9,allpass(8,sr,0.73f),-0.69f);
            sl += current.extraDiffusion*(xl2-sl);
            sr += current.extraDiffusion*(xr2-sr);
        }
        else { extraAwake=false; current.extraDiffusion=0.0f; }
        const float l=current.direct*dl+current.diffuse*sl,r=current.direct*dr+current.diffuse*sr;
        const float mid=0.5f*(l+r),side=0.5f*(l-r)*current.width;
        return levelControl.process(left,right,{3.15f*current.widthNorm*current.trim*(mid+side),3.15f*current.widthNorm*current.trim*(mid-side)});
    }
private:
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    struct Coefficients
    {
        float excitation=1, size=1,pre=0,direct=1,diffuse=0,density=0,extra=0,norm=1,damping=1,width=1,widthNorm=1,balance=0.7f,inputCoeff=1,modSamples=0,earlyLevel=1,lateLevel=1,trim=1,earlySpread=1,extraDiffusion=0;
        std::array<float,8> gain{},highGain{},delay{};
    } current, target;
    static constexpr std::array<float,8> combSeconds {{0.0297f,0.0371f,0.0411f,0.0437f,0.0313f,0.0389f,0.0449f,0.0473f}};
    static constexpr std::array<float,10> apSeconds {{0.0047f,0.0113f,0.0017f,0.0053f,0.0127f,0.0023f,0.0173f,0.0257f,0.0191f,0.0289f}};
    static constexpr std::array<float,8> earlySeconds {{0.0043f,0.0097f,0.0161f,0.0239f,0.0311f,0.0427f,0.0541f,0.0673f}};
    static constexpr std::array<float,8> earlyWeights {{0.26f,-0.21f,0.19f,-0.14f,0.12f,0.10f,-0.08f,0.06f}};
    std::array<DelayLine,2> pre, early;
    std::array<DelayLine,8> comb;
    std::array<DelayLine,10> ap;
    std::array<float,8> low {};
    std::array<float,10> apDelay {};
    std::array<float,2> inputLow {}, inputLow2 {}, phase {};
    Settings previous {};
    VintageSpace previousSpace=VintageSpace::eighties;
    float previousLow=1,previousHigh=1;
    bool configured = false, extraAwake = false;
    float rate=44100.0f, fast=0.001f, slow=0.0002f;
};
}
