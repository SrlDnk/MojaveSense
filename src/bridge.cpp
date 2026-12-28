#include "device.h"
#include "dynamics.h"
#include "monitor.h"
#include "haptics.h"
#include "indexer.h"
#include <process.h>
#pragma warning(disable:4995)

using namespace ms;

namespace {
INIT_ONCE once=INIT_ONCE_STATIC_INIT;
SRWLOCK gate=SRWLOCK_INIT;
Settings settings;
wchar_t menuPath[MAX_PATH]{};
HMODULE systemXI=nullptr;
Status local{};
Status* stats=&local;
HANDLE reportMapping=nullptr;
HANDLE ready=nullptr,neutral=nullptr;
struct Shared {
    bool connected=false,enabled=true,hasProfile=false,quit=false,front=false,quiet=false;
    DWORD lastPoll=0,lastFX=0,lastProfile=0,detachedAt=0;
    bool reconnecting=false;
    bool present(DWORD now)const{return connected||(reconnecting&&now-detachedAt<2200);}
    int requested=Relaxed;
    XINPUT_STATE state{};
    XINPUT_VIBRATION rumble{};
    Mixer mix{};
} data;
struct Lock {
    Lock(){AcquireSRWLockExclusive(&gate);}
    ~Lock(){ReleaseSRWLockExclusive(&gate);}
};
template<class T> T original(const char* name) {
    FARPROC f=systemXI?GetProcAddress(systemXI,name):nullptr;
    T result=nullptr;
    static_assert(sizeof(result)==sizeof(f));
    memcpy(&result,&f,sizeof(f)); return result;
}
bool inFront() {
    DWORD pid=0; GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    return pid==GetCurrentProcessId();
}
unsigned __stdcall service(void*) {
    Device device;
    Haptics hd;
    Settings current=settings;
    if(*menuPath) current.menu(menuPath);
    DWORD lastConfig=ticks();
    FILETIME stamp{};
    bool started=false;
    for(;;) {
        {Lock g; if(data.quit)break;}
        if(!device.open()) {
            SetEvent(ready);
            bool recent=false;{Lock g;recent=data.present(ticks());}
            Sleep(recent?160:1000);
            continue;
        }
        hd.begin(device.bt,device.edge,current);
        Input input;
        DWORD lastRead=ticks(),lastSend=0,lastCheck=lastRead-100;
        bool usable=false,focus=false,down=false,sent=false,failed=false;
        Response previous;
        DWORD retryWrite=0;unsigned failedWrites=0,letGo=0;bool wasCocked=false;
        for(;;) {
            int read=device.read(input,5);
            DWORD now=ticks();
            if(*menuPath && now-lastConfig>=1500){
                lastConfig=now;
                WIN32_FILE_ATTRIBUTE_DATA attr{};
                if(GetFileAttributesExW(menuPath,GetFileExInfoStandard,&attr) &&
                   CompareFileTime(&stamp,&attr.ftLastWriteTime)!=0){
                    stamp=attr.ftLastWriteTime;
                    Settings next=settings;
                    next.menu(menuPath);
                    if((current.hdLevel==0)!=(next.hdLevel==0))hd.begin(device.bt,device.edge,next);
                    else hd.configure(next);
                    current=next;
                    sent=false;
                }
            }
            if(read<0 || now-lastRead>1800) break;
            if(read==1){lastRead=now;usable=true;}
            if(now-lastCheck>=24){focus=inFront();lastCheck=now;}
            Shared snap;
            {Lock g; snap=data;}
            if(snap.quit) break;
            if(!usable) continue;
            // Some cinematics stop polling XInput while the game thread still submits scenes.
            bool scriptedFrame=snap.quiet && snap.mix.scene.count && now-snap.mix.refreshed<=150;
            bool live=focus && snap.enabled && (now-snap.lastPoll<850||scriptedFrame);
            int mode=current.profile;
            if(current.automatic && snap.hasProfile)
                mode=now-snap.lastProfile<900?snap.requested:Relaxed;
            if(!live) mode=Relaxed;
            auto p=input.pad;
            Kick kick=live&&!snap.quiet?snap.mix.recoil(current,now,mode):Kick{};
            // The hammer of an empty gun falls where the click of the lever is.
            const bool cocked=input.pad.bRightTrigger>=128;
            if(cocked&&!wasCocked&&live&&!snap.quiet&&snap.mix.dry&&!kick.phase){Lock g;data.mix.strike(Click,90,0,now);}
            wasCocked=cocked;
            // Letting go ends the kick, so the next pull meets the trigger as it was.
            if(input.pad.bRightTrigger<36)letGo=snap.mix.shots;
            if(letGo==snap.mix.shots)kick={};
            p.bRightTrigger=synced(p.bRightTrigger,mode,current,down,kick.phase!=0,snap.mix.tag);
            if(!live) p={};
            {
                Lock g;
                if(!data.connected || memcmp(&data.state.Gamepad,&p,sizeof(p))) {
                    data.state.dwPacketNumber++;
                    data.state.Gamepad=p;
                }
                data.front=live;data.connected=true;data.reconnecting=false;
                if(!live){ data.rumble={};data.mix.clear(); }
            }
            stats->connected=1;stats->wireless=device.bt;stats->front=live;stats->profile=mode;
            if(!started){SetEvent(ready);started=true;}
            XINPUT_VIBRATION v=live && now-snap.lastFX<2500 ? snap.rumble:XINPUT_VIBRATION{};
            bool play=live && !snap.quiet;
            if(!play)v={};
            const int stock=snap.hasProfile?current.native:100;
            v.wLeftMotorSpeed=WORD(unsigned(v.wLeftMotorSpeed)*stock/100);
            v.wRightMotorSpeed=WORD(unsigned(v.wRightMotorSpeed)*stock/100);
            bool cinematic=live && snap.quiet && snap.mix.scene.count && now-snap.mix.refreshed<=150;
            hd.submit(snap.mix,v.wLeftMotorSpeed,v.wRightMotorSpeed,play||cinematic);
            bool pcm=hd.ready();
            stats->hd=pcm;stats->pcmFrames=hd.count();stats->hdError=hd.result();stats->quiet=snap.quiet;
            if(play){
                snap.mix.mix(current,now,v.wLeftMotorSpeed,v.wRightMotorSpeed);
                bodyRumble(snap.mix.body,current,now,v.wLeftMotorSpeed,v.wRightMotorSpeed);
            }
            // The finger leaves the kick zone while it is being pushed out.
            const Byte pull=kick.phase&&input.pad.bRightTrigger>=36?Byte(255):input.pad.bRightTrigger;
            Response next=effects(current,mode,pull,v.wLeftMotorSpeed,v.wRightMotorSpeed,kick,snap.mix.dry,snap.mix.tag);
            // A parried blow lands on the arm that holds the block.
            const DWORD parry=now-snap.mix.parried;
            if(play&&current.kick&&current.left&&snap.mix.parried&&parry<150&&input.pad.bLeftTrigger>=36)
                next.l=parry<92?zones(0,clamp(current.kick+1,1,8)):Effect{};
            if(pcm){next.pcm=true;next.large=next.small=0;}
            if(current.hd && !device.bt && !current.hdLevel)next.large=next.small=0;
            if(!sent || (!(previous==next) && now-lastSend>=4) || (live && now-lastSend>=700)) {
                if(failedWrites&&now-retryWrite<90)continue;
                if(!device.write(next)) {
                    stats->errors++;retryWrite=now;
                    if(++failedWrites>=4){failed=true;break;}
                    continue;
                }
                failedWrites=0;
                stats->outputs++;
                previous=next;lastSend=now;sent=true;
            }
        }
        hd.submit({},0,0,false);stats->hd=0;
        stats->connected=0;stats->front=0;
        {Lock g;
            if(data.connected&&!data.quit){
                data.reconnecting=true;data.detachedAt=ticks();
                ++data.state.dwPacketNumber;data.state.Gamepad={};
            }
            data.connected=false;data.rumble={};data.front=false;data.mix.clear();
        }
        if(sent || failed)device.write(effects(current,Relaxed,0,0,0));
        device.close(); hd.end();
        {Lock g; if(data.quit)break;}
        Sleep(120);
    }
    SetEvent(neutral);
    return 0;
}
BOOL CALLBACK initialize(PINIT_ONCE,void*,void**) {
    wchar_t path[MAX_PATH]{};
    UINT n=GetSystemDirectoryW(path,MAX_PATH);
    if(n && n+16<MAX_PATH) {
        wcscat_s(path,L"\\xinput1_3.dll");
        systemXI=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n || n>=MAX_PATH)return TRUE;
    wchar_t* file=wcsrchr(path,L'\\');
    if(!file || _wcsicmp(file+1,L"FalloutNV.exe")) return TRUE;
    *++file=0;
    constexpr wchar_t menuSuffix[]=L"Data\\Config\\MojaveSense.ini";
    if((file-path)+_countof(menuSuffix)<=_countof(menuPath)){
        wcscpy_s(menuPath,path);wcscat_s(menuPath,menuSuffix);
    }
    if(file-path+18>=MAX_PATH)return TRUE;
    wcscat_s(path,L"MojaveSense.ini");
    settings.read(path);
    if(!settings.enabled) return TRUE;
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Status),signalName);
    if(mapping){
        auto view=static_cast<Status*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Status)));
        // Keep the mapping named and available to the companion until process exit.
        if(view){*view=local;stats=view;stats->schema=1;reportMapping=mapping;}
        else CloseHandle(mapping);
    }
    HMODULE keep=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&once),&keep))return TRUE;
    if(settings.useEffects&&settings.hd){
        HANDLE scan=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,indexMods,settings.autoSfx?nullptr:reinterpret_cast<void*>(1),0,nullptr));
        if(scan)CloseHandle(scan);
    }
    ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    neutral=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!ready||!neutral)return TRUE;
    {Lock g;data.lastPoll=ticks();}
    HANDLE th=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,service,nullptr,0,nullptr));
    if(th) {
        CloseHandle(th);
        // FNV can detect a pad only during its first poll on some setups.
        WaitForSingleObject(ready,230);
    }
    return TRUE;
}
inline void start(){ InitOnceExecuteOnce(&once,initialize,nullptr,nullptr); }
}

