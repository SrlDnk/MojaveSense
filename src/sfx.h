#pragma once
#include "world.h"
#include <cstddef>
namespace ms {
// Read-only views for the 1.4.0.525 runtime. No detours, audio capture, or mixer changes.
// Keep all pointers on the game thread. Only small value snapshots leave the scan.
struct Playing {
    unsigned pad,key,flags,unused,state,duration;
    unsigned short atten,others[5];
    float volume;
    unsigned unknown[3];
    unsigned short baseFreq;
    char path[254];
    void* form;
    float speed,farthest,nearest;
    unsigned more[53];
    float origin[3];
    unsigned tail[3];
};
struct Node {Node* next;unsigned key;Playing* value;};
struct Sounds {void* table;unsigned buckets;Node** heads;unsigned count;};
struct AudioView {unsigned char unknown[0x54];Sounds running;unsigned char extra[0xdc];float levels[6];};
static_assert(offsetof(AudioView,levels)==0x140 && offsetof(Playing,path)==0x36 && offsetof(Playing,origin)==0x218 && sizeof(Playing)==0x230 && sizeof(Node)==12);
struct Heard {unsigned key;int kind,level,id,loop;unsigned path=0;bool novel=false,allowed=false,own=false;float side=0;bool heavy=false,touch=false;Touching what=Touching::None;};
// What the player is busy with right now.
struct Busy {bool blow=false,parry=false,terminal=false;};
struct SoundBatch {Heard items[128]{};int used=0;unsigned fire=0;};
// Where the player listens from, in game units. About 70 units make a metre.
struct Ear {bool known=false,facing=false;float at[3]{},front[3]{},top[3]{};};
// Distance to a sound and its side, -1 for the left hand. False when the engine left no position.
inline bool place(const Ear& ear,const float* at,float& dist,float& side){
    side=0;dist=-1;
    if(!ear.known||(at[0]==0&&at[1]==0&&at[2]==0))return false;
    float d[3],sum=0;
    for(int i=0;i<3;i++){
        if(!(at[i]>-4e6f&&at[i]<4e6f))return false;
        d[i]=at[i]-ear.at[i];sum+=d[i]*d[i];
    }
    dist=sqrtf(sum);
    if(ear.facing){
        const float* f=ear.front;const float* t=ear.top;
        const float x=d[0]*(f[1]*t[2]-f[2]*t[1])+d[1]*(f[2]*t[0]-f[0]*t[2])+d[2]*(f[0]*t[1]-f[1]*t[0]);
        side=fmaxf(-1,fminf(1,x/fmaxf(dist,140.f)));
    }
    return true;
}
// How much of an event still reaches the hands from there.
inline float carry(const char* path,int family,float dist){
    char name[260]{};fxName(path,name);
    auto has=[&](const char* q){return strstr(name,q)!=nullptr;};
    float range=1500;
    if(family==9||family==16||family==19)range=3800;
    if(has("nuke")||has("fatman")||has("artillery")||has("missilelaunch")||has("building")||has("nuclear"))range=9000;
    else if(has("libertyprime"))range=5600;
    else if(has("behemoth"))range=2400;
    else if(family<=7||has("vault")||has("thunder")||has("earthquake"))range=fmaxf(range,5200);
    const float x=(dist-range*.07f)/(range*.93f);
    return x<=0?1.f:x>=1?0.f:powf(1-x,1.7f);
}
inline bool heavyFile(const char* path){char name[260]{};fxName(path,name);return heavyStep(name);}
struct ClaimName {char text[260]{};};
inline ClaimName claimName(const char* path){ClaimName n;fxName(path,n.text);return n;}
inline Claim claimOf(const char* path){char name[260]{};fxName(path,name);return claim(name);}
// A sound keeps its name and its flags from start to finish, so it is judged once and remembered.
struct Judged {
    unsigned key=0,flags=0,state=0;int band=-1;bool automatic=false;char path[254]{};
    int id=-1,kind=-1;bool live=false,listed=false,hands=false,report=false;Route r;Decision decision=Decision::Unknown;Claim c;
};
inline Judged judged[256]{};
inline const Judged& judge(const Playing& s,int level,bool automatic){
    Judged& j=judged[s.key&255];const int band=level<27?0:level<35?1:2; // the only levels the rules ask about
    if(j.key==s.key&&j.flags==s.flags&&j.state==s.state&&j.band==band&&j.automatic==automatic&&!strcmp(j.path,s.path))return j;
    j={};j.key=s.key;j.flags=s.flags;j.state=s.state;j.band=band;j.automatic=automatic;strcpy_s(j.path,s.path);
    j.kind=soundType(s.path,s.flags,s.state);j.id=cueFor(s.path,s.flags,s.state);j.live=oneShot::live(j.id,s.flags);
    if(!j.live)return j;
    j.r=route(s.path,s.flags,s.state,j.id,j.kind,automatic);j.decision=worldDecision(s.path,j.r,level,s.flags,s.state);
    j.c=claimOf(s.path);j.listed=wanted(claimName(s.path).text);j.hands=handling(s.path,j.r);j.report=gunReport(s.path,j.r);
    return j;
}
using SoundLog=void(*)(unsigned key,const char* path,unsigned flags,int level,float dist,float side,int decision);
inline SoundLog soundLog=nullptr;
inline float unit(float x){return x>0?(x>1?1:x):0;}
inline bool collect(const AudioView* view,SoundBatch* batch,bool automatic=true,const Ear& ear=Ear{},const Busy& busy=Busy{}) {
    // A voice may finish on the mixer thread between two reads. Discard an
    // inconsistent snapshot instead of taking any lock used by the game.
    __try {
        Sounds map=view->running;
        if(!map.heads||!map.buckets||map.buckets>8192||map.count>512)return false;
        int visits=0;
        float gain=unit(view->levels[0])*unit(view->levels[3]);
        for(unsigned i=0;i<map.buckets && batch->used<128;i++) {
            for(Node* p=map.heads[i];p && batch->used<128;p=p->next) {
                if(++visits>512)return false;
                Node entry=*p;
                if(!entry.value)continue;
                Playing sound=*entry.value;
                if(sound.key!=entry.key || p->value!=entry.value || p->key!=entry.key)continue;
                sound.path[253]=0;
                if(!sound.path[0] || (sound.state&0x410))continue;
                float v=unit(sound.volume)*gain;
                if(v<0.015f)continue;
                int level=clamp(int(100.0f*v+0.5f),1,100);
                const Judged& known=judge(sound,level,automatic);
                if(!known.live)continue;
                const int id=known.id;Route r=known.r;auto decision=known.decision;
                float dist=-1,side=0;
                const bool placed=!(sound.flags&1u)&&place(ear,sound.origin,dist,side);
                // First person sounds belong to the player. Nobody else can stand inside the camera.
                const bool first=(sound.flags&0x40000u)!=0,mine=first||(placed&&dist<130);
                if(first&&known.report)batch->fire=soundFile(sound.path);
                const Claim& c=known.c;
                const bool near2=first||!placed||dist<(c.what==Touching::Self?150.f:340.f);
                const bool caused=r.id>=0&&(c.what==Touching::Ui||(c.what==Touching::Screen&&busy.terminal)||(near2&&((c.what==Touching::Self&&(first||placed))||((c.what==Touching::Air||c.what==Touching::Tool)&&mine)||(c.what==Touching::Blow&&busy.blow)||
                    (c.what==Touching::Parry&&busy.parry))));
                if(caused){
                    if(soundLog)soundLog(entry.key,sound.path,sound.flags,level,dist,side,100+int(c.what));
                    const float aside=c.what==Touching::Blow?side*.5f:0.f;
                    Heard h{entry.key,-1,clamp(int(level*c.gain*c.gain+.5f),1,100),r.id,int((sound.flags&0x10)||(sound.state&0x20000)),r.path,r.novel,true,false,aside};
                    h.touch=true;h.what=c.what==Touching::Screen?Touching::Ui:c.what;batch->items[batch->used++]=h;continue;
                }
                if(known.listed)continue;
                const bool own=mine&&known.hands;
                if(soundLog)soundLog(entry.key,sound.path,sound.flags,level,dist,side,own?100:int(decision));
                if(own){
                    batch->items[batch->used++]={entry.key,-1,level,r.id,0,r.path,r.novel,true,true,0.f};
                    continue;
                }
                if(decision==Decision::Distant&&placed&&cues[r.id].family==9&&level>=8)decision=Decision::BlastNear;
                if(decision!=Decision::World && decision!=Decision::BlastNear)continue;
                const bool story=scripted(r.id);
                if(placed&&!story){
                    const float share=carry(sound.path,cues[r.id].family,dist);
                    level=int(level*share+.5f);
                    if(level<5)continue;
                }
                // The stereo HUD/world bank is independent from legacy rumble.
                // Never promote an unowned sample to a player action on either path.
                if(r.kind!=Blast&&r.kind!=Thunder)r.kind=-1;
                if(cues[r.id].family==4)r.kind=-1;
                if(decision==Decision::BlastNear&&!placed)level=clamp(level*3/4,1,75);
                batch->items[batch->used++]={entry.key,r.kind,level,r.id,int(!oneShot::boundedLoop(id)&&((sound.flags&0x10)||(sound.state&0x20000))),r.path,r.novel,false,false,story?side*.5f:side,r.novel&&heavyFile(sound.path)};
            }
        }
        return true;
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}
struct Tracker {
    unsigned keys[256]{};int count=0,next=0;
    bool seen(unsigned key) {
        for(int i=0;i<count;i++)if(keys[i]==key)return true;
        keys[next++&255]=key;
        if(count<256)count++;
        if(next>=256)next=0;
        return false;
    }
};
}
