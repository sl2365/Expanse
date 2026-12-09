#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class AmbienceSpace { booth, natural, reflective, wide };
inline constexpr int ambienceSpaceCount = 4;
inline constexpr auto ambienceSpaceParameterId = "ambienceSpace";
inline constexpr std::array<const char*, ambienceSpaceCount> ambienceSpaceNames {{"Booth", "Natural", "Reflective", "Wide"}};
struct AmbienceProfile
{
    float scale, highRatio, brightness, densityPower, width, earlyLevel, lateLevel, trim;
    std::array<float,4> pathScale;
};
inline constexpr std::array<AmbienceProfile, ambienceSpaceCount> ambienceProfiles {{
    {0.48f,0.32f,0.42f,0.65f,0.45f,1.30f,0.60f,2.13f, {0.89f,1.05f,0.94f,1.07f}},
    {1.00f,0.85f,1.00f,1.00f,1.00f,1.00f,1.00f,1.0f, {1,1,1,1}},
    {1.65f,1.25f,1.45f,3.00f,0.75f,1.55f,0.82f,0.99f, {1.17f,0.92f,1.09f,0.97f}},
    {2.20f,0.75f,0.90f,0.50f,1.65f,0.65f,1.10f,1.37f, {0.92f,1.17f,1.04f,1.13f}}
}};
// Short independent combs, distributed pickups and separate wet diffusion.
// Loss-compensated excitation, band-specific feedback loss and no allocations in process.
class Ambience
{
public:
    void prepare(double sampleRate, const Settings& initial, AmbienceSpace space = AmbienceSpace::natural, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.16f) + 4);
        for (std::size_t i = 0; i < comb.size(); ++i)
            comb[i].prepare(static_cast<std::size_t>(rate * combSeconds[i] * 20.0f) + 4);
        for (std::size_t i = 0; i < diffuser.size(); ++i)
        {
            apDelay[i] = std::max(1.0f, std::round(rate * apSeconds[i]));
            diffuser[i].prepare(static_cast<std::size_t>(apDelay[i]*3.0f) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        tonePole = 1.0f - std::exp(-6.283185307f * 1800.0f / rate);
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured = false; setSettings(initial, space, lowTime, highTime); reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : comb) d.reset();
        for (auto& d : diffuser) d.reset();
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.0f); toneLow.fill(0.0f); current = target;
    }
    void setSettings(const Settings& values, AmbienceSpace space = AmbienceSpace::natural, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<AmbienceSpace>(std::clamp(static_cast<int>(space),0,ambienceSpaceCount-1));
        lowTime = std::clamp(lowTime*0.01f,0.5f,2.0f); highTime = std::clamp(highTime*0.01f,0.5f,2.0f);
        if (configured && values == previous && space == previousSpace && lowTime == previousLow && highTime == previousHigh) return;
        const auto& p = ambienceProfiles[static_cast<std::size_t>(space)];
        const auto percent = [&](std::size_t i) { return std::clamp(values[i]*0.01f,0.0f,1.0f); };
        const float density = std::pow(percent(4),p.densityPower*0.78f), damp = percent(5);
        target.size = acousticSize(percent(1))*p.scale;
        const float rt = std::clamp(values[0],0.1f,30.0f);
        const float rtLow = std::clamp(rt*lowTime,0.05f,30.0f);
        const float rtHigh = std::clamp(rt*highTime*p.highRatio*(1.0f-0.78f*damp*damp),0.05f,30.0f);
        for (std::size_t i=0;i<comb.size();++i)
        {
            target.delay[i] = std::max(1.0f,std::round(rate*combSeconds[i]*target.size*p.pathScale[i]*(1.0f+2.0f*(1.0f-density)*(1.0f-density))));
            const float seconds = target.delay[i]/rate;
            target.gain[i] = std::exp(-6.907755279f*seconds/rtLow);
            target.highGain[i] = std::exp(-6.907755279f*seconds/rtHigh);
        }
        target.excitation = acousticExcitation(target.gain,target.highGain,0.004f,0.002f);
        target.pre = rate*std::clamp(values[2],0.0f,500.0f)*0.001f;
        target.direct = std::cos(1.570796327f*percent(3)); target.diffuse = std::sin(1.570796327f*percent(3));
        target.scatter = percent(3);
        target.density = density; target.extra = density*density;
        target.norm = 1.0f/std::sqrt(1.0f+2.0f*target.extra*target.extra);
        target.damping = 1.0f-std::exp(-6.283185307f*std::min(rate*0.4f,6200.0f-5000.0f*damp*damp)/rate);
        target.brightness = p.brightness*(1.0f-0.45f*damp*damp);
        const float width = std::clamp(values[6]*0.01f,0.0f,2.0f);
        target.width = (width <= 1.0f ? width : 1.0f+1.4f*(width-1.0f))*p.width;
        target.widthNorm = target.width>1.0f ? std::sqrt(2.0f/(1.0f+target.width*target.width)) : 1.0f;
        target.balance = percent(7); target.earlyLevel = p.earlyLevel; target.lateLevel = p.lateLevel; target.trim = p.trim;
        previous=values; previousSpace=space; previousLow=lowTime; previousHigh=highTime; configured=true;
    }
    Stereo process(float left,float right) noexcept
    {
        const auto smooth=[](float& a,float b,float k){a+=(b-a)*k;};
        smooth(current.size,target.size,slow);
        current.pre+=std::clamp((target.pre-current.pre)*slow,-0.45f,0.45f);
        smooth(current.excitation,target.excitation,fast); smooth(current.scatter,target.scatter,fast);
        smooth(current.direct,target.direct,fast); smooth(current.diffuse,target.diffuse,fast);
        smooth(current.density,target.density,fast); smooth(current.extra,target.extra,fast); smooth(current.norm,target.norm,fast);
        smooth(current.damping,target.damping,fast); smooth(current.brightness,target.brightness,fast);
        smooth(current.width,target.width,fast); smooth(current.widthNorm,target.widthNorm,fast);
        smooth(current.balance,target.balance,fast); smooth(current.earlyLevel,target.earlyLevel,fast); smooth(current.lateLevel,target.lateLevel,fast); smooth(current.trim,target.trim,fast);
        const auto predelay=[&](DelayLine& d,float x){const float y=current.pre<1.0f?x+current.pre*(d.read(1.0f)-x):d.read(current.pre);d.push(x);return y;};
        const float pl=predelay(pre[0],left),pr=predelay(pre[1],right);
        float el=0,er=0;
        for(std::size_t i=0;i<earlySeconds.size();++i)
        {
            const float t=earlySeconds[i]*rate*current.size;
            const float l=early[0].read(t),r=early[1].read(t*1.083f);
            const float w=earlyWeights[i]*(i<2?1.0f:current.density);
            el+=w*(0.83f*l+0.17f*r); er+=w*(0.83f*r+0.17f*l);
        }
        early[0].push(pl); early[1].push(pr);
        const auto scattered = inputDiffusion.process(pl,pr,0.65f*current.scatter,std::min(current.size,4.0f));
        const float xl=scattered.left,xr=scattered.right;
        const std::array<float,4> excitation{{0.8f*xl+0.2f*xr,0.2f*xl+0.8f*xr,0.65f*xl+0.35f*xr,0.35f*xl+0.65f*xr}};
        std::array<float,4> y{},pick{};
        for(std::size_t i=0;i<comb.size();++i)
        {
            const float delta=target.delay[i]-current.delay[i];
            if(std::abs(delta)<0.002f) current.delay[i]=target.delay[i]; else current.delay[i]+=std::clamp(delta*slow,-0.45f,0.45f);
            smooth(current.gain[i],target.gain[i],fast); smooth(current.highGain[i],target.highGain[i],fast);
            y[i]=comb[i].read(current.delay[i]);
            low[i]+=current.damping*(y[i]-low[i]);
            const float feedback=current.highGain[i]*y[i]+(current.gain[i]-current.highGain[i])*low[i];
            pick[i]=0.66f*y[i]+current.extra*(0.48f*comb[i].read(current.delay[i]*0.37f)-0.38f*comb[i].read(current.delay[i]*0.71f));
            comb[i].push(std::clamp(0.20f*current.excitation*levelControl.excitationGain()*excitation[i]+feedback,-32.0f,32.0f));
        }
        const float ll=current.norm*(pick[0]+0.38f*pick[1]+current.extra*(pick[2]-0.55f*pick[3]));
        const float lr=current.norm*(pick[1]+0.38f*pick[0]+current.extra*(pick[3]-0.55f*pick[2]));
        const float dl=(1.0f-current.balance)*el*current.earlyLevel+current.balance*ll*current.lateLevel*1.12f;
        const float dr=(1.0f-current.balance)*er*current.earlyLevel+current.balance*lr*current.lateLevel*1.12f;
        const auto ap=[&](std::size_t i,float x,float g){const float d=diffuser[i].read(std::max(1.0f,apDelay[i]*(0.40f+0.60f*std::min(current.size,4.0f))));const float out=d-g*x;diffuser[i].push(x+g*out);return out;};
        const float sl=ap(3,ap(2,ap(1,ap(0,dl,0.62f),-0.58f),0.53f),-0.47f);
        const float sr=ap(7,ap(6,ap(5,ap(4,dr,0.62f),-0.58f),0.53f),-0.47f);
        const float rawL=current.direct*dl+current.diffuse*sl,rawR=current.direct*dr+current.diffuse*sr;
        toneLow[0]+=tonePole*(rawL-toneLow[0]);toneLow[1]+=tonePole*(rawR-toneLow[1]);
        const float l=toneLow[0]+current.brightness*(rawL-toneLow[0]),r=toneLow[1]+current.brightness*(rawR-toneLow[1]);
        const float mid=0.5f*(l+r),side=0.5f*(l-r)*current.width;
        return levelControl.process(left,right,{3.2f*current.widthNorm*current.trim*(mid+side),3.2f*current.widthNorm*current.trim*(mid-side)});
    }
