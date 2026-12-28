#pragma once
#include "trigger.h"
namespace ms {
// Short events that no recording describes well enough: the game reports them as facts.
enum Moment : int {Click,Contact,Ambush,Guard,Broken,Reel,Floored,Scorched,Round,Moments};
struct Strike {unsigned id=0;DWORD time=0;int kind=0,level=0;float side=0;};
inline float ring(float t,float at,float hz,float decay,float gain){
    t-=at;return t<=0?0.f:gain*sinf(6.283185307f*hz*t)*expf(-t*decay)*fminf(1,t*650);
}
// One hand at a time. The strongest band of the motor is 55 to 75 Hz, everything heavy lives there.
inline void moment(int kind,float t,float power,float& left,float& right){
    float a=0,b=0;
    switch(kind){
    case Click:a=b=ring(t,0,164,120,.75f)+ring(t,.010f,68,75,.80f);break;
    case Contact:                                                     // power runs from a knife to a sledgehammer
        a=b=ring(t,0,150-66*power,62-26*power,.35f+.35f*power)+ring(t,.004f,70-8*power,48-24*power,.30f+.75f*power);break;
    case Ambush:a=b=ring(t,0,64,30,.95f)+ring(t,.115f,168,26,.42f);break;
    case Guard:a=ring(t,0,118,44,.60f)+ring(t,.003f,66,36,.85f);b=ring(t,.010f,126,44,.48f)+ring(t,.012f,66,36,.65f);break;
    case Broken:a=b=ring(t,0,158,85,.70f)+ring(t,.030f,58,13,.95f)+ring(t,.200f,62,22,.40f);break;
    case Reel:                                                        // thrown off balance, the weight moves from hand to hand
        a=ring(t,0,63,21,.95f)+ring(t,.250f,60,24,.50f);b=ring(t,.125f,63,21,.90f)+ring(t,.375f,60,26,.34f);break;
    case Floored:a=ring(t,0,58,13,1.05f)+ring(t,.270f,63,24,.52f);b=ring(t,.018f,58,13,1.05f)+ring(t,.310f,63,24,.48f);break;
    case Round:a=b=ring(t,0,66,46,.50f)+ring(t,.055f,156,80,.62f)+ring(t,.058f,70,60,.55f);break; // pressed in, then it clicks home
    case Scorched:{const float wave=.72f+.28f*sinf(t*56);a=b=wave*(ring(t,0,56,7.5f,1.f)+ring(t,.045f,84,12,.38f));break;}
    }
    left=a;right=b;
}
struct Hitting {bool live=false;int kind=0;float t=0,power=0,gain=0,side=0;};
}
