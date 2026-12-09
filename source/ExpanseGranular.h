#pragma once
#include "ExpanseRoom.h"
#include <cstdint>

namespace expansefx::reverb
{
enum class GranularSpace { classic, fragment, scatter, swarm };
inline constexpr int granularSpaceCount = 4;
inline constexpr auto granularSpaceParameterId = "granularSpace";
inline constexpr std::array<const char*, granularSpaceCount> granularSpaceNames {{ "Classic", "Fragment", "Scatter", "Swarm" }};
struct GranularProfile
{
    float spacing, earlySpacing, duration, age, jitter, reverse, densityScale, absorption, width, earlyLevel, lateLevel, balanceBias, trim, toneHz, toneMix;
};
inline constexpr std::array<GranularProfile, granularSpaceCount> granularProfiles {{
    {1.f,1.f,1.f,1.f,1.f,1.f,1.f,1.f,1.f,1.f,1.f,0.f,1.f,1800.f,0.f},
    {.58f,.85f,.26f,.45f,.55f,.20f,.45f,1.8f,.48f,1.45f,.78f,-.19f,.88f,7000.f,0.f},
    {1.10f,1.22f,.65f,1.45f,2.0f,2.2f,.85f,1.4f,1.65f,.66f,1.12f,.07f,.65f,5000.f,0.f},
    {1.65f,1.25f,1.65f,1.65f,.25f,.65f,1.33f,.48f,1.35f,.23f,1.30f,.25f,1.10f,1500.f,.6f}
}};
// A recirculating four-line source feeds a stereo granular resynthesiser.
// Independent, overlapping grains latch randomised positions, lengths and
// playback rates at each restart. Reverse grains are bounded by the history.
// The granular pickup is outside the feedback loop for predictable stability.
class Granular
{
    struct Grain
    {
        float phase=0, step=0, age=0, ageStep=0;
    };
    struct Coefficients
    {
        float excitation=1,size=1, pre=0, diffusion=.75f, density=.75f, damping=1, width=1, balance=.7f, grainLength=1, scatter=1;
        std::array<float,4> gain{}, highGain{};
    } current,target;
public:
    void prepare(double sampleRate, const Settings& settings, GranularSpace space = GranularSpace::classic, float loTime = 100.f, float hiTime = 100.f, float grainSize = 50.f, float scatter = 50.f)
    {
        rate=static_cast<float>(std::max(8000.0,sampleRate));
        for(auto& d:pre) d.prepare(static_cast<std::size_t>(rate*0.500f)+4);
        for(auto& d:early) d.prepare(static_cast<std::size_t>(rate*.33f)+4);
        for(std::size_t i=0;i<tank.size();++i)
            tank[i].prepare(static_cast<std::size_t>(rate*times[i]*2.5f*1.65f)+4);
        for(auto& d:history) d.prepare(static_cast<std::size_t>(rate*3.0f)+4);
        fast=1-std::exp(-1.0f/(.020f*rate));
        slow=1-std::exp(-1.0f/(.100f*rate));
        bandPole=1.f-std::exp(-6.283185307f*700.f/rate);
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured=false; setSettings(settings,space,loTime,hiTime,grainSize,scatter); reset();
    }
    void reset() noexcept
    {
        for(auto& d:pre) d.reset();
        for(auto& d:early) d.reset();
        for(auto& d:tank) d.reset();
        for(auto& d:history) d.reset();
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0); bandLow.fill(0); tone.fill(0); current=target; rng=0x91e10da5u;
        for(std::size_t ch=0;ch<2;++ch)
            for(std::size_t i=0;i<4;++i)
                startGrain(grains[ch][i],static_cast<float>((i*2+(i>=2?1:0))%4)*.25f + (ch? .125f:0.f));
    }
    void setSettings(const Settings& s, GranularSpace space = GranularSpace::classic, float loTime = 100.f, float hiTime = 100.f, float grainSize = 50.f, float scatter = 50.f) noexcept
    {
        const int nextSpace=std::clamp(static_cast<int>(space),0,granularSpaceCount-1);
        const float loRatio=std::clamp(loTime*.01f,.5f,2.f), hiRatio=std::clamp(hiTime*.01f,.5f,2.f);
        const bool first=!configured || nextSpace!=selectedSpace;
        const bool bandChanged=loRatio!=previousLo || hiRatio!=previousHi;
        const float lengthAmount=std::clamp(grainSize,0.f,100.f);
        const float scatterAmount=std::clamp(scatter,0.f,100.f);
        const float lengthScale=lengthAmount<=50.f?1.f+.017f*(lengthAmount-50.f):1.f+.03f*(lengthAmount-50.f);
        const float scatterScale=scatterAmount<=50.f?1.f+.02f*(scatterAmount-50.f):1.f+.04f*(scatterAmount-50.f);
        if(!first && !bandChanged && s==previous && lengthScale==target.grainLength && scatterScale==target.scatter) return;
        target.grainLength=lengthScale; target.scatter=scatterScale;
        selectedSpace=nextSpace;
        const auto& profile=granularProfiles[static_cast<std::size_t>(selectedSpace)];
        if(first) toneCoefficient=1.f-std::exp(-6.283185307f*std::min(profile.toneHz,rate*.45f)/rate);
        const auto pct=[&](std::size_t i){return std::clamp(s[i]*.01f,0.f,1.f);};
        if(first || bandChanged || s[0]!=previous[0] || s[1]!=previous[1])
        {
            target.size=acousticSize(pct(1))*profile.spacing;
            const float rt=std::clamp(s[0],.1f,30.f);
            for(std::size_t i=0;i<tank.size();++i)
            {
                const float loss=-6.907755279f*times[i]*target.size;
                target.gain[i]=std::exp(loss/std::min(30.f,rt*loRatio));
                target.highGain[i]=std::exp(loss/std::min(30.f,rt*hiRatio));
            }
        }
        target.excitation=acousticExcitation(target.gain,target.highGain,.025f,.015f);
        target.pre=rate*std::clamp(s[2],0.f,500.0f)*.001f;
        target.diffusion=pct(3); target.density=std::min(1.f,(nextSpace==1?pct(4):std::pow(pct(4),.75f))*profile.densityScale);
        if(first || hiRatio!=previousHi || s[5]!=previous[5])
        {
            const float d=pct(5),cut=std::min(rate*.45f,18000.f*std::pow(.075f,d*d)*profile.absorption*hiRatio*hiRatio);
            target.damping=d==0 && profile.absorption==1.f && hiRatio>=1.f?1.f:1-std::exp(-6.283185307f*cut/rate);
        }
        target.width=std::clamp(s[6]*.01f,0.f,2.f)*profile.width;
        target.balance=std::clamp(pct(7)+profile.balanceBias*pct(7)*(1.f-pct(7))*4.f,0.f,1.f);
        configured=true; previous=s; previousLo=loRatio; previousHi=hiRatio;
    }
    Stereo process(float left,float right) noexcept
    {
        const auto& profile=granularProfiles[static_cast<std::size_t>(selectedSpace)];
        const auto smooth=[](float& a,float b,float k){a+=(b-a)*k;};
        smooth(current.size,target.size,slow);
        smooth(current.excitation,target.excitation,fast);
        current.pre+=std::clamp((target.pre-current.pre)*slow,-.45f,.45f);
        smooth(current.diffusion,target.diffusion,fast); smooth(current.density,target.density,fast);
        smooth(current.damping,target.damping,fast); smooth(current.width,target.width,fast);
        smooth(current.balance,target.balance,fast);
        smooth(current.grainLength,target.grainLength,fast); smooth(current.scatter,target.scatter,fast);
        const auto predelay=[&](DelayLine& d,float x){
            const float y=current.pre<1.f?x+current.pre*(d.read(1.f)-x):d.read(current.pre); d.push(x); return y;
        };
        const float pl=predelay(pre[0],left),pr=predelay(pre[1],right),scale=rate*current.size;
        float el=0,er=0;
        for(std::size_t i=0;i<earlyTimes.size();++i)
        {
            const float l=early[0].read(earlyTimes[i]*scale*profile.earlySpacing),r=early[1].read(earlyTimes[i]*scale*profile.earlySpacing*1.09f);
            const float w=earlyWeights[i]*(i<2?1.f:current.density);
            el+=w*(.8f*l+.2f*r); er+=w*(.8f*r+.2f*l);
        }
        early[0].push(pl); early[1].push(pr);
        std::array<float,4> v{},fb{};
        for(std::size_t i=0;i<4;++i)
        {
            smooth(current.gain[i],target.gain[i],fast); smooth(current.highGain[i],target.highGain[i],fast);
            v[i]=tank[i].read(times[i]*scale);
            low[i]+=current.damping*(v[i]-low[i]);
            bandLow[i]+=bandPole*(low[i]-bandLow[i]);
            fb[i]=current.highGain[i]*low[i]+(current.gain[i]-current.highGain[i])*bandLow[i];
        }
        // Energy-preserving Hadamard scattering, damped on each recirculation.
        const float a=fb[0]+fb[1],b=fb[0]-fb[1],c=fb[2]+fb[3],d=fb[2]-fb[3];
        // Compensate near-unity feedback and actual excessive wet buildup,
        // without attenuating the recirculating tail.
        const auto scattered=inputDiffusion.process(pl,pr,.75f*current.diffusion,std::min(current.size,4.f));
        const float xl=scattered.left,xr=scattered.right;
        const float ex=.40f*current.excitation*levelControl.excitationGain();
        tank[0].push(std::clamp(ex*xl+.5f*(a+c),-32.f,32.f));
        tank[1].push(std::clamp(ex*xr+.5f*(b+d),-32.f,32.f));
        tank[2].push(std::clamp(ex*xr+.5f*(a-c),-32.f,32.f));
        tank[3].push(std::clamp(-ex*xl+.5f*(b-d),-32.f,32.f));
        std::array<float,2> late{};
        for(std::size_t ch=0;ch<2;++ch)
        {
            float weighted=0,weights=0;
            for(std::size_t i=0;i<4;++i)
            {
                auto& g=grains[ch][i];
                // Smoothstep-shaped parabolic window with zero boundary slope.
                const float window=4.f*g.phase*(1.f-g.phase);
                const float w=window*window*(3.f-2.f*window)*(i<2?1.f:current.density);
                if(w>0.f) {weighted+=w*history[ch].read(g.age); weights+=w;}
                g.phase+=g.step; g.age+=g.ageStep;
                if(g.phase>=1.f) startGrain(g,0.f);
            }
            late[ch]=1.10f*weighted/std::max(1.f,weights);
        }
        history[0].push(.5f*(v[0]-v[1]+v[2]+v[3]));
        history[1].push(.5f*(v[0]+v[1]-v[2]+v[3]));
        el*=profile.earlyLevel; er*=profile.earlyLevel;
        const float l=el+current.balance*(late[0]*profile.lateLevel-el),r=er+current.balance*(late[1]*profile.lateLevel-er);
        const float mid=.5f*(l+r),side=.5f*(l-r)*current.width;
        const float widthNorm=current.width>1.f?1.f/(.5f+.5f*current.width):1.f;
        Stereo result{3.25f*widthNorm*(mid+side)*profile.trim,3.25f*widthNorm*(mid-side)*profile.trim};
        if(profile.toneMix>0.f)
        {
            tone[0]+=toneCoefficient*(result.left-tone[0]); tone[1]+=toneCoefficient*(result.right-tone[1]);
            result.left+=profile.toneMix*(tone[0]-result.left); result.right+=profile.toneMix*(tone[1]-result.right);
        }
        return levelControl.process(left,right,result);
    }
private:
    float random() noexcept
    {
        rng^=rng<<13; rng^=rng>>17; rng^=rng<<5;
        return static_cast<float>(rng>>8)*(1.f/16777216.f);
    }
    void startGrain(Grain& g,float phase) noexcept
    {
        const auto& profile=granularProfiles[static_cast<std::size_t>(selectedSpace)];
        const float diffusion=current.diffusion;
        const float duration=rate*(.035f+.055f*diffusion)*(.8f+.2f*current.size)*profile.duration*current.grainLength;
        // Latch grain rate and position; a minority play backwards.
        // Zero scatter gives coherent forward grains; high scatter also increases
        // reverse events, rather than just subtly varying their playback rate.
        const float reverseChance=std::min(.85f,.30f*diffusion*profile.reverse*current.scatter);
        const float speed=random()<reverseChance?-1.f:std::clamp(1.f+(random()*2.f-1.f)*(.04f+.16f*diffusion)*profile.jitter*current.scatter,.35f,2.2f);
        const float position=random();
        const float scattered=current.scatter==1.f?position:(.5f+(position-.5f)*current.scatter);
        // Extend the pickup range in both directions without piling random
        // positions up at the old endpoints. Keep the history age positive.
        const float age=rate*std::max(.002f,.032f+(.022f+.065f*diffusion)*scattered)*current.size*profile.age;
        g.phase=phase; g.step=1.f/duration; g.ageStep=1.f-speed;
        g.age=std::max(2.f,age)+phase*duration*g.ageStep;
        // Forward reads cannot catch up with the write head, even at small SIZE.
        if(g.ageStep<0) g.age=std::max(g.age,2.f-(1.f-phase)*duration*g.ageStep);
    }
    static constexpr std::array<float,4> times{{.0311f,.0479f,.0637f,.0793f}};
    static constexpr std::array<float,5> earlyTimes{{.0049f,.0117f,.0233f,.0391f,.0569f}};
    static constexpr std::array<float,5> earlyWeights{{.27f,-.20f,.15f,.12f,-.08f}};
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    std::array<DelayLine,2> pre,early,history;
    std::array<DelayLine,4> tank;
    std::array<std::array<Grain,4>,2> grains{};
    std::array<float,4> low{},bandLow{};
    std::array<float,2> tone{};
    float bandPole=1.f,toneCoefficient=1.f,previousLo=1.f,previousHi=1.f;
    int selectedSpace=0;
    Settings previous{};
    std::uint32_t rng=0x91e10da5u;
    bool configured=false;
    float rate=44100,fast=.001f,slow=.0002f;
};
}
