#pragma once
#include "effects.h"
#include "field_ids.h"
#include "auto_wave.h"
#include <cmath>
#include <initializer_list>
namespace ms {
constexpr int storyFamily=22,diveFamily=23,swimFamily=24;
inline bool isStroke(int f){return f==diveFamily||f==swimFamily;}
constexpr int cueCount=int(sizeof(cues)/sizeof(*cues)),sceneSlots=8;
#include "oneshots.h"
inline uint32_t soundKey(const char* x){
    uint32_t h=2166136261u;
    for(;*x;x++)h=(h^(unsigned char)*x)*16777619u;
    return h;
}
template<class T,size_t N>inline int locate(const T(&data)[N],uint32_t h,int count=int(N)){
    int i=0,end=count;
    while(i<end){int j=i+(end-i)/2;if(data[j].hash<h)i=j+1;else end=j;}
    return i<count&&data[i].hash==h?i:-1;
}
inline int cueIndex(unsigned h){
    int i=locate(cues,h,storyBase); if(i>=0)return i;
    for(int k=storyBase;k<cueCount;++k)if(k!=templeCue&&k!=fortDemo&&k!=valleyDemo&&cues[k].hash==h)return k;
    return -1;
}
inline int cueFor(const char* file,unsigned flags,unsigned state){
    if(!file || (flags&0x100000) || (state&0x410))return -1;
    char name[256]{};
    for(int k=0;k<254&&file[k];k++){
        char c=file[k];name[k]=c=='/'?'\\':c>='A'&&c<='Z'?char(c+32):c;
    }
    for(auto word:{"bighorn","big_horn","jumpland","radio","\\voc\\","voice","mus_","music","dialog","\\songs\\","\\ui\\","speech"})
        if(strstr(name,word))return -1;
    char* ext=strrchr(name,'.');
    if(ext&&!strcmp(ext,".ogg"))memcpy(ext,".wav",5);
    const char* at=strstr(name,"fx\\");
    int id=at?cueIndex(soundKey(at)):-1;
    if(id<0 && !at && strchr(name,'\\') && strlen(name)<251){
        char relative[256]={'f','x','\\'};
        memcpy(relative+3,name,strlen(name)+1);
        id=cueIndex(soundKey(relative));
    }
    if(id<0){
        const char* slash=strrchr(name,'\\');
        // Use the short name only if the engine omitted its path.
        if(slash)return -1;
        int idx=locate(aliases,soundKey(name));if(idx<0)return -1;
        id=aliases[idx].index;
    }
    // Only the first short accent of these looping sources is used.
    if(oneShot::boundedLoop(id)){flags&=~16u;state&=~0x20000u;}
    if(oneShot::managed(id))return oneShot::allowed(id,flags,state)?id:-1;
    if(flags&(4|0x800))return -1;
    if((flags&8)&&!isStroke(cues[id].family))return -1;
    return id;
}
struct Track {
    unsigned key;int id,level,loop;unsigned path=0;bool novel=false;
    float side=0;bool own=false,heavy=false;int touch=0; // -1 is the left hand, own marks the player's weapon handling
};
struct Scene {
    Track sources[sceneSlots]{};int count=0;
    void add(Track tr){
        if(tr.id<0||tr.id>=cueCount||tr.level<1||tr.level>100)return;
        auto score=[](Track a){int f=cues[a.id].family;return a.level+(a.own||a.touch?90:0)+((f<=8||f==19||f==storyFamily)?120:f==9?45:f==10?20:0);};
        if(count<sceneSlots){sources[count++]=tr;return;}
        int low=0;
        for(int i=1;i<count;i++)if(score(sources[i])<score(sources[low]))low=i;
        if(score(tr)>score(sources[low]))sources[low]=tr;
    }
};
inline bool scripted(int id){return id>=0&&id<cueCount&&(oneShot::cinematic(id)||cues[id].family<=8||cues[id].family==19||cues[id].family==storyFamily);}
// Prevent constantly re-issued incidental sounds from becoming a motor tone.
// A new key or a different sample of the same kind cannot bypass this limit.
struct RepeatGuard {
    struct Window{DWORD begin=0,last=0;bool used=false;};
    Window windows[storyFamily+1]{};
    bool admit(int family,DWORD now,int level){
        if(family<=0||family>storyFamily)return false;
        const bool incidental=family==13||family==15||family==18||family==20||family==21;
        if(!incidental)return true;
        if(level<12)return false;
        auto& w=windows[family];
        if(!w.used || now-w.last>=1100){w.begin=now;w.used=true;}
        w.last=now;
        return now-w.begin<2400;
    }
};
#include "voices.h"
inline float cueGain(int kind){
    constexpr float g[]={0,.57f,.72f,.68f,.65f,.58f,.78f,.68f,.61f,.69f,.37f,.29f,.42f,.27f,.41f,.42f,.56f,.40f,.24f,.78f,.15f,.19f,.60f,.71f,.64f};
    static_assert(sizeof(g)/sizeof(*g)==swimFamily+1);
    return kind>=0 && kind<int(sizeof(g)/sizeof(*g))?g[kind]:0;
}
// Plays one recording through the motors. Its own low band is used as is. Everything the
// motors cannot follow moves down into their range with its pitch and roughness intact.
struct Touch {
    float phase[3]{},low=0,mid=0,high=0,pan=0,from=0,to=0,pitch=.45f,rough=.3f,wander=0,flutter=0;
    unsigned seed=0x9e3779b9u;float hum=0;bool rolling=false,thick=false,airy=false;float stream=0;
    void tone(int family){
        hum=family==8?197.f:0.f;
        rolling=family==2||family==4||family==9||family==19;
    }
    float noise(){seed=seed*1664525u+1013904223u;return float(int(seed>>8)-0x800000)/float(0x800000);}
    static float unit(Byte b){return (int(b)-128)/42.f;}
    template<class F>void next(const Voice& v,unsigned frame,bool loop,F basic,float& body,float& edge,float& balance){
        if(frame%48u==0){
            const unsigned n=frame/480u,after=n+1<v.count?n+1:loop?0:n,k=(frame/48u)%10u;
            const float frac=(frame%480u)/480.f;
            Byte now[4]{},later[4]{};
            if(!v.frames){basic(n,now);basic(after,later);}
            const Byte* x=v.frames?v.frames+4*n:now;
            const Byte* y=v.frames?v.frames+4*after:later;
            auto interp=[&](int i){return (x[i]+(int(y[i])-x[i])*frac)/255.f;};
            low=interp(0);mid=interp(1);high=interp(2);pan=interp(3)*2-1;
            if(v.grain){
                const Byte* g=v.grain+grainSize*n;
                from=unit(g[k]);to=k<9?unit(g[k+1]):after>n?unit(v.grain[grainSize*after]):0;
                pitch+=(g[10]/255.f-pitch)*.12f;rough+=(g[11]/255.f-rough)*.12f;
            }
            wander+=(noise()-wander)*.5f;flutter+=(noise()-flutter)*.22f;
        }
        const float bend=1+.55f*rough*wander,shake=1+1.3f*rough*flutter;
        const float hz1=52+22*low,hz2=hum>0?157.f:(78+64*pitch)*bend,hz3=hum>0?hum:(118+88*pitch)*bend;
        auto osc=[&](int i,float hz){
            float& at=phase[i];at+=hz*.000130899694f;
            if(at>6.283185307f)at-=6.283185307f;return sinf(at);
        };
        const float weight=low+(rolling?.36f:.1f)*mid;
        body=(v.grain?(from+(to-from)*((frame%48u)/48.f))*.72f:osc(0,hz1))*weight;
        // Latches, needles and picks ring far above what the motor can follow. Give their envelope a body.
        if(thick)body+=osc(0,61)*(.62f*mid+.50f*high);
        edge=.62f*osc(1,hz2)*mid*shake+.56f*osc(2,hz3)*high*(2-shake);
        if(airy){
            // Breath: no beat and no edge, only a stream that trembles. It crosses from the hand that
            // holds the gun to the other one.
            const float force=fmaxf(low,fmaxf(mid,high));stream+=(force-stream)*.0009f;
            const float gust=.70f+.95f*flutter;
            body=osc(0,57+9*wander)*stream*1.05f*gust;
            edge=(osc(1,118+46*wander)*.74f+osc(2,171+58*flutter)*.52f)*stream*(1.75f+1.1f*wander);
            const float way=v.count?float(frame)/float(v.count*480u):0;balance=.55f-1.0f*way;return;
        }
        balance=pan;
    }
};
// Eight independently timed effects. Match by instance key, not just the WAV,
// so a new shot can overlap another one or restart the same sound immediately.
struct SceneSynth {
    struct Player{
        int id=-1;unsigned key=0,frame=0,age=0,limit=0;
        float gate=0,target=0,side=0,want=0;Touch touch{};
        int delay=0;bool loop=false;Voice voice{};const ModWave* wave=nullptr;bool novel=false;
    };
    Player players[sceneSlots]{};
    void sync(const Scene& scene,const Settings& c){
        for(auto& p:players)p.target=0;
        for(int k=0;k<scene.count;k++){
            Track x=scene.sources[k];
            if(x.id<0||x.id>=cueCount || (!c.field&&!x.own&&!x.touch) || !c.useEffects)continue;
            int family=cues[x.id].family;
            if(isStroke(family)&&!c.swim)continue;
            if(c.detail<2 && (family==13||family==18||family==20||family==21))continue;
            if(c.detail==0 && !scripted(x.id) && !isStroke(family) && family!=9 && family!=10 && family!=16)continue;
            Player* match=nullptr;
            for(auto& p:players)if(p.id==x.id&&p.key==x.key){match=&p;break;}
            if(!match){
                for(auto& p:players)if(p.id<0){match=&p;break;}
                if(!match)for(auto& p:players)if(!p.target){
                    bool used=false;for(int j=0;j<scene.count;j++)if(p.key==scene.sources[j].key&&p.id==scene.sources[j].id)used=true;
                    if(!used){match=&p;break;}
                }
                if(!match)continue;
                *match={};match->key=x.key;match->id=x.id;match->side=x.side;match->touch.seed^=x.key*2654435761u;
                match->wave=x.novel?lookupWave(x.path):nullptr;match->novel=x.novel;
                match->voice=match->wave?Voice{match->wave->frame,match->wave->length,match->wave->grain}:localVoice(x.id,!x.novel&&x.path==oggMarker);
                match->delay=gearDelay(x.id);
                if(!match->voice.frames)match->voice.count=basicTicks(x.id);
            }
            int kind=cues[x.id].family;
            // Cut off sustained loops once, then stay silent until the source disappears.
            // Full-length one-shot sequences never wrap.
            match->loop=!oneShot::managed(x.id)&&!x.novel&&!match->wave&&x.loop!=0 && kind!=storyFamily && !isStroke(kind);
            match->limit=match->loop?(kind==1||kind==2||kind==6||kind==10?48000u*10:48000u*3):0;
            if(x.novel)match->limit=(kind==10||kind==11||kind==12)?16800u:38400u;
            match->target=cueGain(kind)*sqrtf(x.level*.01f)*(kind==10?c.recoil:c.sound)*.01f*c.field*.01f;
            if(isStroke(kind))match->target*=c.swim*.01f;
            match->want=x.side;
            if(x.novel)match->target*=.75f;
            if(kind==4)match->target*=.62f;
            if(kind==12)match->target*=.58f;
            if(!x.novel&&!scripted(x.id)&&oneShot::category(x.id)!=oneShot::Storm){
                if(kind==9)match->limit=67200u;
                if(kind==14||kind==21)match->limit=48000u;
                if(kind==15)
                    match->limit=62400u;
            }
        }
        // Magazines, bolts and levers of the weapon in hand, in time with their animation.
        for(int k=0;k<scene.count;k++){
            const Track& x=scene.sources[k];
            if(x.touch)for(auto& p:players)if(p.id==x.id&&p.key==x.key){
                const int scale=x.touch<=2?c.interface_:x.touch==3?c.contact:x.touch==4?c.reaction:c.sound;
                p.touch.airy=x.touch==7;
                p.target=.92f*sqrtf(x.level*.01f)*scale*.01f;p.limit=0;p.loop=x.loop!=0;p.touch.thick=true;
            }
            if(x.own||x.heavy)for(auto& p:players)if(p.id==x.id&&p.key==x.key){
                p.target=(x.own?.74f:.88f*c.field*.01f)*sqrtf(x.level*.01f)*c.sound*.01f;
                p.limit=x.own?0:31200u;p.touch.thick=x.own;p.touch.rolling=p.touch.rolling||x.heavy;
            }
        }
        // Multiple layers of one detonation share the same gain budget.
        float blasts=0;
        auto activeBlast=[](const Player& p){
            return p.target && p.id>=0 && cues[p.id].family==9 && !scripted(p.id) && oneShot::category(p.id)!=oneShot::Storm &&
                   (!p.limit||p.age<p.limit) && p.frame<p.voice.count*480u;
        };
        for(const auto& p:players)if(activeBlast(p))blasts+=p.target;
        if(blasts>.8f)for(auto& p:players)if(activeBlast(p))p.target*=.8f/blasts;
    }
    void sample(float& left,float& right){
        for(auto& p:players){
            if(p.id<0)continue;
            const unsigned frames=p.voice.count,length=frames*480u;
            if(!p.target && p.gate<.001f){p.id=-1;continue;}
            if(p.limit && p.age>=p.limit){if(!p.target)p.id=-1;continue;}
            if(!length){if(!p.target)p.id=-1;continue;}
            if(p.frame>=length){if(p.loop)p.frame=0;else {if(!p.target)p.id=-1;continue;}}
            const int id=p.id;
            p.touch.tone(cues[id].family);
            float a=0,b=0,pan=0;
            p.touch.next(p.voice,p.frame,p.loop,[id](unsigned n,Byte* v){basicPoint(id,n,v);},a,b,pan);
            p.gate+=(p.target-p.gate)*.006f;
            float amp=p.gate;
            if(p.limit){
                const unsigned tail=p.novel?4800u:(p.limit>=480000u?96000u:48000u);
                if(p.limit-p.age<tail)amp*=float(p.limit-p.age)/float(tail);
                ++p.age;
            }
            if(p.delay){
                // Keep the first alarm silent even with startup synthesis. Restrict
                // the motor to a few brief intervals of actual gear movement.
                float t=p.frame/480.f-p.delay;
                auto tap=[t](float at,float w){float d=(t-at)/w;return expf(-d*d);};
                amp*=t<0?0.f:tap(16,14)+tap(155,30)+tap(304,35)+tap(618,29);
            }
            if(!p.loop&&length-p.frame<240)amp*=(length-p.frame)/240.f;
            p.side+=(p.want-p.side)*.002f;
            pan=fmaxf(-1,fminf(1,pan*.6f+p.side*.85f));
            left+=(a+b)*(1-.8f*pan)*amp;
            right+=(a+b)*(1+.8f*pan)*amp;
            ++p.frame;
        }
    }
};
}
