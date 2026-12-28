#include "sfx.h"
#include "catalog.h"
#include <cstdio>
#include <cstddef>
#include <cstdarg>
#include <share.h>

// ABI of xNVSE 6.4. The runtime-specific views are only enabled for 1.4.0.525.
namespace {
using U=uint32_t;
struct API {
    U version,runtime,editorVersion,editor;
    void* unused[2];
    void* (*query)(U);
    U (*handle)();
};
struct Info { U version;const char* name;U release; };
struct Message { const char* sender;U type,length;void* payload; };
struct Bus { U version; bool (*listen)(U,const char*,void(*)(Message*)); };
struct Value { union { double number;const unsigned char* form; };unsigned char type;unsigned char padding[7]; };
struct ScriptAPI {
    bool (*call)(void*,void*,void*,Value*,unsigned char,...);
    void* other[4];
    void* (*compile)(const char*);
};
static_assert(sizeof(void*)==4 && offsetof(API,query)==24 && offsetof(ScriptAPI,compile)==20);
static_assert(offsetof(Value,type)==8 && sizeof(Value)==16);
enum : U { Exit=1, MainMenu=2, Preload=6, QuitConsole=7, Postload=8,
           NewGame=14, Deferred=18, Loop=20 };
ScriptAPI* scripts=nullptr;
using namespace ms;
void (__cdecl *send)(int)=nullptr;
void (__cdecl *emit)(int,int)=nullptr;
void (__cdecl *stream)(const Scene*)=nullptr;
void (__cdecl *arm)(const WeaponTag*)=nullptr;
void (__cdecl *move)(const Motion*)=nullptr;
void (__cdecl *strike)(int,int,int)=nullptr;
void (__cdecl *stop)()=nullptr;
bool playing=false,attempted=false,audio=true,session=false,intro=false,muted=false;
void* blocked=nullptr;
DWORD last=0,lastAudio=0,lastForm=0;
void *motion=nullptr,*weapon=nullptr,*health=nullptr,*backup=nullptr;
int priorAmmo=-1,priorAction=-1,current=Relaxed;
double hp=-1;
unsigned weaponID=0,files[sizeof(masters)/sizeof(*masters)]{};
Tracker tracker;
RepeatGuard repeats;
AutoGuard modGuard;
bool autoModSounds=true,dynamicWeapon=false;
bool number(void*,double&);
void *swimming=nullptr,*position[3]{},*vitality=nullptr,*radiation=nullptr;
FILE* journal=nullptr;
void note(const char* format,...){
    if(!journal)return;
    static DWORD flushed=0;const DWORD now=ticks();
    if(ftell(journal)>4*1024*1024){fclose(journal);journal=nullptr;return;}
    fprintf(journal,"%lu.%03lu ",now/1000,now%1000);
    va_list args;va_start(args,format);vfprintf(journal,format,args);va_end(args);
    fputc('\n',journal);if(now-flushed>900){fflush(journal);flushed=now;}
}
// Movement of the player's body, taken from the position once per frame.
struct Mover {
    double previous[3]{};DWORD checked=0,polled=0,vitals=0;
    bool baseline=false,water=false;
    float speed=0,climb=0,fall=0,rads=0,health=1;double dose=-1;DWORD dosed=0;
    Motion out{};
    void stop(){const unsigned a=out.landing,b=out.splash;*this={};out.landing=a;out.splash=b;}
    void update(DWORD now,bool wet,const double* xyz){
        const DWORD dt=now-checked;
        if(!xyz){stop();return;}
        if(baseline&&dt<7)return;
        double d[3]{};for(int i=0;i<3;i++){d[i]=xyz[i]-previous[i];previous[i]=xyz[i];}
        checked=now;
        const double flat=sqrt(d[0]*d[0]+d[1]*d[1]),travel=sqrt(flat*flat+d[2]*d[2]);
        // A door, a fast travel or a console command moves the player at once.
        if(!baseline||dt>260||travel*1000.0/dt>4000){
            baseline=true;speed=climb=fall=0;water=wet;out.wet=wet;out.speed=0;return;
        }
        const float k=dt<60?.35f:.8f;
        speed+=k*(float(wet?travel:flat)*1000.f/dt-speed);
        climb+=(dt<60?.6f:.9f)*(float(d[2])*1000.f/dt-climb);
        if(climb<fall)fall=climb;
        const bool entered=wet&&!water;
        // An ordinary jump lands at some 330 units per second.
        if(fall<-430&&(climb>-130||entered)){
            out.impact=fminf(1,fmaxf(.15f,(-fall-430)/900));
            if(wet){++out.splash;note("splash %.0f",-fall);}else{++out.landing;note("landing %.0f",-fall);}
            fall=0;
        }else if(entered&&climb<-60){out.impact=.25f;++out.splash;}
        if(climb>-20)fall=0;
        if(wet!=water)note(wet?"water in":"water out");
        water=wet;out.wet=wet;out.speed=speed<9?0:fminf(speed,900.f);
    }
    void vital(DWORD now,bool known,double part,bool counted,double total){
        out.health=health=known?float(part):1.f;
        if(!counted){out.rads=rads=0;dose=-1;return;}
        if(dose>=0&&now>dosed){
            const float rate=float(total-dose)*1000.f/(now-dosed);
            rads+=(rate>0&&rate<400?.35f:.6f)*((rate>0&&rate<400?rate:0)-rads);
        }
        dose=total;dosed=now;out.rads=rads<.05f?0:rads;
    }
    bool wetNow=false;
    void sample(DWORD now){
        if(now-polled>=70){double wet=0;wetNow=number(swimming,wet)&&wet!=0;polled=now;}
        double xyz[3]{};bool valid=true;
        for(int i=0;i<3&&valid;i++){
            Value v{};valid=position[i]&&scripts->call(position[i],nullptr,nullptr,&v,0)&&v.type==1&&
                v.number>=-10000000 && v.number<=10000000;
            if(valid)xyz[i]=v.number;
        }
        update(now,wetNow,valid?xyz:nullptr);
        if(now-vitals>=120){
            vitals=now;double part=1,rad=0;
            const bool a=number(vitality,part)&&part>=0&&part<=1.5,b=number(radiation,rad)&&rad>=0;
            vital(now,a,part,b,rad);
        }
        if(move)move(&out);
    }
} mover;
// Sounds of the weapon in hand are let through only while the player is handling it.
DWORD handled=0;bool handlingWeapon=false;
void handle(DWORD now,DWORD length){if(!handlingWeapon||int(now+length-handled)>0){handled=now+length;handlingWeapon=true;}}
bool handlingNow(DWORD now){if(handlingWeapon&&int(now-handled)>0)handlingWeapon=false;return handlingWeapon;}
DWORD reloadStart=0;bool reloadPending=false;
WeaponTag held{};
// What the player caused, and until when a sound may be blamed on it.
DWORD toolAt=0,roundAt=0;
DWORD blowAt=0,parryAt=0,hurtAt=0,ambushAt=0;
// The hit event may come before the engine has written the numbers down. They are read a frame later.
struct Taken {const void* who=nullptr;const void* by=nullptr;bool incoming=false;} blowsTaken[4];
int blowCount=0;
// Hacking and terminal screens. The engine keeps one visibility byte per menu.
bool terminalOpen(){
    __try{
        const auto shown=reinterpret_cast<const unsigned char*>(uintptr_t(GetModuleHandleW(nullptr))+0xDF308F);
        return shown[1055]!=0||shown[1057]!=0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
Busy busyNow(DWORD now){return {blowAt&&now-blowAt<850,parryAt&&now-parryAt<450,terminalOpen()};}
unsigned loaded=0;bool dry=false;
// A latched scene starts on a witnessed transition. Restoring a save establishes
// the baseline, and a real audio source always takes precedence over our fallback.
struct StoryEdge {
    int prior=-1;DWORD start=0,lastSound=0;
    bool active=false,heard=false;
    void observe(int value,int from,int to,DWORD now){
        if(prior==from && value==to){start=now;active=true;}
        prior=value;
    }
    void apply(Scene& scene,int id,unsigned key,DWORD now,int level){
        for(int k=0;k<scene.count;k++)if(scene.sources[k].id==id){
            active=false;heard=true;lastSound=now;return;
        }
        if(!active)return;
        if(heard && now-lastSound<650){active=false;return;}
        if(now-start<90)return;
        if(now-start-90>=DWORD(gateTicks(id))*10){active=false;return;}
        scene.add({key,id,level,0});
    }
};
struct Chapters {
    StoryEdge temple,arm,fort,hidden,army;DWORD checked=0;
} chapters;
void *templeFlag=nullptr,*pulseFlag=nullptr,*fortFlag=nullptr,*hiddenFlag=nullptr,*armyFlag=nullptr;
struct StoryLimit {
    struct Unit{DWORD last=0,start=0;unsigned key=0;bool used=false;};
    Unit entries[extraBase-storyBase+oneShot::Groups]{};
    bool admit(int id,unsigned key,DWORD now){
        const bool extra=oneShot::managed(id);
        if(!extra&&(id<storyBase||id>=cueCount))return true;
        auto& e=entries[extra?extraBase-storyBase+int(oneShot::rule(id).group):id-storyBase];
        const unsigned quiet=extra?oneShot::rule(id).pause:1400u;
        if(!e.used||now-e.last>=quiet){e={now,now,key,true};}
        e.last=now;
        return e.key==key && now-e.start<DWORD(gateTicks(id))*10;
    }
} storyLimit;
void clearState(){
    priorAmmo=priorAction=-1;hp=-1;session=false;current=Relaxed;weaponID=0;
    mover.stop();dynamicWeapon=false;emit(106,0);
    handlingWeapon=reloadPending=dry=false;loaded=0;blowAt=parryAt=hurtAt=ambushAt=0;blowCount=0;
    emit(104,0);muted=true;send(Relaxed);
}
void* expr(const char* x){
    char code[512];
    sprintf_s(code,"begin function {}\n  SetFunctionValue (%s)\nend\n",x);
    return scripts->compile(code);
}
bool number(void* sc,double& out){
    Value v{};
    if(!sc||!scripts->call(sc,nullptr,nullptr,&v,0)||v.type!=1 || !(v.number>=-100000 && v.number<=100000000))return false;
    out=v.number;return true;
}
void* questFlag(const char* master,const char* id,const char* field){
    char code[512];
    sprintf_s(code,
        "begin function {}\n  ref q\n  let q := GetFormFromMod \"%s\" \"%s\"\n"
        "  if q\n    SetFunctionValue (GetVariable \"%s\" q)\n  endif\nend\n",
        master,id,field);
    return scripts->compile(code);
}
void* disabledFlag(const char* id){
    char code[300];
    sprintf_s(code,"begin function {}\n  ref q\n  let q := GetFormFromMod \"FalloutNV.esm\" \"%s\"\n"
          "  if q\n    SetFunctionValue (q.GetDisabled)\n  endif\nend\n",id);
    return scripts->compile(code);
}
void chapterEvents(Scene& scene,DWORD now){
    auto& a=chapters;
    if(now-a.checked>=100){
        a.checked=now;double x=0;
        if(number(pulseFlag,x))a.arm.observe(int(x),1,0,now);
        if(number(fortFlag,x))a.fort.observe(int(x),1,0,now);
        if(number(hiddenFlag,x))a.hidden.observe(int(x),0,1,now);
        if(number(templeFlag,x))a.temple.observe(int(x),0,1,now);
        if(number(armyFlag,x))a.army.observe(int(x),1,2,now);
    }
    a.arm.apply(scene,437,0xfa177fae,now,78);
    a.fort.apply(scene,fortDemo,0xfa1349e4,now,83);
    a.hidden.apply(scene,valleyDemo,0xfa161869,now,88);
    a.temple.apply(scene,templeCue,0xfa009388,now,87);
    a.army.apply(scene,1222,0xfa154233,now,75);
}
void init() {
    attempted=true;
    motion=scripts->compile(
       "begin function {}\n"
       "  if MenuMode\n"
       "    SetFunctionValue 0\n"
       "  elseif Player.IsWeaponOut == 0\n"
       "    SetFunctionValue 1\n"
       "  else\n"
       "    SetFunctionValue (64 + (Player.GetAnimAction) + 2 + (GetPlayerCurrentAmmoRounds) * 32)\n"
       "  endif\n"
       "end\n");
    swimming=expr("IsPlayerSwimming");
    position[0]=expr("Player.GetPos X");position[1]=expr("Player.GetPos Y");position[2]=expr("Player.GetPos Z");
    weapon=expr("Player.GetEquippedObject 5");
    backup=expr("GetWeaponType (Player.GetEquippedObject 5)");
    health=expr("Player.GetAV Health");
    vitality=expr("Player.GetHealthPercentage");
    radiation=expr("Player.GetAV RadiationRads");
    blocked=expr("GetPlayerControlsDisabledAlt 2 0 0 1 0 0 0 0");
    for(unsigned k=1;k<sizeof(masters)/sizeof(*masters);k++) {
        char source[128];sprintf_s(source,"GetModIndex \"%s\"",masters[k]);
        double value=0;
        files[k]=number(expr(source),value)&&value>0&&value<255?unsigned(value):256;
    }
    if(GetModuleHandleW(L"jip_nvse.dll")){
        pulseFlag=disabledFlag("177FAE");fortFlag=disabledFlag("1349E4");
        hiddenFlag=questFlag("FalloutNV.esm","161869","BunkerDestroyed");
        // A persistent reference changes once. Do not follow the 0.5 s
        // camera shake loop or the shared office-building rumble.
        if(files[4]<255)templeFlag=questFlag("LonesomeRoad.esm","009388","bTempleCollapseSoundOnce");
        armyFlag=questFlag("FalloutNV.esm","154233","bSecuritronVaultActive");
    }
    send(motion&&weapon?101:102);
}
int fallback(int type,bool automatic,unsigned skill=0,int projectiles=1,int damage=0) {
    if(type<3)return automatic?Saw:type==2?HeavyMelee:Melee;
    if(type>=10)return Thrown;
    if(skill==35||type==9)return Launcher;
    if(skill==34||type==4||type==7)return automatic?LaserAuto:type==6?Plasma:Laser;
    if(projectiles>2)return Shotgun;
    if(type==8)return automatic?Minigun:Heavy;
    if(automatic)return type==3?SMG:Auto;
    if(type==3)return damage>37?Revolver:Sidearm;
    return damage>75?Sniper:Rifle;
}
// Read only the public TESFullName string while the form is on the game thread.
bool weaponName(const unsigned char* base,wchar_t (&lower)[160]){
    char name[160]{};
    __try{
        const char* text=nullptr;unsigned short len=0;
        memcpy(&text,base+0x34,sizeof(text));memcpy(&len,base+0x38,2);
        if(!text||!len||len>=sizeof(name))return false;
        memcpy(name,text,len);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    wchar_t result[160]{};
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,result,160)&&
       !MultiByteToWideChar(1251,0,name,-1,result,160))return false;
    return LCMapStringW(LOCALE_INVARIANT,LCMAP_LOWERCASE,result,-1,lower,160)>0;
}
int modWeapon(int type,bool automatic,unsigned skill,int projectiles,int damage,int clip,
              float rate,bool scope,const wchar_t* name){
    if(type<3||type>=10)return fallback(type,automatic,skill,projectiles,damage);
    auto has=[&](const wchar_t* a){return wcsstr(name,a)!=nullptr;};
    if(skill==35||type==9||has(L"missile launcher")||has(L"гранатом")||has(L"ракетниц"))return Launcher;
    if(has(L"gauss")||has(L"гаусс"))return Gauss;
    if(has(L"cryo")||has(L"крио"))return Cryo;
    if(has(L"alien blaster")||has(L"бластер чуж")||has(L"инопланет"))return Alien;
    if(has(L"flamer")||has(L"flamethrower")||has(L"огнем"))return Flamer;
    if(has(L"railway")||has(L"railgun")||has(L"рельсотр")||has(L"железнодор"))return Railway;
    if(has(L"dart gun")||has(L"дротик"))return Dart;
    if(has(L"plasma")||has(L"плазм"))return automatic?LaserAuto:Plasma;
    if(has(L"laser")||has(L"лазер")||skill==34||type==4||type==7)
        return automatic?LaserAuto:(type==8&&rate>=8.f?Flamer:Laser);
    if(projectiles>=3||has(L"shotgun")||has(L"дробов")||has(L"обрез"))return Shotgun;
    if(has(L"minigun")||has(L"миниган")||has(L"gatling"))return Minigun;
    if(type==8)return automatic?Minigun:Heavy;
    if(automatic){
        if(type==3||has(L"smg")||has(L"пистолет-пулем"))return SMG;
        if(clip>=65||has(L"lmg")||has(L"machine gun")||has(L"пулем"))return LightMG;
        return Auto;
    }
    if(has(L"lever")||has(L"рычаж")||has(L"винчестер"))return Lever;
    if(type==3&&(has(L"revolver")||has(L"револьв")||(clip>0&&clip<=6&&damage>=25)))return Revolver;
    if(type==5&&(has(L"sniper")||has(L"anti-materiel")||has(L"снайпер")||(scope&&clip<=10&&damage>=40)))return Sniper;
    return fallback(type,automatic,skill,projectiles,damage);
}
// Damage, weight and the firing sound, read on the game thread like the name above.
void describe(const unsigned char* base,WeaponTag& tag){
    tag={};
    __try{
        if(!base||base[4]!=0x28)return;
        unsigned short damage=0;
        memcpy(&tag.form,base+0x0c,4);memcpy(&damage,base+0xa0,2);memcpy(&tag.weight,base+0x90,4);
        tag.damage=float(damage);tag.clip=base[0xb0];tag.type=base[0xf4];
        memcpy(&tag.rate,base+((base[0x100]&2)?0x134:0x14c),4);
        if(!(tag.rate>0&&tag.rate<200))tag.rate=0;
        if(!(tag.weight>=0&&tag.weight<1000))tag.weight=0;
        // The record lists a 3D, a distant, a 2D and a looping report. The 2D one is what the
        // player hears. A distant one has no attack left, so it comes last.
        int best=0;
        for(int slot=0;slot<4;slot++){
            const unsigned char* sound=nullptr;memcpy(&sound,base+0x21c+4*slot,4);
            if(!sound||sound[4]!=0x0d)continue;
            const char* path=nullptr;unsigned short len=0;
            memcpy(&path,sound+0x34,4);memcpy(&len,sound+0x38,2);
            if(!path||len<4||len>240)continue;
            char name[256]{};memcpy(name,path,len);_strlwr_s(name);
            const int rank=strstr(name,"dist")?1:strstr(name,"2d")?4:strstr(name,"_lp")?2:3;
            if(rank<=best)continue;
            const unsigned file=soundFile(name),folder=soundFolder(name);
            if(file||folder){best=rank;tag.file=file;tag.folder=folder;}
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){tag.file=tag.folder=0;}
}
int identify(const unsigned char* base,unsigned& id) {
    dynamicWeapon=false;
    // TESForm and TESObjectWEAP prefix fields, as documented by the NVSE SDK.
    if(!base)return Melee;
    if(base[4]!=0x28)return -1;
    memcpy(&id,base+0x0C,sizeof(id));
    for(auto rule:rules)
        if((id&0xffffff)==rule.id && files[rule.file]==(id>>24))return rule.mode;
    unsigned skill=0;unsigned short damage=0;
    memcpy(&skill,base+0x15c,4);memcpy(&damage,base+0xa0,2);
    dynamicWeapon=true;
    wchar_t name[160]{};weaponName(base,name);
    float rate=0;memcpy(&rate,base+0x134,4);
    return modWeapon(base[0xf4],(base[0x100]&2)!=0,skill,base[0x11e],damage,base[0xb0],
                     rate,(base[0x100]&4)!=0,name);
}
int readWeapon(unsigned& id){
    Value v{};
    if(weapon && scripts->call(weapon,nullptr,nullptr,&v,0) && v.type==2) {
        int p=identify(v.form,id);
        if(p>=0){
            if(v.form&&id!=held.form)describe(v.form,held);
            return p;
        }
    }
    double vtype=0;
    if(number(backup,vtype) && vtype>=0 && vtype<=13)return fallback(int(vtype),vtype==6);
    return Sidearm;
}
void selectScene(SoundBatch& batch,bool accept,bool cinematic,DWORD now,Scene& scene){
    for(int k=0;k<batch.used;k++){
        auto& m=batch.items[k];
        if(m.novel&&!m.own&&!m.heavy&&!m.touch)m.allowed=modGuard.admit(m.key,now,m.level,accept&&autoModSounds);
    }
    const bool paused=!accept&&!cinematic;
    for(int k=0;k<batch.used;k++){
        auto item=batch.items[k];
        if(item.id<0||item.id>=cueCount||(!item.touch&&(paused||(!accept&&!scripted(item.id)))))continue;
        if(item.touch){
            // Lock picks, terminals and V.A.T.S. speak while the game itself is paused.
            if(!accept&&item.what!=Touching::Ui&&item.what!=Touching::Self)continue;
            // A jam is not a reload any more. Its first sound keeps the window open for the rest of it.
            if(item.what==Touching::Tool||item.what==Touching::Air){handle(now,1500);reloadPending=false;toolAt=now;}
            Track t{item.key,item.id,item.level,item.loop,item.path,item.novel,item.side};t.touch=int(item.what);scene.add(t);continue;
        }
        if(item.own){
            if(!accept||!handlingNow(now))continue;
            scene.add({item.key,item.id,item.level,0,item.path,item.novel,0.f,true});
            if(localVoice(item.id).frames||item.novel){reloadPending=false;toolAt=now;}
            continue;
        }
        // A march goes on for minutes, so the limits for incidental sounds do not apply.
        if(item.heavy){scene.add({item.key,item.id,item.level,0,item.path,true,item.side,false,true});continue;}
        if(item.novel){
            if(item.allowed)scene.add({item.key,item.id,item.level,0,item.path,true,item.side});
            continue;
        }
        int family=cues[item.id].family;
        // Water sounds can be made by NPCs. Only the player's state and motion may start a stroke.
        if(isStroke(family))continue;
        if(oneShot::managed(item.id)&&(item.loop||item.level<oneShot::rule(item.id).minimum))continue;
        if(!storyLimit.admit(item.id,item.key,now))continue;
        if(!repeats.admit(family,now,item.level))continue;
        scene.add({item.key,item.id,item.level,item.loop,item.path,false,item.side});
    }
    if(paused)return;
    chapterEvents(scene,now);
}
// The camera is the listener. Trust its numbers only while they agree with the player's position.
bool listen(Ear& ear){
    __try{
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const unsigned char* audioSystem=nullptr;const unsigned char* listener=nullptr;
        memcpy(&audioSystem,reinterpret_cast<const void*>(base+0xDF6D98),4);
        if(audioSystem)memcpy(&listener,audioSystem+0x10,4);
        if(!listener)return false;
        memcpy(ear.at,listener+4,12);memcpy(ear.top,listener+0x4c,12);memcpy(ear.front,listener+0x58,12);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    return true;
}
Ear ears(){
    Ear ear{};
    if(!mover.baseline)return ear;
    float apart=0;bool heard=listen(ear);
    for(int i=0;i<3;i++){const float d=float(mover.previous[i])-ear.at[i];apart+=d*d;}
    ear.known=true;
    if(!heard||!(apart<1200.f*1200.f)){
        for(int i=0;i<3;i++)ear.at[i]=float(mover.previous[i]);
        ear.at[2]+=110;return ear;
    }
    float f=0,t=0,x=0;
    for(int i=0;i<3;i++){f+=ear.front[i]*ear.front[i];t+=ear.top[i]*ear.top[i];x+=ear.front[i]*ear.top[i];}
    ear.facing=f>.9f&&f<1.1f&&t>.9f&&t<1.1f&&fabsf(x)<.1f&&ear.top[2]>.02f;
    return ear;
}
Tracker logged;
void logSound(unsigned key,const char* path,unsigned flags,int level,float dist,float side,int decision){
    static const char* names[]={"play","actor","background","light","distant","secondary","unknown","blast"};
    static const char* causes[]={"","menu","self","contact","parry","menu","tool","breath"};
    if(!journal||logged.seen(key))return;
    note("sound %-10s level %3d dist %6.0f side %+.2f flags %05x %s",decision>100?causes[decision-100]:decision==100?"own":names[decision&7],level,dist,side,flags,path);
}
void audioScan(bool accept,bool cinematic=false){
    if(!audio)return;
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto view=reinterpret_cast<const AudioView*>(base+0xDF6EF0);
    SoundBatch batch;
    bool valid=collect(view,&batch,autoModSounds,ears(),busyNow(ticks()));
    if(!valid)batch.used=0;
    // The report that was really heard: silencers and mods change it, the record does not.
    if(accept&&batch.fire&&held.form&&batch.fire!=held.file){
        held.file=batch.fire;if(arm)arm(&held);
        note("report %08x",held.file);
    }
    emit(100,valid?1:0);
    Scene scene{};
    selectScene(batch,accept,cinematic,ticks(),scene);
    int seen=0,ignored=0;
    for(int k=0;k<batch.used;k++){
        auto item=batch.items[k];
        bool selected=item.id>=0 && (accept || (cinematic && scripted(item.id)));
        if(item.own||item.touch||(item.id>=0 && isStroke(cues[item.id].family)))continue;
        if(tracker.seen(item.key))continue;
        seen++;
        if(item.novel){
            if(!item.allowed||item.kind<0)ignored++;
            else emit(200+item.kind,item.level);
            continue;
        }
        if(item.kind<0 || !accept){if(!selected)ignored++;continue;}
        if(item.kind==Action || (current==Relaxed && item.kind!=Blast && item.kind!=Thunder)){
            ignored++;continue;
        }
        // HD uses the bank for matched cues. Keep a generic pulse for Bluetooth.
        if(selected)emit(200+item.kind,item.level);
    }
    if(stream)stream(&scene);
    if(seen)emit(101,seen);
    if(ignored)emit(102,ignored);
}
int priorPose=-1;
// Loss of balance is a state of the player's process, not a sound.
int knocked(){
    __try{
        const unsigned char* player=nullptr;const unsigned char* process=nullptr;
        memcpy(&player,reinterpret_cast<const void*>(uintptr_t(GetModuleHandleW(nullptr))+0xDDEA3C),4);
        if(player)memcpy(&process,player+0x68,4);
        return process?process[0x13c]:0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
void reactions(DWORD now,int action){
    const int down=knocked(),pose=down==1||down==2||down==3?2:action==10?1:0;
    if(priorPose>=0&&pose>priorPose&&strike){strike(pose==2?Floored:Reel,pose==2?100:88,0);note(pose==2?"knocked down":"stagger");}
    priorPose=pose;(void)now;
}
struct HitFacts {unsigned source=0,target=0,weapon=0,flags=0;float health=0,mass=0;int type=-1;float from[3]{};bool ok=false;};
HitFacts readHit(const void* who,const void* by,bool incoming){
    HitFacts h;
    __try{
        const unsigned char* player=nullptr;const unsigned char* process=nullptr;const unsigned char* hit=nullptr;
        memcpy(&player,reinterpret_cast<const void*>(uintptr_t(GetModuleHandleW(nullptr))+0xDDEA3C),4);
        if(!player||(incoming?who:by)!=player)return h;
        memcpy(&process,player+0x68,4);if(!process)return h;
        memcpy(&hit,process+(incoming?0x240:0x254),4);if(!hit)return h;
        const void* source=nullptr;const void* target=nullptr;memcpy(&source,hit,4);memcpy(&target,hit+4,4);
        // An explosion has no attacker of its own, so the player's wounds are taken from anybody.
        if(target!=who||(!incoming&&source!=by))return h;
        memcpy(&h.health,hit+0x14,4);memcpy(&h.flags,hit+0x58,4);
        const unsigned char* gun=nullptr;memcpy(&gun,hit+0x30,4);
        if(gun&&gun[4]==0x28){h.type=gun[0xf4];memcpy(&h.mass,gun+0x90,4);}
        // A blast hurts from where it went off, a bullet from where it was fired.
        const void* origin=source;if(h.flags&0x2000u)memcpy(&origin,hit+8,4);
        if(!origin)origin=source?source:by;
        if(origin&&origin!=who)memcpy(h.from,static_cast<const unsigned char*>(origin)+0x30,12);
        h.ok=h.health>=0&&h.health<100000;
    }__except(EXCEPTION_EXECUTE_HANDLER){h.ok=false;}
    return h;
}
const void* playerRef(){
    __try{const void* p=nullptr;memcpy(&p,reinterpret_cast<const void*>(uintptr_t(GetModuleHandleW(nullptr))+0xDDEA3C),4);return p;}
    __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
void hitEvent(DWORD now,const HitFacts& h,bool incoming,const Ear& ear){
    if(!h.ok||!strike)return;
    const bool blade=h.type>=0&&h.type<=2;
    if(!incoming){
        if(h.health<=0||(h.flags&0x2000u))return;
        if((h.flags&0x400u)&&(!ambushAt||now-ambushAt>240)){ambushAt=now;strike(Ambush,100,0);note("sneak attack");}
        if(blade||h.type<0){
            const float power=h.type<0?.25f:fminf(1,.18f+log2f(1+fmaxf(0,h.mass))*.19f);
            strike(Contact,clamp(int(100*power),18,100),0);blowAt=now;note("contact %.2f",power);
        }
        return;
    }
    float dist=-1,side=0;place(ear,h.from,dist,side);const int lean=int(side*100);
    if((h.flags&1u)&&blade&&!(h.flags&0x2000u)){parryAt=now;strike(Guard,92,lean/2);note("parry side %d",lean);if(h.health<=0)return;}
    if(h.health<=0)return;
    hurtAt=now;
    if(h.flags&0x2000u)strike(Scorched,clamp(int(h.health*1.6f)+45,50,100),lean);
    else strike(-1,clamp(int(h.health*2)+18,20,100),lean);
    if(h.flags&0x80u)strike(Broken,100,lean/2);
    note("hurt %.1f side %d flags %x",h.health,lean,h.flags);
}
Ear ears();
bool observing(){return playing&&!muted&&!intro;}
void __cdecl onHit(void*,void* args){
    if(!args||!observing())return;
    void* const* a=static_cast<void* const*>(args);const void* me=playerRef();
    if(!me||(a[0]!=me&&a[1]!=me))return;
    if(blowCount<4)blowsTaken[blowCount++]={a[0],a[1],a[0]==me};
}
void settle(DWORD now){
    if(!blowCount)return;
    const Ear ear=ears();const int n=blowCount;blowCount=0;
    for(int k=0;k<n;k++){const auto& b=blowsTaken[k];hitEvent(now,readHit(b.who,b.by,b.incoming),b.incoming,ear);}
}
struct Events {void* first[3];bool (*set)(const char*,void(__cdecl*)(void*,void*));bool (*drop)(const char*,void(__cdecl*)(void*,void*));};
Events* events=nullptr;
void subscribe(){
    if(!events||!events->set||!events->drop)return;
    events->drop("onhit",onHit);
    note("hit event %d",events->set("onhit",onHit));
}
void onMessage(Message* m) {
    if(!m)return;
    switch(m->type) {
        case Exit:case QuitConsole:playing=false;stop();return;
        case MainMenu:case Preload:chapters={};storyLimit={};modGuard={};repeats={};tracker={};playing=false;clearState();return;
        case Postload:case NewGame:chapters={};storyLimit={};modGuard={};repeats={};tracker={};intro=m->type==NewGame;playing=true;clearState();last=ticks()-80;subscribe();return;
        case Deferred:send(Relaxed);return;
        case Loop:break;
        default:return;
    }
    const DWORD now=ticks();
    if(now-last<7)return;
    last=now;
    const bool first=!attempted;
    if(first){init();subscribe();}
    if(!playing && !first){
        if(now-lastAudio>200){audioScan(false);lastAudio=now;send(Relaxed);}
        return;
    }
    double snapshot=0;
    if(!number(motion,snapshot)){
        if(playing && !intro && muted){emit(105,0);muted=false;}
        send(motion?103:102);send(playing&&!intro?Sidearm:Relaxed);
        audioScan(false);return;
    }
    send(101);
    double frozen=0;
    bool cannotFight=playing && snapshot>0 && number(blocked,frozen) && frozen!=0;
    if(playing && !cannotFight && snapshot>=64)intro=false;
    if(!playing || snapshot<=0 || cannotFight || intro) {
        if(!muted||session)clearState();
        send(Relaxed);audioScan(false,playing&&snapshot>0);return;
    }
    if(muted){emit(105,0);muted=false;}
    settle(now);
    double life=0;
    if(number(health,life)) {
        // Blows with a known attacker arrive through the hit event with their direction.
        if(hp>life+0.9 && life>=0 && (!hurtAt||now-hurtAt>320)){
            emit(Hit,clamp(int((hp-life)*2)+18,20,100));note("hit %.1f of %.1f",hp-life,hp);
        }
        hp=life;
    }
    mover.sample(now);
    int packed=int(snapshot)-64;
    if(packed<0) {
        current=Relaxed;weaponID=0;priorAmmo=priorAction=-1;session=false;dry=false;loaded=0;reloadPending=false;priorPose=-1;
        reactions(now,-1);send(Relaxed);audioScan(true);return;
    }
    int action=(packed%32)-2,ammo=packed/32;
    if(!session || now-lastForm>=90 || action==0 || action==1 || ammo!=priorAmmo) {
        unsigned nextID=0;
        int next=readWeapon(nextID);
        if(!session||nextID!=weaponID||next!=current){
            priorAmmo=priorAction=-1;loaded=0;dry=false;reloadPending=false;
            if(held.form!=nextID)held={};
            if(arm)arm(&held);
            note("weapon %08x class %d damage %.0f weight %.1f file %08x folder %08x",nextID,next,held.damage,held.weight,held.file,held.folder);
        }
        current=next;weaponID=nextID;lastForm=now;session=true;
        emit(103,int(weaponID));emit(106,dynamicWeapon?1:0);
    }
    send(current);
    if(current!=Relaxed) {
        // Tube magazines and cylinders are loaded round by round in states of their own.
        const bool reloading=action==9||(action>=15&&action<=17),was=priorAction==9||(priorAction>=15&&priorAction<=17);
        if(reloading||action==0||action==1)handle(now,450);
        if(reloading && !was){
            // Bluetooth gets one pattern. Over USB the real magazine and bolt sounds follow the
            // animation, and the pattern only stands in when none of them turns up.
            emit(200+Reload,80);reloadStart=now;reloadPending=true;note("reload");
        }
        if(reloadPending&&now-reloadStart>420){reloadPending=false;emit(Reload,72);}
        if(ammo>0)loaded=weaponID;
        // One cartridge at a time. The counter grows with each of them, so none is missed even
        // when an animation has no sound for it.
        if(reloading&&priorAmmo>=0&&ammo>priorAmmo&&ammo-priorAmmo<=2&&(!roundAt||now-roundAt>140)&&strike){
            roundAt=now;note("round %d",ammo);if(!toolAt||now-toolAt>220)strike(Round,95,0);
        }
        const bool empty=ammo==0&&loaded==weaponID&&!reloading&&ranged(current);
        if(empty!=dry){dry=empty;emit(107,dry?1:0);}
        if((current==Melee||current==HeavyMelee||current==Saw)&&action>=2&&action<=4)blowAt=now;
        reactions(now,action);
        if(priorAmmo>=0 && ammo<priorAmmo && !reloading && action!=0 && action!=1)
        {
            emit(Shot,100);handle(now,rapidFire(current)?300:1300);note("shot ammo %d",ammo);
        }else if((current==Melee || current==HeavyMelee || current==Saw) && action==2 && priorAction!=2)
            emit(Shot,83);
        else if(current==Thrown && action==6 && priorAction!=6)emit(Shot,90);
    }
    priorAmmo=ammo;priorAction=action;
    audioScan(true);
}
template<class F> void bind(HMODULE dll,const char* symbol,F& target) {
    auto entry=GetProcAddress(dll,symbol);memcpy(&target,&entry,sizeof(target));
}
}
extern "C" __declspec(dllexport) bool NVSEPlugin_Query(const API* api, Info* info) {
    if(!api||!info)return false;
    *info={1,"MojaveSense",110};
    return !api->editor && api->version>=0x06040000 && api->runtime==0x040020d0;
}
extern "C" __declspec(dllexport) bool NVSEPlugin_Load(const API* api) {
    HMODULE bridge=GetModuleHandleW(L"xinput1_3.dll");
    if(!bridge || !api || !api->query || !api->handle)return false;
    bind(bridge,"MojaveSenseProfile",send);
    bind(bridge,"MojaveSenseExit",stop);
    bind(bridge,"MojaveSenseEvent",emit);
    bind(bridge,"MojaveSenseScene34",stream);
    bind(bridge,"MojaveSenseStrike",strike);
    bind(bridge,"MojaveSenseWeapon",arm);
    bind(bridge,"MojaveSenseMotion",move);
    wchar_t file[MAX_PATH]{};
    if(GetModuleFileNameW(bridge,file,MAX_PATH)<MAX_PATH){
        auto slash=wcsrchr(file,L'\\');
        if(slash && slash-file<MAX_PATH-20) {
            slash[1]=0;wcscat_s(file,L"MojaveSense.ini");
            audio=GetPrivateProfileIntW(L"MojaveSense",L"AudioEvents",1,file)!=0;
            autoModSounds=GetPrivateProfileIntW(L"MojaveSense",L"AutoModSounds",1,file)!=0;
            if(GetPrivateProfileIntW(L"MojaveSense",L"Log",0,file)){
                wchar_t* tail=wcsrchr(file,L'\\');wcscpy_s(tail+1,MAX_PATH-(tail+1-file),L"MojaveSense.log");
                journal=_wfsopen(file,L"w",_SH_DENYWR);soundLog=logSound;
            }
        }
    }
    scripts=static_cast<ScriptAPI*>(api->query(6));
    auto bus=static_cast<Bus*>(api->query(2));
    events=static_cast<Events*>(api->query(8));
    if(!send||!stop||!emit||!stream||!arm||!move||!strike||!scripts||!scripts->compile||!scripts->call||!bus||
       bus->version<4||!bus->listen)return false;
    if(!bus->listen(api->handle(),"NVSE",onMessage))return false;
    send(ms::Relaxed);
    return true;
}