private:
    struct Coefficients
    {
        float excitation=1,scatter=0,size=1,pre=0,direct=1,diffuse=0,density=0,extra=0,norm=1,damping=1,brightness=1,width=1,widthNorm=1,balance=0.7f,earlyLevel=1,lateLevel=1,trim=1;
        std::array<float,4> gain{},highGain{},delay{};
    } current,target;
    static constexpr std::array<float,4> combSeconds{{0.0079f,0.0113f,0.0157f,0.0191f}};
    static constexpr std::array<float,8> apSeconds{{0.0011f,0.0037f,0.0053f,0.0071f,0.0017f,0.0043f,0.0061f,0.0083f}};
    static constexpr std::array<float,10> earlySeconds{{0.0011f,0.0023f,0.0037f,0.0051f,0.0067f,0.0089f,0.0119f,0.0143f,0.0181f,0.0233f}};
    static constexpr std::array<float,10> earlyWeights{{0.32f,-0.24f,0.20f,0.16f,-0.15f,0.13f,0.11f,-0.09f,0.08f,0.06f}};
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,4> comb;
    std::array<DelayLine,8> diffuser;
    std::array<float,8> apDelay{};
    std::array<float,4> low{};
    std::array<float,2> toneLow{};
    Settings previous{};
    AmbienceSpace previousSpace=AmbienceSpace::natural;
    float previousLow=1,previousHigh=1;
    bool configured=false;
    float rate=44100,fast=0.001f,slow=0.0002f,tonePole=1;
};
}
