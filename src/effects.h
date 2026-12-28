#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <Xinput.h>
#include <stdint.h>
#include <cstring>
#include <initializer_list>

namespace ms {
using Byte = unsigned char;
inline int clamp(int x,int a,int b) { return x<a?a:(x>b?b:x); }
// Millisecond clock. GetTickCount moves in 15.6 ms steps, a quarter of one R2 kick.
inline DWORD ticks() {
    static const LONGLONG hz=[]{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
    LARGE_INTEGER t{};QueryPerformanceCounter(&t);
    return DWORD(t.QuadPart/hz*1000+t.QuadPart%hz*1000/hz);
}
enum Profile : int { Relaxed, Sidearm, Rifle, Auto, Heavy, Melee, Thrown, Revolver, Shotgun, Sniper, Laser, Plasma, Gauss, SMG, Minigun, Flamer, Saw, Launcher, HeavyMelee, Lever, LaserAuto, LightMG, Railway, Alien, Cryo, Dart, LastProfile=Dart };
struct Settings {
    int rumble=100, left=2, right=3, sync=1, automatic=1, profile=Sidearm;
    int enhanced=0, enabled=1, sound=80, recoil=100, kick=6, hits=85;
    int useEffects=1, hd=1, hdLevel=78, melee=1, native=0, field=86, detail=2, swim=70;
    int heart=45, landing=60, geiger=35, trace=0;
    int contact=75, reaction=80, interface_=70;
    int autoSfx=1, autoExtra=2;
    void menu(const wchar_t* path) {
        auto opt=[&](const wchar_t* key,int value,int max){
            return clamp((int)GetPrivateProfileIntW(L"MojaveSense",key,value,path),0,max);
        };
        hdLevel=opt(L"HapticLevel",hdLevel,100);
        field=opt(L"WorldHaptics",field,100);
        swim=opt(L"SwimHaptics",swim,100);
        heart=opt(L"Heartbeat",heart,100);
        landing=opt(L"Landing",landing,100);
        geiger=opt(L"Geiger",geiger,100);
        contact=opt(L"Contact",contact,100);reaction=opt(L"Reactions",reaction,100);interface_=opt(L"Interface",interface_,100);
        sound=opt(L"SoundEffects",sound,100);
        recoil=opt(L"ShotRumble",recoil,100);
        hits=opt(L"DamageRumble",hits,100);
        kick=opt(L"TriggerKick",kick,8);
        left=opt(L"L2",left,8);right=opt(L"R2",right,8);
        melee=opt(L"MeleeTrigger",melee,8);
        autoExtra=opt(L"AutoR2Extra",autoExtra,4);
    }
    void read(const wchar_t* path) {
        auto opt=[&](const wchar_t* key,int value,int max){
            return clamp((int)GetPrivateProfileIntW(L"MojaveSense",key,value,path),0,max);
        };
        enabled=opt(L"Enabled",enabled,1);
        autoSfx=opt(L"AutoModSounds",autoSfx,1);
        hd=opt(L"USBHaptics",hd,1);hdLevel=opt(L"HapticLevel",hdLevel,100);
        melee=opt(L"MeleeTrigger",melee,8);native=opt(L"GameRumble",native,100);
        swim=opt(L"SwimHaptics",swim,100);
        heart=opt(L"Heartbeat",heart,100);landing=opt(L"Landing",landing,100);
        geiger=opt(L"Geiger",geiger,100);
        contact=opt(L"Contact",contact,100);reaction=opt(L"Reactions",reaction,100);interface_=opt(L"Interface",interface_,100);
        field=opt(L"WorldHaptics",field,100);detail=opt(L"WorldDetail",detail,2);
        rumble=opt(L"Rumble",rumble,100);
        left=opt(L"L2",left,8); right=opt(L"R2",right,8);
        sync=opt(L"SyncR2",sync,1);
        autoExtra=opt(L"AutoR2Extra",autoExtra,4);
        automatic=opt(L"AutoProfiles",automatic,1);
        profile=opt(L"FallbackProfile",profile,LastProfile);
        sound=opt(L"SoundEffects",sound,100);
        recoil=opt(L"ShotRumble",recoil,100);
        kick=opt(L"TriggerKick",kick,8);
        hits=opt(L"DamageRumble",hits,100);
        useEffects=opt(L"AudioEvents",useEffects,1);
        enhanced=opt(L"EnhancedRumble",enhanced,1);
    }
};
struct Input {
    XINPUT_GAMEPAD pad{};
    bool touch=false;
};
inline SHORT axis(int v,bool invert=false) {
    // Let Fallout apply its own dead zones. Both possible center values are zero.
    if(v==127 || v==128) return 0;
    if(invert) v=255-v;
    return (SHORT)(v*257-32768);
}
inline bool decode(const Byte* data,int n,bool bt,Input& out) {
    if(!data || n<10) return false;
    bool simple=bt && data[0]==1;
    if(bt ? (!simple && (data[0]!=0x31 || n<12)) : (data[0]!=1 || n<11)) return false;
    const Byte* a=data+(bt&&!simple?2:1);
    const Byte* b=a+(simple?4:7);
    Input sample{};
    XINPUT_GAMEPAD& p=sample.pad;
    p.sThumbLX=axis(a[0]); p.sThumbLY=axis(a[1],true);
    p.sThumbRX=axis(a[2]); p.sThumbRY=axis(a[3],true);
    p.bLeftTrigger=a[simple?7:4]; p.bRightTrigger=a[simple?8:5];
    if(!p.bLeftTrigger && (b[1]&4)) p.bLeftTrigger=255;
    if(!p.bRightTrigger && (b[1]&8)) p.bRightTrigger=255;
    static constexpr WORD dpad[]={1,9,8,10,2,6,4,5,0,0,0,0,0,0,0,0};
    WORD w=dpad[b[0]&15];
    if(b[0]&16) w|=XINPUT_GAMEPAD_X;
    if(b[0]&32) w|=XINPUT_GAMEPAD_A;
    if(b[0]&64) w|=XINPUT_GAMEPAD_B;
    if(b[0]&128) w|=XINPUT_GAMEPAD_Y;
    if(b[1]&1) w|=XINPUT_GAMEPAD_LEFT_SHOULDER;
    if(b[1]&2) w|=XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if(b[1]&16) w|=XINPUT_GAMEPAD_BACK;
    if(b[1]&32) w|=XINPUT_GAMEPAD_START;
    if(b[1]&64) w|=XINPUT_GAMEPAD_LEFT_THUMB;
    if(b[1]&128) w|=XINPUT_GAMEPAD_RIGHT_THUMB;
    sample.touch=(b[2]&2)!=0;
    if(sample.touch) w|=XINPUT_GAMEPAD_BACK;
    p.wButtons=w;
    out=sample;
    return true;
}

struct Effect { Byte v[11]={5}; };
inline Effect zones(int start,int strength,int hz=0) {
    Effect e;
    if(strength<=0) return e;
    e.v[0]=hz?0x26:0x21;
    uint32_t mask=0,forces=0;
    for(int k=clamp(start,0,9);k<10;++k) {
        mask|=1u<<k;
        forces|=uint32_t(clamp(strength,1,8)-1)<<(k*3);
    }
    e.v[1]=Byte(mask); e.v[2]=Byte(mask>>8);
    for(int i=0;i<4;i++) e.v[3+i]=Byte(forces>>(i*8));
    e.v[9]=Byte(clamp(hz,0,255));
    return e;
}
inline Effect wall(int start,int end,int strength) {
    Effect e;
    if(strength<=0) return e;
    start=clamp(start,2,7); end=clamp(end,start+1,8);
    int flags=(1<<start)|(1<<end);
    e.v[0]=0x25; e.v[1]=Byte(flags); e.v[2]=Byte(flags>>8);
    e.v[3]=Byte(clamp(strength,1,8)-1);
    return e;
}
inline Effect encode(std::initializer_list<int> bytes){
    Effect e;int i=0;for(int b:bytes)e.v[i++]=Byte(b);return e;
}
// Separate force for each tenth of the travel. With a frequency the same forces vibrate.
inline Effect bands(const Byte (&force)[10],int hz=0) {
    unsigned mask=0;uint32_t forces=0;
    for(int k=0;k<10;k++)if(force[k]){mask|=1u<<k;forces|=uint32_t(clamp(force[k],1,8)-1)<<(k*3);}
    if(!mask)return {};
    Effect e;e.v[0]=hz?0x26:0x21;e.v[1]=Byte(mask);e.v[2]=Byte(mask>>8);
    for(int i=0;i<4;i++)e.v[3+i]=Byte(forces>>(i*8));
    e.v[9]=Byte(clamp(hz,0,255));return e;
}
// Tension that lets go at the end of the stretch.
inline Effect bow(int start,int end,int strength,int snap) {
    start=clamp(start,0,7);end=clamp(end,start+1,8);
    const int zones=(1<<start)|(1<<end),pair=(clamp(strength,1,8)-1)|((clamp(snap,1,8)-1)<<3);
    return encode({0x22,zones&255,zones>>8,pair&255,pair>>8});
}
struct Response {
    Effect l{},r{};
    Byte large=0,small=0;
    bool enhanced=false,pcm=false;
    bool operator==(const Response& other)const {
        return !memcmp(l.v,other.l.v,11) && !memcmp(r.v,other.r.v,11)
            && large==other.large && small==other.small && enhanced==other.enhanced && pcm==other.pcm;
    }
};
struct Shape {int begin,end,delta,hz,large,small,ms;};
inline Shape shape(int p) {
    // First resistance zone, break zone, force adjustment, recoil frequency,
    // low/high motor envelopes and duration in ms.
    static constexpr Shape table[]={
        {0,0,0,0,0,0,0},{2,5,0,23,60,92,98},{3,6,1,18,88,84,135},
        {2,4,0,15,76,92,78},{4,7,2,10,100,86,215},{3,0,-1,22,44,74,112},
        {5,0,-2,14,39,48,100},{3,6,2,15,91,100,155},{3,6,2,12,100,100,212},
        {2,5,1,16,96,88,174},{2,4,-1,34,32,93,76},{3,6,0,20,78,82,190},
        {4,7,2,26,100,98,244},{2,4,-1,23,58,87,63},{2,5,1,30,85,93,87},
        {2,0,-1,10,68,38,120},{3,0,1,26,75,90,90},{4,7,2,9,100,81,270},
        {4,0,1,12,90,60,186},{3,5,1,17,86,82,144},{2,4,0,32,49,95,71},
        {3,5,1,17,90,95,95},{3,6,1,16,92,72,186},{2,4,-1,36,35,98,105},
        {2,5,-1,24,55,72,140},{3,5,-1,21,24,43,72}
    };
    static_assert(sizeof(table)/sizeof(*table)==LastProfile+1);
    return table[clamp(p,0,LastProfile)];
}
inline bool ranged(int p) { return shape(p).end>0; }
inline bool continuous(int p){
    return p==Auto||p==SMG||p==Minigun||p==Flamer||p==Saw||p==LaserAuto||p==LightMG||p==Cryo;
}
inline bool rapidFire(int m){return m==Auto||m==SMG||m==LightMG||m==LaserAuto||m==Minigun;}
inline uint32_t crc32(const Byte* p,int n,Byte header=0xA2) {
    uint32_t v=0xffffffff;
    for(int i=-1;i<n;i++) {
        v^=(i==-1?header:p[i]);
        for(int j=0;j<8;j++) v=(v>>1)^((v&1)?0xedb88320u:0);
    }
    return ~v;
}
inline int packet(Byte* dst,int size,bool bt,Byte seq,const Response& out) {
    if(!dst || (bt ? size<78 : (size<48||size>64))) return 0;
    memset(dst,0,size);
    dst[0]=bt?0x31:0x02;
    if(bt){ dst[1]=Byte((seq&15)<<4); dst[2]=0x10; }
    Byte* body=dst+(bt?3:1);
    body[0]=out.pcm&&!bt?0x0c:out.enhanced?0x0e:0x0f;
    if(!out.pcm||bt){
        if(out.enhanced)body[38]=0x04;
        body[2]=out.small;body[3]=out.large;
    }
    memcpy(body+10,out.r.v,11); memcpy(body+21,out.l.v,11);
    if(bt) {
        auto crc=crc32(dst,74);
        for(int i=0;i<4;++i) dst[74+i]=Byte(crc>>(8*i));
    }
    return size;
}
}
