#pragma once
#include "body.h"
namespace ms {
inline bool meleeWeapon(int p){return p==Melee||p==HeavyMelee||p==Saw;}
struct HapticFrame {
    Mixer mixer{};
    WORD lo=0,hi=0;
    DWORD updated=0;
    bool enabled=false;
};
// Time in seconds, peak as a fraction of full scale. A windowed chirp keeps
// the attack smooth while allowing the two handles to play different pitches.
inline float sweep(float t,float len,float from,float to,float peak){
    if(t<=0||t>=len)return 0;
    float f=t/len,tail=1-f;
    float attack=t<.002f?t*500:1.f;
    return peak*attack*tail*tail*sinf(6.283185307f*t*(from+(to-from)*.5f*f));
}
inline float voice(int cue,int profile,bool right,float time,unsigned variant,float pitch=1){
    const float t=time,side=right?1.f:0.f;
    const float jitter=(int(variant%7)-3)*.008f;
    const float d=right?0.f:.004f;
    auto b=[=](float at,float len,float f,float end,float amp){
        // Below 46 Hz the motors barely move. Sweeps stop there.
        return sweep(t-at,len,f*(1+jitter)*pitch,fmaxf(end*(1+jitter)*pitch,46.f),amp);
    };
    if(cue==Shot){
        switch(profile){
        case Railway:return b(d,.105f,146,49,.73f)+b(.054f,.185f,68,31,.64f)+b(.157f,.09f,192,145,right?.57f:.22f);
        case Alien:return b(.012f*side,.106f,218,101,.65f)+b(.028f,.142f,86,203,.38f);
        case Cryo:return b(.008f*side,.147f,57,115,.35f)+b(.028f,.094f,179,93,.31f)+b(.08f,.062f,188,135,.22f);
        case Dart:return b(d,.053f,182,89,.54f)+b(.037f,.082f,87,46,.23f);
        case Melee:case HeavyMelee:
            return b(.018f*side,.124f,112,42,profile==Melee?.27f:.42f)+b(.056f,.083f,57,38,.22f);
        case Saw: return b(0,.115f,91,129,.41f)+b(.028f,.105f,159,82,.31f);
        case Thrown:return b(.036f*(1-side),.14f,55,145,.31f);
        case Laser:case LaserAuto:
            return b(.014f*(1-side),profile==Laser?.108f:.068f,214,78,right?.72f:.42f)+b(.03f,.083f,90,182,.18f);
        case Plasma:return b(.03f*side,.245f,53,128,.55f)+b(.05f,.195f,136,51,.34f);
        case Gauss:return b(0,.069f,195,84,.7f)+b(.037f+d,.265f,89,29,.9f)+b(.143f,.125f,64,40,.35f);
        case Shotgun:case Heavy:case Launcher:
            return b(d,.078f,155,66,right?.68f:.33f)
                +b(.009f+d,profile==Launcher?.315f:.218f,82-11*side,26,right?.69f:.91f)
                +b(.091f+side*.019f,.147f,61,34,.5f)+b(.169f,.085f,119,72,profile==Shotgun?.24f:.09f);
        case Auto:case LightMG:case Minigun:case SMG:
            return b(d,.075f,profile==SMG?155.f:113.f,52,right?.73f:.51f)
                +b(.016f,.085f,profile==LightMG?64.f:82.f,43,right?.25f:.55f);
        case Flamer:return b(.009f*side,.172f,46,87,.43f)+b(0,.145f,112,55,.24f);
        case Lever:case Sniper:case Rifle:
            return b(d,.083f,147,61,right?.84f:.44f)+b(.01f,.196f,81,39,right?.39f:.81f)
                +b(profile==Lever?.152f:.105f,.059f,172,78,.32f);
        case Revolver:return b(d,.121f,117,43,.85f)+b(.025f,.17f,65,41,.51f)+b(.125f,.052f,179,93,.25f);
        default: return b(d,.079f,164,76,right?.81f:.32f)+b(.008f,.108f,84,55,right?.33f:.61f)
                       +b(.056f,.045f,143,89,right?.27f:.10f);
        }
    }
    switch(cue){
    case Blast:return b(d,.375f,78,25,.89f)+b(.06f+side*.021f,.43f,44,33,.52f)
                         +b(.176f-side*.03f,.26f,75,38,.39f)+b(.297f,.245f,47,27,.29f);
    case Thunder:return b(.041f*side,.52f,64,28,.76f)+b(.141f,.392f,45,36,.57f)+b(.315f-side*.04f,.289f,73,27,.35f);
    case Hit:return b(d,.184f,88,30,.78f)+b(.102f+.015f*side,.157f,65,44,.61f);
    case Reload:return b(.013f*side,.046f,172,81,.57f)+b(.085f-.012f*side,.069f,112,62,.68f)+b(.137f,.033f,182,117,.34f);
    case Ricochet:return b(.034f*side,.08f,193,89,right?.64f:.48f);
    case Impact:return b(.011f*side,.081f,140,51,.48f)+b(.023f,.069f,66,34,right?.22f:.41f);
    case Nearby:return b(d,.126f,89,38,right?.34f:.43f);
    default:return 0;
    }
}
// The weapon's own report from the local bank: a recognised file, a scanned mod file, or one
// of the takes in the folder that the weapon record points at.
inline Voice fireVoice(const WeaponTag& tag,unsigned pick){
    if(!InterlockedCompareExchange(&readyVoices,0,0))return {};
    if(tag.file){
        const int id=cueIndex(tag.file);
        Voice v=id>=0?localVoice(id):Voice{};
        if(!v.count)if(const ModWave* w=lookupWave(tag.file))v={w->frame,w->length,w->grain};
        if(v.count)return v;
    }
    if(!tag.folder)return {};
    unsigned lo=0,hi=takeCount;
    while(lo<hi){const unsigned m=(lo+hi)/2;if(takes[m].folder<tag.folder)lo=m+1;else hi=m;}
    unsigned n=0;while(lo+n<takeCount&&takes[lo+n].folder==tag.folder)++n;
    return n?takes[lo+pick%n].voice:Voice{};
}
// One round leaving the player's gun. The class sets the character of the recoil. Weight,
// damage and the recording set the pitch, the length and the grain, and no two are the same.
struct ShotVoice {
    bool live=false,ending=false;int mode=0;unsigned at=0,seed=0,skip=0,span=0;
    float gain=0,pitch=1,length=1,lean=0,fade=1,report=0,thump=0,tone=62,decay=30;Voice real{};Touch touch{};
    static float dice(unsigned& n){n=n*1664525u+1013904223u;return float(n>>8)/float(1<<24)*2-1;}
    void start(const Mixer& m,unsigned id){
        *this={};live=true;mode=m.p[Shot].mode;seed=id*2654435761u+m.shots;
        const WeaponTag& w=m.tag;
        unsigned model=(w.form&0xffffffu)*2654435761u;
        const float energy=fmaxf(0,w.damage); // shotguns list the sum of their pellets
        pitch=w.weight>0?1.15f-.066f*log2f(1+fminf(w.weight,40.f)):1.f;
        length=w.damage>0?fmaxf(.86f,fminf(1.35f,.84f+energy/190)):1.f;
        gain=w.damage>0?fmaxf(.80f,fminf(1.22f,.72f+.26f*sqrtf(energy/40))):1.f;
        if(w.form){pitch*=1+.05f*dice(model);length*=1+.07f*dice(model);}
        gain*=1+.07f*dice(seed);length*=1+.05f*dice(seed);lean=.10f*dice(seed);
        // Leave a gap between rounds. Tails that overlap merge into one flat buzz.
        const float gap=m.gap?m.gap*.001f:rapidFire(mode)?.095f:.6f;
        if(rapidFire(mode)||m.gap)length=fminf(length,fmaxf(.38f,gap*.72f/.101f));
        if(rapidFire(mode))gain*=1.06f;
        // The weight of the recoil sits right where the motors are strongest.
        static constexpr float body[]={0,.62f,.80f,.74f,1.f,.25f,.2f,.92f,1.05f,1.02f,.34f,.60f,1.05f,.62f,.62f,.28f,
                                       .3f,1.05f,.35f,.80f,.34f,.82f,.85f,.40f,.30f,.30f};
        static_assert(sizeof(body)/sizeof(*body)==LastProfile+1);
        thump=body[clamp(mode,0,LastProfile)];tone=fmaxf(55.f,fminf(76.f,66*pitch));
        decay=fmaxf(13.f,46-energy*.32f);
        if(rapidFire(mode)||m.gap)decay=fmaxf(decay,fminf(90.f,2.9f/fmaxf(gap,.03f)));
        real=meleeWeapon(mode)||mode==Thrown?Voice{}:fireVoice(w,seed>>16);
        if(real.count){
            while(skip+1<real.count&&skip<30&&real.frames[4*skip]+real.frames[4*skip+1]+real.frames[4*skip+2]<70)++skip;
            span=unsigned(48000*fminf(gap*.62f,.42f));
            if(span>(real.count-skip)*480u)span=(real.count-skip)*480u;
            report=.62f;touch.seed^=seed;touch.rolling=true;
        }
    }
    void sample(float& left,float& right){
        const bool gun=rapidFire(mode);
        const float t=at/48000.f;
        if(t>.62f){live=false;return;}
        if(ending){fade-=1.f/240;if(fade<=0){live=false;return;}}
        float l=voice(Shot,mode,false,t/length,seed,pitch*length),r=voice(Shot,mode,true,t/length,seed,pitch*length);
        // Both motors are the same part. Keep some difference in timbre, share the weight.
        const float mean=.5f*(l+r);l=.62f*l+.38f*mean;r=.62f*r+.38f*mean;
        const float blow=thump*sinf(6.283185307f*t*(tone+22*expf(-t*70)))*expf(-t*decay)*fminf(1,t*700);
        l=l*.72f+blow;r=r*.72f+blow;
        if(at<span){
            float a=0,b=0,pan=0;
            touch.next(real,skip*480u+at,false,[](unsigned,Byte*){},a,b,pan);
            const float tail=1-float(at)/float(span),s=report*(a+b)*(gun?tail:sqrtf(tail));l+=s;r+=s;
        }
        left+=l*gain*fade*(1-lean);right+=r*gain*fade*(1+lean);++at;
    }
};
// Follows the measured response of the actuator. It peaks at 60 Hz and gives a quarter of
// that at 150 Hz, so detail is lifted. Rumble under 35 Hz only heats the coil.
struct Tone {
    Biquad sub=Biquad::make(36,48000,true),shelf=Biquad::make(105,48000,true),top=Biquad::make(420,48000,false);
    float run(float x){x=sub.run(x);return top.run(x+.95f*shelf.run(x));}
};
struct WaveBus {
    SceneSynth world{};BodySynth body{};Tone tone[2];
    struct Active {DWORD id=0;unsigned offset=0;bool live=false;};
    Active a[Count]{};ShotVoice guns[2];unsigned shot=0;
    Hitting blows[4]{};unsigned struck=0,slot=0;
    float loGain=0,hiGain=0;unsigned phase=0;
    // 48 kHz FLOAT quad. The two speaker channels are always zero.
    bool render(float* dst,unsigned n,const HapticFrame& frame,const Settings& c,DWORD now){
        if(!frame.enabled||now-frame.updated>110||!c.rumble||!c.hdLevel){
            *this={};memset(dst,0,size_t(n)*16);return false;
        }
        world.sync(now-frame.mixer.refreshed<=150?frame.mixer.scene:Scene{},c);
        const Motion& motion=frame.mixer.body;
        const bool present=motion.updated&&now-motion.updated<=250;
        if(present)body.events(motion);
        int playing[Count]{},count=0;
        float gain[Count]{},pitch[Count]{},length[Count]{};
        for(int k=0;k<Count;k++){
            const Pulse& p=frame.mixer.p[k];
            if(!p.level){a[k]={};continue;}
            if((a[k].id!=p.time||!a[k].live)&&now-p.time<130){
                a[k]={p.time,0,true};
                if(k==Shot){
                    if(guns[shot].live)guns[shot].ending=true;
                    shot^=1;guns[shot].start(frame.mixer,p.time);
                }
            }
            if(k==Shot||!a[k].live||a[k].offset>=30000u)continue;
            gain[k]=p.level*(k==Hit?c.hits:c.sound)*.0001f;
            pitch[k]=length[k]=1;
            if(k==Hit){
                // A graze is a short tap, a heavy wound is a deep double blow.
                length[k]=.55f+.8f*p.level*.01f;pitch[k]=1.32f-.4f*p.level*.01f;gain[k]*=1.15f;
            }
            if(gain[k]>0)playing[count++]=k;
        }
        // Age decides what is still fresh. An event that arrives together with the first frame counts.
        for(const Strike& s:frame.mixer.strikes)if(s.id>struck&&now-s.time<160)
            {
                const float power=s.level*.01f,volume=s.kind==Click?.75f:s.kind==Round?c.sound*.01f:s.kind<=Ambush?c.contact*.01f:c.reaction*.01f;
                blows[slot++&3]={true,s.kind,0,power,volume*(s.kind==Contact?.55f+.45f*power:power),s.side};
            }
        if(frame.mixer.struck>struck)struck=frame.mixer.struck;
        const float recoil=frame.mixer.p[Shot].level*c.recoil*.0001f;
        float master=c.rumble*c.hdLevel*.0001f;
        bool audible=false;
        for(unsigned j=0;j<n;j++,dst+=4){
            float left=0,right=0;
            world.sample(left,right);
            body.sample(motion,present,c,left,right);
            for(auto& gun:guns)if(gun.live){
                float l=0,r=0;gun.sample(l,r);left+=l*recoil;right+=r*recoil;
            }
            for(auto& b:blows)if(b.live){
                float l=0,r=0;moment(b.kind,b.t,fminf(1,b.power),l,r);
                left+=l*b.gain*(1-.75f*b.side);right+=r*b.gain*(1+.75f*b.side);
                b.t+=1.f/48000;if(b.t>.62f)b.live=false;
            }
            for(int idx=0;idx<count;idx++) {
                int k=playing[idx];auto& v=a[k];float at=float(v.offset++)/48000/length[k];
                int mode=frame.mixer.p[k].mode;
                const float lean=frame.mixer.p[k].side;
                left+=voice(k,mode,false,at,v.id,pitch[k]*length[k])*gain[k]*(1-.8f*lean);
                right+=voice(k,mode,true,at,v.id,pitch[k]*length[k])*gain[k]*(1+.8f*lean);
            }
            loGain+=.006f*(frame.lo*(1.f/65535)-loGain);
            hiGain+=.006f*(frame.hi*(1.f/65535)-hiGain);
            if(loGain>.0001f||hiGain>.0001f){
                left+=loGain*sinf(phase*.00706858347f);
                right+=hiGain*sinf(phase*.01636246174f);
            }
            if(++phase>=48000)phase=0;
            left=tone[0].run(left);right=tone[1].run(right);
            auto limit=[=](float x){x*=master;return x/(1.f+.29f*fabsf(x));};
            dst[0]=dst[1]=0;
            dst[2]=fmaxf(-.92f,fminf(.92f,limit(left)));
            dst[3]=fmaxf(-.92f,fminf(.92f,limit(right)));
            if(fabsf(dst[2])+fabsf(dst[3])>.0001f)audible=true;
        }
        return audible;
    }
};
}
