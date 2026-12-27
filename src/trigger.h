#pragma once
#include "effects.h"
#include <cmath>
namespace ms {
// What the plugin knows about the weapon in hand. The hashes name its own firing sound.
struct WeaponTag {
    unsigned form=0,file=0,folder=0;
    float damage=0,weight=0,rate=0; // rate is rounds per second
    int clip=0,type=0;              // type as in the weapon record
};
// How one particular weapon behaves under the finger: the pull before the shot and the
// kick after it. The class gives the character. Damage, weight, magazine, rate of fire and
// the action come from the weapon record, so two pistols are not the same pistol.
struct Feel {
    struct Step {int ms=0;Effect effect{};};
    Effect rest{},aim{};
    int point=0;                 // tenth of the travel where the shot breaks
    Step kick[7]{};int steps=0;
    bool rapid=false,steady=false; // one push per round, or one effect while the gun runs
    Effect strong{},weak{},run{};
    int accent=1,share=58,longest=82;
    void add(int ms,Effect e){if(steps<7&&ms>0)kick[steps++]={ms,e};}
    int length()const{int n=0;for(int i=0;i<steps;i++)n+=kick[i].ms;return n;}
};
struct Kick {int phase=0;Effect effect{};};
struct Grade {
    float damage,weight,pull,spread; // reference record, then where its pull sits between light and heavy
    int begin,end,ms,wide,force;     // zones of the wall, length of the kick, its spread, change to TriggerKick
};
inline const Grade& grade(int mode){
    static constexpr Grade table[]={
        {20,3,0,0,0,0,0,0,0},                 // relaxed
        {22,3,.38f,.42f,2,5,68,16,0},         // sidearm
        {40,6,.55f,.35f,3,6,74,12,0},         // rifle
        {17,6,.42f,.40f,2,4,0,0,1},           // assault rifle
        {40,15,.85f,.20f,4,7,114,14,1},       // heavy
        {20,2,0,0,0,0,0,0,0},                 // melee
        {60,1,.35f,.35f,3,0,0,0,0},           // thrown
        {36,3.5f,.95f,.42f,3,6,86,22,1},      // revolver
        {62,5,.75f,.30f,3,6,102,16,1},        // shotgun
        {80,12,.72f,.35f,2,6,108,20,1},       // sniper
        {17,5,.18f,.30f,2,4,46,8,-2},         // laser
        {42,5,.50f,.35f,2,6,72,14,0},         // plasma
        {110,7,.80f,.25f,2,7,116,14,1},       // Gauss, Tesla
        {17,5,.18f,.35f,2,4,0,0,1},           // submachine gun
        {12,22,.70f,.30f,2,5,0,0,1},          // minigun
        {16,14,.30f,.30f,2,5,84,10,-1},       // flamer
        {20,8,0,0,0,0,0,0,0},                 // saw
        {110,18,.92f,.25f,3,7,128,22,1},      // launcher
        {40,8,0,0,0,0,0,0,0},                 // heavy melee
        {45,5,.58f,.35f,3,5,76,14,1},         // lever
        {12,10,.30f,.35f,2,4,0,0,0},          // automatic laser
        {21,15,.80f,.25f,1,5,0,0,1},          // machine gun
        {35,9,.70f,.25f,2,6,86,10,1},         // railway rifle
        {70,2,.25f,.25f,2,4,52,8,-1},         // alien
        {18,12,.35f,.25f,2,5,0,0,-1},         // cryolator
        {10,3,.15f,.25f,3,5,42,6,-3},         // dart gun
    };
    static_assert(sizeof(table)/sizeof(*table)==LastProfile+1);
    return table[clamp(mode,0,LastProfile)];
}
inline Feel feelOf(int mode,const WeaponTag& w,const Settings& c){
    Feel f;
    if(mode<=Relaxed||mode>LastProfile)return f;
    const Grade& g=grade(mode);
    // -1 is the lightest gun of its class and 1 the heaviest. Two stable dice tell twins apart.
    unsigned seed=(w.form&0xffffffu)*2654435761u; // without the load order
    auto dice=[&]{seed=seed*1664525u+1013904223u;return w.form?float(seed>>8)/float(1<<23)-1:0.f;};
    const float d1=dice(),d2=dice();
    float size=0;
    if(w.damage>0)size+=.72f*log2f(w.damage/g.damage)/1.25f;
    if(w.weight>0)size+=.34f*log2f((w.weight+1)/(g.weight+1))/.9f;
    size=fmaxf(-1,fminf(1,size));
    // The round alone decides how hard the gun kicks, the whole gun how heavy the pull is.
    const float round=w.damage>0?fmaxf(-1,fminf(1,log2f(w.damage/g.damage))):0;
    const bool automatic=rapidFire(mode);
    // R2 sets the middle. Light and heavy guns keep their distance even at the ends of the scale.
    int low=clamp(c.right-2,1,8),high=clamp(c.right+3,1,8);
    if(automatic){low=clamp(low+c.autoExtra/2,1,6);high=clamp(high+c.autoExtra,1,8);}
    auto pull=[&](float x){return clamp(int(low+(high-low)*fmaxf(0,fminf(1,x))+.5f),1,8);};
    const float heavy=g.pull+g.spread*size+.06f*d1;
    const int hold=pull(heavy);
    int begin=g.begin,end=g.end;
    if(end){
        if(size>.42f)++end;else if(size<-.42f&&end>begin+1)--end;
        if(mode!=Revolver&&d2>.45f&&end>begin+2)++begin;
        end=clamp(end,3,8);begin=clamp(begin,1,end-1);
    }
    auto force=[&](int change){return clamp(c.kick+g.force+change+(round>.55f?1:round<-.55f?-1:0),1,8);};
    auto push=[&](int change){return zones(0,force(change));};
    auto buzz=[&](int change,float hz){return zones(0,force(change),clamp(int(hz+.5f),1,120));};
    const Effect loose{};
    const int ms=int(g.ms+g.wide*(.75f*round+.25f*size)+(mode==Revolver?2*d2+d1:5*d2+3*d1)+.5f);
    // The same record type covers bolts, pumps and a few self-loaders. The rate tells them apart.
    const bool byHand=w.type==5&&w.clip>2&&w.rate<1.85f,single=w.clip>0&&w.clip<=2;
    Byte z[10]{};
    auto ramp=[&](int from,int to,int a,int b){
        for(int i=from;i<=to&&i<10;i++)z[i]=Byte(clamp(to>from?a+((b-a)*(i-from)+(to-from)/2)/(to-from):b,0,8));
    };
    f.point=end;f.rest=wall(begin,end,hold);
    switch(mode){
    case Melee:case HeavyMelee:case Saw:{
        // A soft ramp and nothing else: no wall and no kick. A sledgehammer leans on the finger
        // early, a knife only at the very end. A fast weapon gets firm late, a slow one at once.
        f.rest=loose;f.point=0;
        const int top=clamp(c.melee,0,c.right);
        if(top){
            const float mass=w.weight>0?w.weight:mode==HeavyMelee?9.f:mode==Saw?14.f:1.5f;
            const int from=clamp(int(8.6f-1.05f*log2f(1+mass)+.7f*d1),3,8);
            const int full=clamp(top+(w.damage>42?1:0),1,c.right),soft=clamp(full-1,1,8);
            const float speed=w.rate>0?fmaxf(0,fminf(1,(w.rate-1)/3)):.4f;
            const int knee=clamp(from+int((9-from)*(.15f+.6f*speed)+1.3f*d2+.5f),from,9);
            for(int k=from;k<10;k++)z[k]=Byte(k<knee?soft:full);
            f.rest=bands(z);
        }
        return f;
    }
    case Thrown:
        f.point=0;
        if(w.type==11||w.type==12)f.rest=wall(d2>0?4:3,d1>.3f?7:d1<-.3f?5:6,pull(.25f+.3f*d1));  // plunger of a mine
        else if(w.type==13){                                                                       // knife, spear
            const float mass=w.weight>0?w.weight:.5f;
            ramp(clamp(int(7.4f-1.6f*log2f(1+mass)+1.2f*d1),2,7),9,1,pull(.12f+.28f*log2f(1+mass)+.15f*d2));f.rest=bands(z);
        }else f.rest=bow(clamp(int(3+1.6f*d2+.5f),1,5),d1>.35f?8:d1<-.35f?6:7,pull(.35f+.2f*size+.15f*d1),clamp(int(4.5f+3*d2),1,8)); // arm drawn back
        break;
    case Sidearm:
        f.add(ms,push(0));
        if(!single){f.add(44,loose);f.add(46,push(round>0?0:-1));}                    // the slide returns
        f.add(60,loose);
        break;
    case Revolver:
        f.add(ms,push(1));f.add(90,loose);
        break;
    case Rifle:case Lever:
        f.add(ms,push(0));
        if(mode==Lever){f.add(170,loose);f.add(56,push(-1));f.add(46,loose);f.add(58,push(0));}
        else if(byHand){f.add(230,loose);f.add(60,push(-1));f.add(62,loose);f.add(56,push(0));}
        else if(!single){f.add(46,loose);f.add(48,push(-1));}
        f.add(60,loose);
        break;
    case Shotgun:
        if(single){
            // Two barrels, one long hard pull and nothing to cycle.
            ramp(begin,end-1,clamp(hold-3,1,8),clamp(hold+1,1,8));f.rest=bands(z);
            f.add(ms+24,push(1));f.add(110,loose);
        }else if(byHand){
            f.add(ms,push(0));f.add(200,loose);f.add(66,push(-1));f.add(56,loose);f.add(66,push(0));f.add(50,loose);
        }else{f.add(ms-14,push(0));f.add(46,loose);f.add(50,push(-1));f.add(60,loose);}
        break;
    case Sniper:
        // Two stages: free travel against a light spring, then a clean break.
        ramp(begin,end-3,1,clamp(hold/3,1,3));z[end-2]=z[end-1]=Byte(clamp(hold+1,1,8));f.rest=bands(z);
        f.add(ms,push(0));
        if(byHand){f.add(260,loose);f.add(64,push(-1));f.add(70,loose);f.add(60,push(0));}
        else{f.add(56,loose);f.add(50,push(-1));}
        f.add(60,loose);
        break;
    case Laser:
        // No moving parts. A light switch, then the capacitor rings.
        f.rest=wall(2,clamp(end-1,3,4),hold);f.point=clamp(end-1,3,4);
        f.add(ms,push(0));f.add(100+int(26*size),buzz(1,(w.type==4?39.f:31.f)-6*size+3*d1));f.add(50,loose);
        break;
    case Plasma:
        ramp(begin,end-1,1,clamp(hold+1,1,8));f.rest=bands(z);
        f.add(ms,push(0));f.add(26,loose);f.add(120+int(30*size),buzz(-2,21-4*size+2*d1));f.add(50,loose);
        break;
    case Gauss:
        // The coils charge under the finger.
        ramp(begin,end-1,1,clamp(hold-1,2,7));f.rest=bands(z,clamp(int(41+7*d1-5*size),20,60));
        f.add(ms,push(1));f.add(34,loose);f.add(170,buzz(-3,33+4*d2));f.add(60,loose);
        break;
    case Heavy:
        f.add(ms,push(1));f.add(70,loose);f.add(54,push(-2));f.add(60,loose);
        break;
    case Launcher:
        if(w.rate>=2&&w.clip>8){f.add(100,push(0));f.add(110,loose);}                  // belt of grenades
        else if(w.weight>=25){                                                          // a catapult on a spring
            f.rest=bow(2,8,clamp(hold,1,8),8);f.point=8;
            f.add(ms+20,push(1));f.add(58,loose);f.add(70,push(-1));f.add(60,loose);f.add(56,push(-3));f.add(60,loose);
        }else if(w.weight>=15||w.weight<=0){                                            // a rocket motor
            f.add(ms,push(1));f.add(210,buzz(-3,15+2*d1));f.add(50,loose);
        }else{                                                                          // a grenade out of a tube
            f.add(ms-22,push(0));
            if(byHand){f.add(220,loose);f.add(70,push(-1));f.add(56,loose);f.add(64,push(0));}
            f.add(80,loose);
        }
        break;
    case Railway:
        f.rest=bow(begin,end+1,hold,7);f.point=end+1;
        f.add(ms,push(0));f.add(28,loose);f.add(150,buzz(-2,25));f.add(50,loose);
        break;
    case Alien:
        ramp(begin,end-1,clamp(hold/4,1,2),clamp(hold/2,1,4));f.rest=bands(z,56);
        f.add(ms,push(0));f.add(100,buzz(0,48+5*d1));f.add(60,loose);
        break;
    case Dart:
        f.rest=bow(begin,end+1,hold,4);f.point=end+1;
        f.add(ms,push(0));f.add(70,loose);
        break;
    case Flamer:case Cryo:
        // A valve, not a trigger. Thrown fireballs kick, a steady jet shakes.
        ramp(begin,9,hold,clamp(hold+(mode==Cryo?2:0),1,8));f.rest=bands(z);f.point=mode==Cryo?end:0;
        if(w.rate>0&&w.rate<5){f.add(ms,push(0));f.add(24,loose);f.add(110,buzz(-1,19));f.add(40,loose);}
        else{f.steady=true;f.run=buzz(-1,(mode==Cryo?31:22)-3*size+5*d1);}
        break;
    case Auto:
        f.rapid=true;f.share=int(58.5f+7*round+4*d2);f.longest+=int(5*d1);f.strong=push(0);f.weak=push(-1);
        f.accent=w.rate>=11.5f?1:d1>.33f?3:d1>-.33f?2:1;
        break;
    case SMG:
        f.rapid=true;f.share=int(58.5f+6*round+4*d2);f.longest=74+int(5*d1);f.strong=push(0);f.weak=push(-1);
        f.accent=round<-.5f?3:round>.5f?1:2;
        break;
    case LightMG:
        // An open bolt: heavy all the way, long blows.
        ramp(begin,end-1,hold,hold);f.rest=bands(z);
        f.rapid=true;f.share=int(64.5f+3*round+2*d2);f.longest=106;f.strong=push(0);f.weak=push(-1);f.accent=d1>0?4:3;
        break;
    case Minigun:
        // Barrels spin up under the finger, then heavy and light blows take turns.
        ramp(begin,end-1,clamp(hold/3,1,3),clamp(hold/2+1,1,5));f.rest=bands(z,13);
        f.rapid=true;f.share=int(61.5f+7*round+3*d2);f.longest=78+int(5*d1);f.strong=push(0);f.weak=push(-2);f.accent=d1>.2f?3:2;
        break;
    case LaserAuto:
        if(w.rate>14){                                                                  // rotating emitters
            ramp(begin,end-1,clamp(hold/4,1,2),clamp(hold/3,1,3));f.rest=bands(z,32);
            f.rapid=true;f.share=int(63.5f+2*d2);f.longest=74;f.strong=push(1);f.weak=buzz(1,30+4*d1);f.accent=3;
        }else{f.rapid=true;f.share=int(57.5f+4*round+2*d2);f.longest=68;f.strong=push(1);f.weak=zones(0,force(0),clamp(int(34+5*d1),20,60));f.accent=2;}
        break;
    }
    // L2 follows the gun as well: a pistol comes up at once, a cannon has to be lifted.
    if(c.left){
        Byte a[10]{};
        const bool scope=mode==Sniper||mode==Gauss;
        const int lift=clamp(c.left+(w.weight>=12||mode==Heavy||mode==Launcher||mode==LightMG?1:0)-(w.weight>0&&w.weight<2.5f&&c.left>1?1:0),1,8);
        const int from=mode==Sidearm||mode==SMG||mode==Alien?3:w.weight>=15?1:2;
        for(int i=from;i<10;i++)a[i]=Byte(scope&&i>=6?clamp(lift+2,1,8):lift);
        f.aim=bands(a);
    }
    if(mode==Thrown)f.aim=c.left?zones(2,c.left):Effect{};
    if(!c.right)f.rest=loose;
    return f;
}
inline Byte synced(Byte raw,int profile,const Settings& c,bool& pulled,bool firing=false,const WeaponTag& tag=WeaponTag{}) {
    const int zone=c.right&&c.sync?feelOf(profile,tag,c).point:0;
    if(!zone) {pulled=false;return raw;}
    int point=(zone*255+5)/10;
    // A kick pushes the finger back past the break point. That must not end a burst.
    if(firing && pulled){pulled=raw>=36;return pulled?Byte(raw>point?raw:point):Byte(0);}
    pulled=raw>=point-(pulled?18:0);
    return pulled?raw:0;
}
inline Response effects(const Settings& c,int profile,Byte rt,WORD large,WORD small,const Kick& kick=Kick{},
                        bool dry=false,const WeaponTag& tag=WeaponTag{}) {
    Response out;
    out.enhanced=c.enhanced!=0;
    auto volume=[&](WORD v) {
        const unsigned limit=c.enhanced?255:190;
        return Byte((unsigned(v)*limit*unsigned(c.rumble)+3276750u)/6553500u);
    };
    out.large=volume(large); out.small=volume(small);
    if(profile==Relaxed) return out;
    const Feel f=feelOf(profile,tag,c);
    out.l=f.aim;
    if(!c.right)return out;
    if(c.kick && rt>=63 && kick.phase)out.r=kick.effect;
    // Nothing left to cock against after the last round.
    else if(!dry || !ranged(profile))out.r=f.rest;
    return out;
}
}
