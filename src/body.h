#pragma once
#include "dynamics.h"
#include <cmath>
namespace ms {
inline float swell(float x,float at,float width){const float d=(x-at)/width;return expf(-d*d);}
// One breaststroke over 0..1. The water builds up against both palms, lets go, then a glide.
inline float strokeForce(float at){
    return at<.30f?swell(at,.30f,.15f):swell(at,.30f,.20f);
}
inline float strokeTime(float speed){return 1.5f-.45f*fminf(1,speed/200.f);}
inline float heartBeat(float seconds,float& tone){
    // Two thuds, 160 ms apart.
    const float a=seconds<.09f?sinf(seconds*34.9f):0,b=seconds>.16f&&seconds<.235f?sinf((seconds-.16f)*41.9f):0;
    tone=a>0?62.f:71.f;return fmaxf(a,.62f*b);
}
inline float heartTime(float health){return .62f+1.5f*fmaxf(0,fminf(.25f,health));}
// Everything the player's own body does. Runs on the audio thread, one sample at a time.
struct BodySynth {
    float wet=0,speed=0,stroke=0,low=0,turbulence=0,foam=0,depth=0,swimPhase=0,foamPhase=0;
    float beat=0,beatPhase=0,alarm=0,hurt=0;
    float thump=1,force=0,burst=1,plunge=0;
    float tick=1,tickSide=0,tickForce=0;
    unsigned landing=0,splash=0,seed=0x1234567u,count=0,strokes=0;bool ready=false;
    float noise(){seed=seed*1664525u+1013904223u;return float(int(seed>>8)-0x800000)/float(0x800000);}
    void events(const Motion& m){
        if(!ready){landing=m.landing;splash=m.splash;ready=true;return;}
        if(m.landing!=landing){landing=m.landing;thump=0;force=fmaxf(.1f,fminf(1,m.impact));}
        if(m.splash!=splash){splash=m.splash;burst=0;plunge=fmaxf(.25f,fminf(1,m.impact));}
    }
    void sample(const Motion& m,bool live,const Settings& c,float& left,float& right){
        constexpr float dt=1.f/48000,turn=6.283185307f;
        if(count++%48u==0){
            low+=(noise()-low)*.10f;turbulence+=(noise()-turbulence)*.42f;foam+=(noise()-foam)*.75f;
        }
        const float in=live&&m.wet&&c.swim?1.f:0.f;
        wet+=(in-wet)*.00012f;
        speed+=((live?m.speed:0)-speed)*.0001f;
        if(wet>.001f){
            const float effort=fminf(1,speed/130.f);
            // Treading water keeps a slow, faint swell.
            stroke+=dt/(effort>.1f?strokeTime(speed):2.7f);
            if(stroke>=1){stroke-=1;++strokes;}
            const float volume=wet*c.swim*.01f*(.20f+.52f*effort);
            const float lean=(strokes&1?.13f:-.13f);
            float other=stroke-.035f;if(other<0)other+=1;
            const float a=strokeForce(stroke),b=strokeForce(other);
            // The palm speeds up, so the pressure climbs into the strongest band of the motor.
            swimPhase+=turn*dt*(56+13*a+9*low);if(swimPhase>turn)swimPhase-=turn;
            foamPhase+=turn*dt*(104+62*turbulence);if(foamPhase>turn)foamPhase-=turn;
            const float body=sinf(swimPhase)*(.86f+.5f*turbulence),bubbles=sinf(foamPhase)*(.55f+.9f*foam);
            // Water streaming past between two strokes.
            const float wash=.10f+.26f*swell(stroke,.62f,.17f);
            left+=volume*(1+lean)*(.95f*a*body+(wash+.22f*a)*bubbles);
            right+=volume*(1-lean)*(.95f*b*body+(wash+.22f*b)*bubbles);
        }else{stroke=0;}
        if(burst<.5f){
            const float g=c.swim*.01f*plunge*expf(-burst*9)*fminf(1,burst*220);
            const float s=sinf(turn*burst*(74-34*burst))*.8f+.55f*sinf(foamPhase)*turbulence*2;
            foamPhase+=turn*dt*(118+70*foam);if(foamPhase>turn)foamPhase-=turn;
            left+=g*s;right+=g*s;burst+=dt;
        }
        if(thump<.4f){
            const float g=c.landing*.01f*force,t=thump,u=t-.055f;
            float s=sinf(turn*t*(78-60*t))*expf(-t*17)*fminf(1,t*400);
            if(u>0)s+=.45f*sinf(turn*u*96)*expf(-u*38);
            left+=1.1f*g*s;right+=1.1f*g*s;thump+=dt;
        }
        // Low health. Fades to a murmur when nothing changes for a while.
        const bool low4=live&&c.heart&&m.health>0&&m.health<.25f;
        alarm+=((low4?1.f:0.f)-alarm)*.00004f;
        if(alarm>.002f){
            if(m.health<hurt-.01f||!low4)depth=0;
            hurt=m.health;depth+=dt;
            beat+=dt;if(beat>=heartTime(m.health))beat=0;
            float tone=62;const float e=heartBeat(beat,tone);
            beatPhase+=turn*dt*tone;if(beatPhase>turn)beatPhase-=turn;
            const float g=alarm*c.heart*.01f*(.62f+.38f*(1-4*fminf(.25f,m.health)))*(depth<12?1.f:fmaxf(.4f,1-(depth-12)*.05f));
            const float s=.8f*g*e*sinf(beatPhase);left+=s*1.08f;right+=s*.84f;
        }else{beat=.3f;depth=0;hurt=m.health;}
        // Radiation. Sparse clicks that crowd together as the dose climbs.
        if(live&&c.geiger&&m.rads>.05f&&tick>=.03f&&count%48u==0){
            const float rate=fminf(22.f,2.2f+2.4f*m.rads);
            if((noise()+1)*.5f<rate*.001f){tick=0;tickSide=noise();tickForce=.55f+.45f*fabsf(noise());}
        }
        if(tick<.03f){
            const float s=.75f*c.geiger*.01f*tickForce*sinf(turn*tick*165)*expf(-tick*190);
            left+=s*(1-.7f*tickSide);right+=s*(1+.7f*tickSide);tick+=dt;
        }
    }
};
// The same events for the two emulated motors, used over Bluetooth.
inline void bodyRumble(const Motion& m,const Settings& c,DWORD now,WORD& low,WORD& high){
    if(now-m.updated>300)return;
    float a=0,b=0;
    if(m.wet&&c.swim){
        const float effort=fminf(1,m.speed/130.f),at=fmodf(now*.001f/(effort>.1f?strokeTime(m.speed):2.7f),1);
        a=c.swim*.008f*(.25f+.75f*effort)*strokeForce(at);b=a*.45f;
    }
    if(c.heart&&m.health>0&&m.health<.25f){
        float tone=0;a=fmaxf(a,c.heart*.006f*heartBeat(fmodf(now*.001f,heartTime(m.health)),tone));
    }
    const WORD x=WORD(65535*fminf(1,a)),y=WORD(65535*fminf(1,b));
    if(x>low)low=x;
    if(y>high)high=y;
}
}
