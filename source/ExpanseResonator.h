#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class ResonatorSpace { bells, harmonic, metallic, strings };
inline constexpr int resonatorSpaceCount = 4;
inline constexpr auto resonatorSpaceParameterId = "resonatorSpace";
inline constexpr std::array<const char*, resonatorSpaceCount> resonatorSpaceNames {{ "Bells", "Harmonic", "Metallic", "Strings" }};

// Complex modal poles: each mode has a bounded radius and independent frequency,
// avoiding a coupled feedback network and instability when changing tuning.
class Resonator
{
public:
    void prepare(double sampleRate, const Settings& initial, ResonatorSpace space = ResonatorSpace::harmonic, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * .501f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * .15f) + 4);
        for (std::size_t i=0; i<diff.size(); ++i)
        {
            delays[i] = std::max(1.0f, std::round(rate * diffSeconds[i]));
            diff[i].prepare(static_cast<std::size_t>(delays[i] * 4.0f) + 4);
        }
        for (auto& d : stringBody) d.prepare(static_cast<std::size_t>(rate * .10f) + 4);
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        bodyPole = 1.0f - std::exp(-6.283185307f * 1300.0f / rate);
        smooth = 1.0f - std::exp(-1.0f / (.025f * rate));
        configured = false;
        setSettings(initial, space, lowTime, highTime);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d: pre) d.reset();
        for (auto& d: early) d.reset();
        for (auto& d: diff) d.reset();
        for (auto& m: modes) { m.real = m.imag = 0.0f; m.a=m.ta; m.b=m.tb; m.g=m.tg; }
        for (auto& d : stringBody) d.reset();
        bodyLow.fill(0.0f); bodyCurrent=bodyTarget;
        inputDiffusion.reset(); levelControl.reset();
        current=target;
    }
    void setSettings(const Settings& values, ResonatorSpace space=ResonatorSpace::harmonic, float lowTime=100.0f, float highTime=100.0f) noexcept
    {
        if (configured && values==last && space==lastSpace && lowTime==lastLow && highTime==lastHigh) return;
        const bool enteringStrings = !configured || lastSpace != space;
        last=values; lastSpace=space; lastLow=lowTime; lastHigh=highTime;
        const auto& p=profiles[static_cast<std::size_t>(std::clamp(static_cast<int>(space),0,resonatorSpaceCount-1))];
        const float time=std::clamp(values[0],.1f,30.0f), size=std::clamp(values[1]*.01f,0.0f,1.0f);
        const float density=std::clamp(values[4]*.01f,0.0f,1.0f), damp=std::clamp(values[5]*.01f,0.0f,1.0f);
        const float base=p.base*std::exp2(1.0f-2.0f*size);
        const float geometry = acousticSize(size);
        for (std::size_t i=0;i<modes.size();++i)
        {
            auto& m=modes[i];
            const float f=std::min(rate*.43f,base*p.ratios[i]);
            const float band=f/(f+700.0f);
            const float lo=std::clamp(time*lowTime*.01f,.05f,30.0f);
            const float hi=std::clamp(time*highTime*.01f*p.high*(1.0f-(space == ResonatorSpace::strings ? .86f : .68f)*damp),.04f,30.0f);
            const float inverseTime=(1.0f-band)/lo+band/hi;
            const float radius=std::min(.999999f,std::exp(-6.907755279f*inverseTime/rate));
            const float angle=6.283185307f*f/rate;
            m.ta=radius*std::cos(angle); m.tb=radius*std::sin(angle);
            const float weight=i<4 ? 1.0f : std::clamp((density*12.0f-static_cast<float>(i-4))/2.0f,0.0f,1.0f);
            // Fixed excitation, scaled by sample rate, not decay time.
            m.tg=weight*p.trim*std::sqrt(44100.0f/rate)*.005f/std::sqrt(1.0f+static_cast<float>(i)*.22f);
        }
        if (space == ResonatorSpace::strings)
        {
            // Bridge/body scattering supplies a broad-band tail even when a note
            // falls between the narrow sympathetic modal resonances.
            const float lo = std::clamp(time*lowTime*.01f,.05f,30.0f);
            const float hi = std::clamp(time*highTime*.01f*(1.0f-.82f*damp),.04f,30.0f);
            for (std::size_t i=0;i<stringBody.size();++i)
            {
                const float seconds=bodySeconds[i]*1.25f*geometry;
                bodyTarget[i]=std::round(rate*seconds);
                bodyTarget[4+i]=std::exp(-6.907755279f*seconds/lo);
                bodyTarget[8+i]=std::exp(-6.907755279f*seconds/hi);
            }
            if (enteringStrings)
            {
                for (auto& d : stringBody) d.reset();
                bodyLow.fill(0.0f); bodyCurrent=bodyTarget;
            }
        }
        target={{std::clamp(values[2]*.001f*rate,0.0f,rate*.5f), 1.175f*geometry, std::clamp(values[3]*.01f,0.0f,1.0f),density,std::clamp(values[6]*.01f,0.0f,2.0f)*p.width,std::clamp(values[7]*.01f,0.0f,1.0f),p.early,p.trim}};
        if (!configured) { current=target; for(auto& m:modes) {m.a=m.ta;m.b=m.tb;m.g=m.tg;} }
        configured=true;
    }
    Stereo process(float l,float r) noexcept
    {
        const float inputL=l,inputR=r;
        for(std::size_t i=0;i<current.size();++i) current[i]+=smooth*(target[i]-current[i]);
        pre[0].push(l);pre[1].push(r);
        l=pre[0].read(current[0]+1.0f);r=pre[1].read(current[0]+1.0f);
        early[0].push(l);early[1].push(r);
        float el=0,er=0;
        for(std::size_t i=0;i<4;++i)
        {
            const float t=rate*earlySeconds[i]*current[1];
            const float w=(i<2?1.0f:current[3])*.24f/(1.0f+static_cast<float>(i)*.4f);
            el+=w*early[i%2].read(t); er+=w*early[1-i%2].read(t*1.13f);
        }
        const bool strings = lastSpace == ResonatorSpace::strings;
        const auto scattered = strings ? Stereo{l,r} : inputDiffusion.process(l,r,.45f*current[2],current[1]);
        const float drive = levelControl.excitationGain();
        float ml=0,mr=0;
        for(std::size_t i=0;i<modes.size();++i)
        {
            auto& m=modes[i];
            m.a+=smooth*(m.ta-m.a);m.b+=smooth*(m.tb-m.b);m.g+=smooth*(m.tg-m.g);
            float x=m.real*m.a-m.imag*m.b+drive*m.g*(i%2==0 ? .8f*scattered.left+.2f*scattered.right : .2f*scattered.left+.8f*scattered.right);
            float y=m.real*m.b+m.imag*m.a;
            const float energy=x*x+y*y;
            if (energy>0.25f) { const float scale=0.5f/std::sqrt(energy); x*=scale; y*=scale; }
            m.real=std::abs(x)<1e-25f?0.0f:x;m.imag=std::abs(y)<1e-25f?0.0f:y;
            ml+=m.real*(i%2==0?.85f:.35f);mr+=m.real*(i%2==0?.35f:.85f)*(i%3==0?-1.0f:1.0f);
        }
        if (lastSpace == ResonatorSpace::strings)
        {
            std::array<float,4> y{};
            float sum=0.0f;
            for (std::size_t i=0;i<4;++i)
            {
                for (std::size_t k=i;k<12;k+=4) bodyCurrent[k]+=smooth*(bodyTarget[k]-bodyCurrent[k]);
                const float z=stringBody[i].read(bodyCurrent[i]);
                bodyLow[i]+=bodyPole*(z-bodyLow[i]);
                y[i]=bodyCurrent[8+i]*z+(bodyCurrent[4+i]-bodyCurrent[8+i])*bodyLow[i];
                sum+=y[i];
                // Two stereo pickups preserve the string modes while adding body.
                const float pickup=.26f*z;
                ml+=i%2==0?pickup:.40f*pickup;
                mr+=i%2==0?.40f*pickup:pickup;
            }
            for (std::size_t i=0;i<4;++i)
            {
                const float input=(i%2==0?l:r)*.12f*drive;
                const float v=input+.5f*sum-y[i];
                stringBody[i].push(std::clamp(v,-2.0f,2.0f));
            }
        }
        float wl=el*(1.0f-current[5])*current[6]*current[7]+ml*current[5];
        float wr=er*(1.0f-current[5])*current[6]*current[7]+mr*current[5];
        float dl=wl,dr=wr;
        for(std::size_t i=0;i<diff.size();++i)
        {
            float& x=i%2==0?dl:dr;
            const float z=diff[i].read(std::max(1.0f,delays[i]*(.4f+.6f*current[1]/1.175f)));
            const float out=z-.57f*x;diff[i].push(x+.57f*out);x=out;
        }
        wl+=current[2]*(dl-wl);wr+=current[2]*(dr-wr);
        const float mid=.5f*(wl+wr),side=.5f*(wl-wr)*current[4];
        const float norm=1.0f/(1.0f+.5f*std::max(0.0f,current[4]-1.0f));
        const float trim = strings ? 1.35f : 1.65f;
        return levelControl.process(inputL,inputR,{trim*norm*(mid+side),trim*norm*(mid-side)});
    }