// The optional xNVSE module sends small integers only. It never runs HID I/O.
extern "C" void __cdecl MojaveSenseProfile(int mode) {
    start();
    if(mode>=100 && mode<=103){stats->script=mode-100;return;}
    if(mode<0 || mode>LastProfile)return;
    Lock g;
    stats->plugin=1;
    if(mode!=data.requested)data.mix.p[Shot]={};
    stats->activeMode=mode;
    data.hasProfile=true; data.lastProfile=ticks(); data.requested=mode;
}
extern "C" void __cdecl MojaveSenseEvent(int kind,int level) {
    Lock g;
    if(kind==100){stats->audioReady=level;return;}
    if(kind==101){stats->seen+=level;return;}
    if(kind==102){stats->filtered+=level;return;}
    if(kind==103){stats->weapon=level;return;}
    if(kind==104){stats->worldVoices=0;data.mix.clear();data.rumble={};data.quiet=true;return;}
    if(kind==105){data.quiet=false;return;}
    if(kind==106){stats->dynamicWeapon=level;return;}
    if(kind==107){data.mix.dry=level!=0;return;}
    if(kind>=200&&kind<200+Count){
        if(stats->hd)return;
        kind-=200;
    }
    else if(kind==Reload&&!stats->hd)return;
    if(data.quiet)return;
    if(!data.connected||!data.front||!data.enabled)return;
    const int mode=settings.automatic && data.hasProfile?data.requested:settings.profile;
    if(data.mix.push(kind,level,mode,ticks())){
        stats->lastCue=kind+1;
        if(kind==Shot)stats->shots++;
        else if(kind==Hit)stats->damage++;
        else stats->sfx++;
    }
}
extern "C" void __cdecl MojaveSenseWeapon(const WeaponTag* tag) {
    if(!tag)return;
    Lock g;if(tag->form!=data.mix.tag.form)data.mix.dry=false;
    data.mix.tag=*tag;
}
extern "C" void __cdecl MojaveSenseMotion(const Motion* next) {
    if(!next)return;
    Lock g;
    if(data.quiet||!data.connected||!data.front||!data.enabled){data.mix.body.wet=0;data.mix.body.updated=0;return;}
    data.mix.body=*next;data.mix.body.updated=ticks();
}
extern "C" void __cdecl MojaveSenseStrike(int kind,int level,int side) {
    Lock g;
    if(data.quiet||!data.connected||!data.front||!data.enabled)return;
    const float lean=clamp(side,-100,100)*.01f;const DWORD now=ticks();
    if(kind<0){if(data.mix.push(Hit,level,data.requested,now)){data.mix.p[Hit].side=lean;stats->damage++;}}
    else data.mix.strike(kind,level,lean,now);
}
extern "C" void __cdecl MojaveSenseScene34(const Scene* next) {
    if(!next||next->count<0||next->count>sceneSlots)return;
    Lock g;
    Scene checked{};
    if(data.connected&&(data.front||data.quiet)&&data.enabled&&settings.useEffects&&settings.field){
        for(int i=0;i<next->count;i++){
            Track x=next->sources[i];
            if(x.id<0||x.id>=cueCount||x.level<1||x.level>100||(data.quiet&&!scripted(x.id)&&x.touch!=1&&x.touch!=2))continue;
            if(x.novel&&!x.touch&&(data.quiet||!settings.autoSfx))continue;
            checked.add(x);
            bool fresh=true;
            for(int j=0;j<data.mix.scene.count;j++){
                Track y=data.mix.scene.sources[j];if(x.key==y.key && x.id==y.id)fresh=false;
            }
            if(fresh){
                stats->lastWorld=x.id+1;stats->worldCount++;stats->family=cues[x.id].family;
                stats->source=lookupWave(x.path)?2:x.novel?1:0;
                if(stats->source)stats->autoCount++;
            }
        }
    }
    stats->worldVoices=checked.count;
    data.mix.scene=checked;data.mix.refreshed=ticks();
}
extern "C" void __cdecl MojaveSenseExit() {
    bool wait;
    {Lock g;data.quit=true;wait=data.connected;}
    if(wait && neutral) WaitForSingleObject(neutral,180);
}
extern "C" DWORD WINAPI XInputGetState(DWORD index,XINPUT_STATE* state) WIN_NOEXCEPT {
    if(!state || index>=4)return ERROR_BAD_ARGUMENTS;
    start();
    if(index==0) {
        Lock g; data.lastPoll=ticks();stats->polls++;
        if(data.present(data.lastPoll)) {
            *state=data.state;
            if(!data.enabled || !data.front) state->Gamepad={};
            return ERROR_SUCCESS;
        }
    }
    auto f=original<decltype(&XInputGetState)>("XInputGetState");
    return f?f(index,state):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputSetState(DWORD index,XINPUT_VIBRATION* value) WIN_NOEXCEPT {
    if(!value || index>=4)return ERROR_BAD_ARGUMENTS;
    start();
    if(index==0) {
        Lock g;
        if(data.present(ticks())) {
            if(!data.connected)return ERROR_SUCCESS;
            if(value->wLeftMotorSpeed || value->wRightMotorSpeed)stats->rumble++;
            if(data.enabled && data.front && !data.quiet){data.rumble=*value;data.lastFX=ticks();}
            return ERROR_SUCCESS;
        }
    }
    auto f=original<decltype(&XInputSetState)>("XInputSetState");
    return f?f(index,value):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputGetCapabilities(DWORD i,DWORD flags,XINPUT_CAPABILITIES* c) WIN_NOEXCEPT {
    if(!c||i>=4)return ERROR_BAD_ARGUMENTS;
    start();
    if(i==0) {
        Lock g;
        if(data.present(ticks())){
            *c={};c->Type=XINPUT_DEVTYPE_GAMEPAD;c->SubType=XINPUT_DEVSUBTYPE_GAMEPAD;
            c->Flags=XINPUT_CAPS_FFB_SUPPORTED;
            c->Gamepad={0xf3ff,255,255,32767,32767,32767,32767};
            c->Vibration={65535,65535};return ERROR_SUCCESS;
        }
    }
    auto f=original<decltype(&XInputGetCapabilities)>("XInputGetCapabilities");
    return f?f(i,flags,c):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" void WINAPI XInputEnable(BOOL enable) WIN_NOEXCEPT {
    start();
    {Lock g;data.enabled=enable!=FALSE;if(!enable)data.rumble={};}
    auto f=original<decltype(&XInputEnable)>("XInputEnable");
    if(f)f(enable);
}
extern "C" DWORD WINAPI XInputGetDSoundAudioDeviceGuids(DWORD i,GUID* a,GUID* b) {
    start();auto f=original<decltype(&XInputGetDSoundAudioDeviceGuids)>("XInputGetDSoundAudioDeviceGuids");
    return f?f(i,a,b):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputGetBatteryInformation(DWORD i,BYTE t,XINPUT_BATTERY_INFORMATION* b) WIN_NOEXCEPT {
    start();auto f=original<decltype(&XInputGetBatteryInformation)>("XInputGetBatteryInformation");
    return f?f(i,t,b):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputGetKeystroke(DWORD i,DWORD r,XINPUT_KEYSTROKE* k) WIN_NOEXCEPT {
    start();auto f=original<decltype(&XInputGetKeystroke)>("XInputGetKeystroke");
    return f?f(i,r,k):ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputGetStateEx(DWORD i,XINPUT_STATE* s) {
    return XInputGetState(i,s);
}
