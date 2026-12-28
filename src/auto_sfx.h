#pragma once
#include "dynamics.h"
#include "auto_ids.h"
namespace ms {
template<size_t N>inline bool listed(const unsigned (&a)[N],unsigned h){
    unsigned low=0,high=unsigned(N);
    while(low<high){unsigned m=(high+low)/2; if(a[m]<h)low=m+1;else high=m;}
    return low<N&&a[low]==h;
}
inline unsigned fxName(const char* raw,char (&path)[260]){
    if(!raw||!*raw)return 0;
    int i=0;
    for(;i<253&&raw[i];++i){
        char c=raw[i];path[i]=c=='/'?'\\':(c>='A'&&c<='Z')?char(c+32):c;
    }
    path[i]=0;
    if(i==253||strstr(path,"..")||strchr(path,':'))return 0;
    const char* p=path;
    if(!strncmp(p,"data\\",5))p+=5;
    if(!strncmp(p,"sound\\",6)){p+=6;if(strncmp(p,"fx\\",3))return 0;}
    if(p!=path)memmove(path,p,strlen(p)+1);
    if(strncmp(path,"fx\\",3)&&strchr(path,'\\')){
        memmove(path+3,path,strlen(path)+1);memcpy(path,"fx\\",3);
    }
    const char* ext=strrchr(path,'.');
    if(!ext||(strcmp(ext,".wav")&&strcmp(ext,".ogg")&&strcmp(ext,".mp3")))return 0;
    return soundKey(path);
}
// Liberty Prime and the behemoth shake the ground. The engine files their steps under footsteps.
inline bool heavyStep(const char* name){
    return (strstr(name,"libertyprime\\foot\\")&&!strstr(name,"_far"))||strstr(name,"behemoth\\foot\\");
}
// Sounds that make sense only when the player caused them. The plugin says when that is so.
enum class Touching : int {None,Ui,Self,Blow,Parry,Screen,Tool,Air};
struct Claim {Touching what=Touching::None;float gain=0;};
inline Claim claim(const char* s){
    auto has=[&](const char* q){return strstr(s,q)!=nullptr;};
    if(!strncmp(s,"fx\\ui\\",6)){
        static constexpr struct {const char* part;float gain;} list[]={
            {"lockpicking\\cylinderturn",0.75f},{"lockpicking\\cylindersqueak",0.78f},
            {"lockpicking\\picktension",0.68f},{"lockpicking\\pickmovement",0.42f},{"lockpicking\\pickbreak",1.f},
            {"lockpicking\\unlock",1.f},
            {"hacking\\char\\enter",0.9f},{"hacking\\char\\multiple",0.62f},{"hacking\\char\\single",0.46f},{"hacking\\ui_hacking_passgood",0.78f},{"hacking\\ui_hacking_passbad",0.74f},
            {"vats\\ui_vats_enter",0.76f}};
        for(const auto& row:list)if(has(row.part))return {Touching::Ui,row.gain};
        // The same clicks serve every menu of the game. They count only on a terminal screen.
        if(has("ui_menu_focus")||has("ui_menu_prevnext"))return {Touching::Screen,.95f};
        return {};
    }
    // Animation packs give a jammed gun a life of its own: a breath through the barrel, a fist, a shake.
    if(!has("\\npc\\")&&!has("\\fol\\")&&!has("\\obj\\")&&!has("\\amb\\")&&!has("\\emt\\")&&!has("\\qst\\")&&!has("\\voc\\")&&!has("\\mus\\")){
        if(has("\\blow")&&!has("blowup")&&!has("blowback"))return {Touching::Air,1.f};
        if(has("jam")||has("_punch")||has("_smack")||has("\\slap")||has("canshake"))return {Touching::Tool,1.f};
    }
    if(has("human\\using\\stimpak"))return {Touching::Self,.9f};
    if(has("wpn\\block\\"))return {Touching::Parry,.95f};
    if(has("fx\\melee\\")||has("wpn\\hand\\hit\\")||has("zapglove\\impact")||has("bangglass"))return {Touching::Blow,1.f};
    return {};
}
// These are never picked up by the ordinary scan, so the bank has to ask for them by name.
inline bool wanted(const char* s){const auto w=claim(s).what;return w==Touching::Ui||w==Touching::Self||w==Touching::Screen||w==Touching::Air||w==Touching::Tool;}
struct Route {int id=-1,kind=-1;unsigned path=0;bool novel=false;};
// Bank key of a sound file. The bank files both formats under the WAV name.
inline unsigned soundFile(const char* raw){
    char s[260]{};if(!fxName(raw,s))return 0;
    char* ext=strrchr(s,'.');if(!strcmp(ext,".ogg"))memcpy(ext,".wav",5);
    return soundKey(s);
}
// Bank key of a folder. Weapon records may name one and let the game pick a take.
inline unsigned soundFolder(const char* raw){
    char s[260]{};if(!raw||!*raw)return 0;
    const size_t n=strlen(raw);if(n>240)return 0;
    char full[260]{};memcpy(full,raw,n);
    const char* dot=strrchr(full,'.');const char* cut=strrchr(full,'\\');const char* other=strrchr(full,'/');
    if(other>cut)cut=other;
    if(!dot||dot<cut){
        if(cut!=full+n-1)strcat_s(full,"\\");
        strcat_s(full,"x.wav");
    }
    if(!fxName(full,s))return 0;
    *strrchr(s,'\\')=0;return soundKey(s);
}
inline bool modSafe(const char* s,unsigned flags,unsigned state){
    if((flags&(4|8|0x10|0x800|0x100000))||(state&(0x410|0x20000)))return false;
    for(auto word:{"bighorn","big_horn","\\npc\\","\\creature","\\fst\\","\\fol\\","\\voc\\","\\ui\\","\\mus\\","\\emt\\",
        "ambient","ambiental","ambience","amb_","roomtone","distant","3ddist","_dist_","idle","loop","_lp","lpm.","lp.wav","lp.ogg","_hum","drone",
        "radio","music","dialog","voice","speech","song","mus_","vocal","chatter","speaker","pipboy","interface","menu","ui_",
        "generator","reactor","turbine","machine_idle","convey","machinery","ventilat","ventshaft","compressor","assemblyline","fan_",
        "heartbeat","breath","foot","step","stomp","walk","sneak","sprint","running","jump","scuff","foley","shuffle","movement",
        "rustle","rattle","swim","water","splash","wading","rain_","wind_","windmill","insect","buzz","birds","bark","growl",
        "firedry","dryfire","shellbounce","shellcase","casing","tail_","_tail","reverb","echo","silence.","silent.","placeholder"})
        if(strstr(s,word))return false;
    return true;
}
// Animation packs name their magazines, slides and shells freely. Such a sound counts as weapon
// handling only: it plays for the gun in the player's hands and stays silent for everybody else.
inline bool handlingName(const char* s){
    for(auto no:{"\\drs\\","\\obj\\","\\qst\\","\\trp\\","\\phy\\","\\itm\\","\\fx\\fx\\","\\amb\\","weather\\","explosion","door","gate","expl","fire","shoot","swing",
        "attack","spin","image","magic","magnet","damage","bullet_","impact","ricochet","\\hit_","_hit"})if(strstr(s,no))return false;
    const char* cut=strrchr(s,'\\');const char* name=cut?cut+1:s;
    for(auto part:{"slide","bolt","lever","shellin","shellsin","shellout","shellsout","rack","chamber","charg","cock","hammer","cylinder","speedload",
        "mag","clip","pump","belt","feed","insert","eject","reload","safety","latch"})if(strstr(name,part))return true;
    bool gun=false;
    for(auto type:{"wpn","weapon","rifle","shotgun","pistol","revolver","smg","carbine","minigun","sniper","machinegun","repeater","launcher","lmg","laser","plasma","gauss"})gun=gun||strstr(s,type);
    if(!gun)return false;
    for(auto part:{"open","close","release","draw","grab","equip","click","lock","place","pull","push","cover","handle","load","round","cell","battery","barrel",
        "tube","lid","catch","twist","holster","crank","turn","start"})if(strstr(name,part))return true;
    // Takes are numbered: drum_in.wav, magin2.wav, shellin (3).wav.
    const char* dot=strrchr(name,'.');int n=dot?int(dot-name):int(strlen(name));
    while(n>0&&(strchr("0123456789() _-",name[n-1])))--n;
    return (n>=2&&!strncmp(name+n-2,"in",2))||(n>=3&&!strncmp(name+n-3,"out",3));
}
inline Route route(const char* raw,unsigned flags,unsigned state,int id,int oldKind,bool automatic){
    Route r{id,oldKind,0,false};
    if(!raw)return {};
    char s[260]{};unsigned h=fxName(raw,s);
    if(id>=0){
        auto ext=strrchr(s,'.');
        if(ext&&!strcmp(ext,".ogg"))r.path=oggMarker;
    }
    if(!h)return id>=0?r:Route{};
    bool full=strchr(s,'\\')!=nullptr;
    if(id>=0)return r;
    // The event only lends its slot here. The step itself comes from the scanned file.
    if(heavyStep(s)||wanted(s))return automatic?Route{743,-1,h,true}:Route{};
    if(full?listed(curatedPaths,h):listed(curatedNames,h))return {};
    if(!automatic||!modSafe(s,flags,state))return {};
    auto has=[&](const char* q){return strstr(s,q)!=nullptr;};
    int sample=-1,kind=-1;
    const bool gun=has("wpn")||has("weapon")||has("rifle")||has("shotgun")||has("pistol")||has("revolver")||
        has("smg")||has("carbine")||has("minigun")||has("sniper")||has("machinegun")||has("gunshot");
    if(has("explosion")||has("explode")||has("detonat")||has("_blast_")||has("earthquake")||has("collapse")||
         has("rockslide")||has("nuke_")||has("missilelaunch")||has("rocketlaunch")||has("rocket_launch")||has("missile_launch")||has("destruct")||has("buildingfall")){
        sample=h&1?289:1980;kind=Blast;
    }else if(has("thunder")||has("lightningstrike")){sample=1189;kind=Thunder;}
    else if(has("ricochet")||has("bulletby")||has("bullet_whiz")){sample=h&1?470:1256;kind=Ricochet;}
    else if(has("bullet_hit")||has("bulletimpact")||has("bullet_impact")||has("melee_hit")||has("glassbreak")||
        has("metal clang")||has("glass_break")||has("shatter")||(has("impact")&&(has("metal")||has("projectile")||gun))){
        sample=743;kind=Impact;
    }else if((has("vaultdoor")||has("blastdoor")||has("vaultgear")||has("gate_")||has("elevator")||has("hatch_")||has("drs_")||has("door_"))&&
                  (has("open")||has("close")||has("slam"))){sample=has("open")?781:1527;kind=Impact;}
    else if((has("vertibird")||has("rotor"))&&(has("flyby")||has("land")||has("takeoff")||has("approach"))){
        sample=demos[0];kind=Nearby;
    }else if(has("teleport")&&(has("start")||has("activate")||has("arrival")||has("transfer"))){sample=743;kind=Impact;}
    else if((gun||has("_reload")||has("reload_"))&&(has("reload")||has("mag_in")||has("magout")||has("magin")||has("_bolt_")||has("cock_"))){
        sample=h&1?397:214;kind=Reload;
    }else if(gun&&(has("fire")||has("shoot")||has("attack")||has("gunshot")||has("_shot_")||has("_shot."))){
        sample=has("laser")?824:has("plasma")?1381:has("shotgun")?1692:has("pistol")?998:has("launcher")?1581:841;
        kind=Nearby; // Only an actual player action can kick the adaptive trigger.
    }else if(handlingName(s)){sample=h&1?397:214;kind=Reload;}
    if(sample<0||sample>=cueCount)return {};
    return {sample,kind,h,true};
}
// Magazines, bolts, levers, drawing and holstering.
inline bool handling(const char* raw,const Route& r){
    if(r.id<0||r.id>=cueCount)return false;
    const int f=cues[r.id].family;
    if(f!=11&&f!=20&&r.kind!=Reload)return false;
    char s[260]{};fxName(raw,s);
    return !strstr(s,"fire")&&!strstr(s,"shoot")&&!strstr(s,"swing")&&!strstr(s,"attack")&&
        !strstr(s,"spin")&&!strstr(s,"_lp");
}
inline bool gunReport(const char* raw,const Route& r){
    if(r.id<0||r.id>=cueCount||(cues[r.id].family!=10&&cues[r.id].family!=11))return false;
    char s[260]{};fxName(raw,s);
    if(cues[r.id].family==11&&(!strstr(s,"fire")||strstr(s,"reload")))return false;
    return !strstr(s,"spin")&&!strstr(s,"_lp")&&!strstr(s,"projectile")&&!strstr(s,"dry");
}
// Do not retrigger a held instance, even across a pause. A stream of distinct keys
// also has a finite burst budget, independent of file names and sample variations.
struct AutoGuard {
    struct Entry {unsigned key=0;DWORD start=0;bool used=false,ok=false;};
    Entry seen[256]{};unsigned next=0;
    DWORD last=0,start=0,lastStart=0;bool burst=false,fired=false;
    bool admit(unsigned key,DWORD now,int level,bool live){
        for(const auto& e:seen)if(e.used&&e.key==key)return live&&e.ok&&now-e.start<850;
        bool fresh=!burst||now-last>=1350;
        if(fresh){burst=true;start=now;}
        last=now;
        bool ok=live&&level>=16&&now-start<1850&&(!fired||now-lastStart>=80);
        if(ok){lastStart=now;fired=true;}
        seen[next++&255]={key,now,true,ok};
        return ok;
    }
};
}