private:
    struct Profile { float base,high,width,early,trim; std::array<float,16> ratios; };
    inline static constexpr std::array<Profile,4> profiles {{
        {190,.72f,.85f,.7f,1.23f, {1,2.01f,2.76f,4.08f,5.43f,6.79f,8.21f,9.62f,11.2f,12.9f,14.7f,16.8f,19.1f,21.7f,24.4f,27.1f}},
        {110,1.0f,1.0f,1.0f,1.0f,{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}},
        {157,1.0f,1.3f,1.3f,1.09f,{1,1.42f,2.31f,3.17f,4.73f,6.12f,7.55f,9.14f,10.92f,12.34f,15.2f,17.3f,19.7f,22.1f,25.4f,28.7f}},
        {82,.82f,.85f,.6f,1.59f,{1,1.006f,2,2.012f,3,3.018f,4,4.024f,5,5.03f,6,6.036f,7,7.042f,8,8.048f}}
    }};
    struct Mode { float real=0,imag=0,a=0,b=0,g=0,ta=0,tb=0,tg=0; };
    std::array<Mode,16> modes{};
    std::array<DelayLine,4> stringBody;
    inline static constexpr std::array<float,4> bodySeconds{{.0117f,.0163f,.0239f,.0311f}};
    std::array<float,4> bodyLow{};
    std::array<float,12> bodyCurrent{},bodyTarget{};
    float bodyPole=0.0f;
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,6> diff;
    std::array<float,6> delays{};
    inline static constexpr std::array<float,6> diffSeconds{{.0047f,.0061f,.0097f,.0113f,.0151f,.0179f}};
    inline static constexpr std::array<float,4> earlySeconds{{.0037f,.0083f,.0181f,.0391f}};
    std::array<float,8> current{},target{};
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    Settings last{}; ResonatorSpace lastSpace=ResonatorSpace::harmonic;
    float rate=44100,smooth=1,lastLow=100,lastHigh=100; bool configured=false;
};
}
