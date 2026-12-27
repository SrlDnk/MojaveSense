// Included from field.h inside ms. The mixer takes one immutable view per
// voice. Publishing the bank never allocates, locks or swaps a playing voice.
struct Voice {
    const Byte* frames=nullptr;
    unsigned count=0;
    const Byte* grain=nullptr;
};
// Firing sounds by folder. A weapon record often names a folder and the game picks a take.
struct Take {unsigned folder=0;Voice voice{};};
inline const Take* takes=nullptr;
inline unsigned takeCount=0;
inline Voice localVoices[cueCount]{},oggVoices[cueCount]{};
constexpr unsigned oggMarker=0xffffffffu;
inline volatile LONG readyVoices=0;
inline Voice localVoice(int id,bool preferOgg=false){
    if(id<0||id>=cueCount||!InterlockedCompareExchange(&readyVoices,0,0))return {};
    if(oggVoices[id].frames&&(preferOgg||!localVoices[id].frames))return oggVoices[id];
    return localVoices[id];
}
// Timing of hand-shaped events, in 10 ms ticks. No waveform is stored here.
inline unsigned gateTicks(int id){
    if(oneShot::managed(id))return oneShot::rule(id).ticks;
    if(id>=storyBase && id<extraBase){
        constexpr unsigned span[]={52,126,216,145,950,185,196,190,388,316};
        static_assert(sizeof(span)/sizeof(*span)==extraBase-storyBase);
        return span[id-storyBase];
    }
    if(id==437)return 1300;
    if(id==1222)return 960;
    return cues[id].family==swimFamily?28u:cues[id].family==diveFamily?32u:12000u;
}
// The large vault gear has an alarm baked into the same file.
inline int gearDelay(int id){
    if(cues[id].family!=4)return 0;
    const auto h=cues[id].hash;
    if(h==soundKey("fx\\drs\\drs_vaultgear_open_stereo.wav"))return 1130;
    if(h==soundKey("fx\\drs\\drs_vaultgear_open.wav"))return 535;
    return 0;
}
inline unsigned basicTicks(int id){
    if(gearDelay(id))return unsigned(gearDelay(id)+790);
    const int f=cues[id].family;
    if(id==templeCue||isStroke(f))return gateTicks(id);
    unsigned n=f==10||f==11||f==12?18:f==8?14:f==9||f==19?74:scripted(id)?140:32;
    return n<gateTicks(id)?n:gateTicks(id);
}
inline unsigned playTicks(int id){
    auto v=localVoice(id);return v.frames?v.count:basicTicks(id);
}
// Short procedural response for missing/unsupported recordings and cold starts.
// A decoded silent file has a non-null voice with zero ticks and stays silent.
inline void basicPoint(int id,unsigned k,Byte* b){
    if(int delay=gearDelay(id)){
        float t=float(k)-delay;
        auto beat=[t](float pos,float width){float x=(t-pos)/width;return expf(-x*x);};
        float a=t<0?0.f:.67f*beat(13,10)+.48f*beat(154,28)+.45f*beat(303,26)+.55f*beat(620,18);
        b[0]=Byte(190*a);b[1]=Byte(86*a);b[2]=0;b[3]=128;return;
    }
    if(id==templeCue){
        // A single collapse, followed by two receding rolls of debris.
        float x=float(k);
        auto hit=[&](float at,float width){float u=(x-at)/width;return expf(-u*u);};
        float a=(.86f*hit(10,9)+.64f*hit(63,23)+.43f*hit(146,29))*(.8f+.2f*cosf(.34f*x));
        b[0]=Byte(220*a);b[1]=Byte(94*a);b[2]=Byte(62*hit(14,6)+39*hit(105,8));
        b[3]=Byte(86+76*x/218);return;
    }
    unsigned n=basicTicks(id),f=cues[id].family;
    float t=(k+.5f)/float(n);
    float env=(1-t)*(1-t);
    float beat=f==1?.66f+.34f*cosf(k*1.28f):.72f+.28f*cosf(k*(.26f+.07f*(id%13)));
    if(isStroke(int(f)))env=sinf(t*3.14159265f);
    if(f==22||f==2||f==4)env*=.48f+.52f*cosf(k*.31f)*cosf(k*.31f);
    b[0]=Byte((f==8?38:200)*env*beat);
    b[1]=Byte((80+(id%7)*13)*env);
    b[2]=Byte((f==8?196:80)*env*beat);
    b[3]=Byte(96+(id%65));
}
