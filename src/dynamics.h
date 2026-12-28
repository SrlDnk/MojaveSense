#pragma once
#include "field.h"
#include "moments.h"
namespace ms {
enum Event { Shot,Reload,Hit,Blast,Impact,Ricochet,Nearby,Thunder,Action,Count };
struct Pulse {DWORD time=0;int level=0;int mode=0;float side=0;};
// The player's body. The bridge turns it into swimming, landing, heartbeat and Geiger pulses.
struct Motion {
    int wet=0;
    float speed=0,health=1,rads=0,impact=0;
    unsigned landing=0,splash=0;
    DWORD updated=0;
};
struct Mixer {
    Pulse p[Count]{};
    Scene scene{};DWORD refreshed=0;
    WeaponTag tag{};Motion body{};
    DWORD kicked=0,beat=0;int gap=0;unsigned shots=0,kicks=0;bool dry=false;
    Strike strikes[4]{};unsigned struck=0;DWORD parried=0;
    // Drop every effect, but remember which weapon is in hand.
    void clear(){const WeaponTag held=tag;const unsigned n=shots,k=struck;*this={};tag=held;shots=n;struck=k;}
    void strike(int kind,int level,float side,DWORD now){
        if(kind<0||kind>=Moments||level<=0)return;
        strikes[struck&3]={struck+1,now,kind,clamp(level,1,100),side};++struck;
        if(kind==Guard)parried=now;
    }
    bool push(int kind,int level,int mode,DWORD now) {
        if(kind<0||kind>=Count||level<=0)return false;
        auto& old=p[kind];
        DWORD age=now-old.time;
        int window=kind==Shot?32:kind==Reload?170:kind==Blast?60:34;
        if(old.level && age<(DWORD)window) {
            old.level=clamp(level,old.level,100);return false;
        }
        if(kind==Shot)fired(mode,now);
        old={now,clamp(level,0,100),mode};return true;
    }
    // Follow the real rate of fire. A gun faster than the lever kicks on every second
    // or third round, with the full travel instead of a faint tremor.
    void fired(int mode,DWORD now){
        const Pulse& old=p[Shot];
        const DWORD pause=now-old.time;
        const bool burst=old.level&&old.mode==mode&&pause<260;
        if(burst)gap=gap?(gap*2+int(pause)+1)/3:int(pause);else gap=0;
        if(!burst||now-kicked>=88){beat=burst?now-kicked:0;kicked=now;++kicks;}
        ++shots;
    }
    Kick recoil(const Settings& c,DWORD now,int mode)const {
        const Pulse& e=p[Shot];
        if(!c.kick||!e.level||e.mode!=mode)return {};
        const int age=int(now-kicked),since=int(now-e.time);
        if(age<0||since<0)return {};
        const Feel f=feelOf(mode,tag,c);
        if(f.steady)return since<clamp(gap?gap*5/2:0,190,300)?Kick{1,f.run}:Kick{};
        if(f.rapid){
            const int cycle=clamp(beat?int(beat):gap?gap:tag.rate>1?int(1000/tag.rate):105,88,220);
            if(age<clamp(cycle*f.share/100,50,f.longest))return {1,kicks%unsigned(f.accent)==0?f.strong:f.weak};
            return since<clamp(cycle+60,150,280)?Kick{1,Effect{}}:Kick{};
        }
        int left=age;
        for(int i=0;i<f.steps;i++){
            if(left<f.kick[i].ms)return {1,f.kick[i].effect};
            left-=f.kick[i].ms;
        }
        return {};
    }
    void mix(const Settings& c,DWORD now,WORD& low,WORD& high)const {
        for(int k=0;k<Count;k++){
            const Pulse& e=p[k];
            if(!e.level)continue;
            int age=int(now-e.time); if(age<0||age>600)continue;
            int duration=0,a=0,b=0,gain=c.sound;
            switch(k){
              case Shot:{
                auto t=shape(e.mode);
                duration=t.ms;a=t.large;b=t.small;gain=c.recoil;
                break;
              }
              case Reload:duration=78;a=24;b=62;break;
              case Hit:duration=238;a=99;b=55;gain=c.hits;break;
              case Blast:duration=500;a=100;b=70;break;
              case Impact:duration=112;a=49;b=80;break;
              case Ricochet:duration=61;a=9;b=82;break;
              case Nearby:duration=103;a=43;b=49;break;
              case Thunder:duration=570;a=77;b=23;break;

              case Action:duration=114;a=26;b=50;break;
            }
            if(k==Reload)duration=175;
            if(age>=duration || gain==0)continue;
            int fall=clamp((duration-age)*125/duration,0,100);
            if(k==Reload)fall=age<38?96:age<84?0:age<133?72:age<149?0:42;
            if(k==Blast||k==Thunder)fall=fall*(age%113<67?100:46)/100;
            if(k==Shot && (e.mode==Shotgun||e.mode==Revolver||e.mode==Heavy||e.mode==Launcher)){
                if(age>54 && age<88)fall/=5;
                else if(age>=88 && age<120)fall=73;
            }
            if(k==Shot && (e.mode==Laser||e.mode==LaserAuto)){a=12;b=98;fall=age<31?100:age<48?0:48;}
            if(k==Shot && e.mode==Plasma){a=85;b=36;fall=age<70?30+age:fall;}
            if(k==Shot && e.mode==Melee){a=30;b=38;}
            int scale=e.level*gain;
            auto sample=[&](int strength,int env){
                return WORD(65535ULL*strength*env*scale/100000000ULL);
            };
            WORD x=sample(a,fall),y=sample(b,fall*fall/100);
            if(x>low)low=x;
            if(y>high)high=y;
        }
    }
};
inline int soundType(const char* path,unsigned flags,unsigned state) {
    // Voice, footsteps, music and radio are separate categories in Gamebryo.
    if(!path || !*path || (flags&(4|8|0x800|0x100000)) || (state&(0x10|0x400)))return -1;
    char name[256]{};int j=0;
    for(;j<254 && path[j];j++) {
        char c=path[j];
        name[j]=(c>='A'&&c<='Z')?char(c+32):(c=='/'?'\\':c);
    }
    auto has=[&](const char* q){return strstr(name,q)!=nullptr;};
    if(has("\\fst\\")||has("\\fol\\")||has("sprint")||has("swim")||has("wading")||has("splash")||
       has("treadsurface")||has("human_tread")||has("playerland")||has("_jump")||has("footstep")||
       has("\\foot\\")||has("_foot_")||has("\\voc\\")||has("speech")||has("freesidesewers"))return -1;
    if(has("bighorn")||has("big_horn")||has("jumpland"))return -1;
    if(has("generator")||has("reactor")||has("ventshaft")||has("ventilat")||has("convey")||
       has("steelpress")||has("industrialmachine")||has("assemblyline")||has("robotforge")||
       has("compressor")||has("turbine")||has("generic_rumble")||has("distantmetalrumble")||
       has("structurerattle")||has("\\emt\\"))return -1;
    if(has("roomtone")||has("impactnoise_lp")||has("foley_movement")||has("underwater")||
       has("rebreather")||has("breathin")||has("idle_lp")||has("\\mus\\"))return -1;
    if(has("radio")||has("music")||has("dialog")||has("voice")||has("footstep")||
       has("mus_")||has("ui_")||has("\\ui\\")||has("\\songs\\")||has("pipboy"))return -1;
    if(has("explos")||has("explo_")||has("detonat")||has("nuke_")||has("_blast_"))return Blast;
    if(has("thunder")||has("earthquake")||has("rumble_"))return Thunder;
    if(has("ricochet")||has("whiz")||has("bulletby")||has("flyby"))return Ricochet;
    if(has("impact")||has("fx_imp_")||has("bullet_hit")||has("melee_hit")||
       has("glassbreak")||has("glass_break")||has("bodyfall"))return Impact;
    if(has("wpn")||has("weapon")){
        if(has("reload")||has("_magin")||has("_magout")||has("cock_")||has("_bolt_"))return Reload;
        if(has("equip")||has("holster")||has("draw_"))return Action;
        if(has("_fire")||has("\\fire")||has("shoot")||has("attack")||has("swing")){
            if(has("distant")||has("_3d"))return Nearby;
            return ((flags&0x40000)||has("_2d")||has("1st"))?Shot:Nearby;
        }
    }
    return -1;
}
}
