#include <initializer_list>
#include "glyphs.h"
#include "waves.h"
#include "profiles.cpp"
#include "device.h"
#include "indexer.h"
#include <vector>
#include <cstdio>
#include <cstdlib>

using namespace ms;
int verified=0;
int received=-1,scriptState=0,weaponCode=0,compileCalls=0,tally[Count]{};
bool closed=false;
unsigned char form[0x164]={};
int wetFlag=0;
double testPosition[3]{};
int observedHP=200,lockedControls=0;
void fakeSend(int v){ if(v>=100)scriptState=v;else received=v; }
void fakeEmit(int k,int level){if(k>=200)k-=200;if(k>=0&&k<Count&&level>0)tally[k]++;}
void fakeStop(){closed=true;}
WeaponTag armed{};Motion moved{};
void fakeArm(const WeaponTag* t){armed=*t;}
void fakeMove(const Motion* m){moved=*m;}
int struckKind[Moments+1]{},struckSide=0;
void fakeStrike(int kind,int level,int side){if(level>0)++struckKind[kind+1];struckSide=side;}
void* fakeCompile(const char*){compileCalls++;return (void*)(uintptr_t(compileCalls));}
bool fakeCall(void* f,void*,void*,Value* out,unsigned char,...){
    out->type=1;out->number=0;
    if(f==motion)out->number=weaponCode;
    if(swimming&&f==swimming)out->number=wetFlag;
    for(int k=0;k<3;k++)if(position[k]&&f==position[k])out->number=testPosition[k];
    if(f==blocked)out->number=lockedControls;
    if(f==health)out->number=observedHP;
    if(f==weapon){out->type=2;out->form=form;}
    return true;
}
void dispatch(U event) {
    Message m{"NVSE",event,0,nullptr};
    last=ticks()-80;
    onMessage(&m);
}
#define CHECK(test) do{ if(!(test)){printf("FAIL line %d: %s\n",__LINE__,#test);exit(1);}++verified;}while(0)
static void checkMods(){
    auto classify=[](const char* path,unsigned flags=0,unsigned state=0,bool enable=true){
        return route(path,flags,state,cueFor(path,flags,state),soundType(path,flags,state),enable);
    };
    auto r=classify("Data/Sound/FX/WPN/NewMod/PulseRifle_Fire_2D.wav");
    CHECK(r.id>=0&&r.novel&&r.kind==Nearby&&r.path==soundKey("fx\\wpn\\newmod\\pulserifle_fire_2d.wav"));
    for(auto raw:{"fx/wpN/newmod/rifle_fire_01.ogg","sound/fx/mymod/rocketlaunch.mp3","fx/mod/door_open.wav",
        "fx/mod/sfx_huge_explosion.ogg","data/sound/fx/mod/vertibird_takeoff.wav","fx/Mod/teleport_activate.wav",
        "fx/mod/shotgun_reload.wav","fx/mod/glassbreak.wav","fx/mod/lightningstrike.wav","fx/mod/bullet_whiz.wav"})
        CHECK(classify(raw).novel);
    for(auto raw:{"sound/fx/npc/bighorner/wpn_swing_fire.wav","fx/npc/dog/door_open.wav","fx/custom/ventilation_explosion.wav",
        "fx/mod/radio_explosion.ogg","fx/mod/music_explosion.wav","fx/mod/big_horn_impact.wav","fx/wpn/test_fire_lp.wav",
        "fx/custom/door_idle_open.wav","fx/Mod/shotgun_footstep_fire.wav","fx/Mod/door_open_loop.ogg","fx/wpN/test/laser_fire_reverb.wav",
        "fx/fst/space_rifle_fire.wav","fx/newmod/reactor_explosion.ogg","fx/newmod/steps_explosion.wav","sound/voice/wpN/fire.wav",
        "sound/fx/mod/../rifle_fire.wav","fx/mod/amb_explosion.wav","fx/mod/door_hum_open.wav","fx/custom/unidentified.wav"}){
        auto v=classify(raw);CHECK(!v.novel&&v.id<0&&v.kind<0);
    }
    for(unsigned flags:{4u,8u,16u,0x800u,0x100000u})CHECK(!classify("fx/custom/shotgun_fire.wav",flags).novel);
    for(unsigned state:{0x20000u,0x10u,0x400u})CHECK(!classify("fx/custom/shotgun_fire.wav",0,state).novel);
    CHECK(classify("fx/custom/shotgun_fire.wav",0,0,false).id<0);
    CHECK(classify("fx/wpn/pistol_police/fire_2d/wpn_policepistol_fire_2d_01.wav").id==998);
    CHECK(!classify("fx/wpn/pistol_police/fire_2d/wpn_policepistol_fire_2d_01.wav").novel);
    AutoGuard guard;
    CHECK(!guard.admit(0,0,85,false)&&!guard.admit(0,80,85,true));
    CHECK(!guard.admit(1,150,9,true)&&guard.admit(2,225,95,true));
    CHECK(guard.admit(2,255,90,true)&&!guard.admit(2,1100,95,true));
    for(unsigned j=0;j<600;j++){bool ok=guard.admit(j+1000,1200+j*100,88,true);if(j>8)CHECK(!ok);}
    CHECK(guard.admit(7800,64000,92,true));
    SoundBatch b{};b.used=1;b.items[0]={700,Nearby,88,r.id,0,r.path,true};
    Scene scene{};selectScene(b,false,true,100,scene);CHECK(!scene.count);
    selectScene(b,true,false,120,scene);CHECK(!scene.count);
    b.items[0].key++;selectScene(b,true,false,380,scene);CHECK(scene.count==1&&scene.sources[0].novel);
    modGuard={};
    CHECK(modWeapon(5,false,0,1,43,9,0,true,L"пушка")==Sniper);
    CHECK(modWeapon(6,true,0,1,21,100,10,false,L"m60")==LightMG);
    CHECK(modWeapon(5,false,0,6,25,8,2,false,L"new weapon")==Shotgun);
    CHECK(modWeapon(3,false,0,1,11,6,2,false,L"револьвер")==Revolver);
    CHECK(modWeapon(2,false,0,1,58,0,0,false,L"plasma rifle")==HeavyMelee);
    CHECK(modWeapon(9,false,35,1,55,1,0,false,L"rocket")==Launcher);
    CHECK(modWeapon(3,true,0,1,11,19,12,false,L"smg")==SMG);
    CHECK(modWeapon(7,false,34,1,18,3,1,false,L"плазменная винтовка")==Plasma);
    CHECK(modWeapon(10,false,35,1,88,0,1,false,L"grenade")==Thrown);
    unsigned char test[0x164]{};test[4]=0x28;test[0xf4]=5;test[15]=0xad;
    const char* text="Винтовка Гаусса";unsigned short len=(unsigned short)strlen(text);unsigned result=0;
    memcpy(test+0x34,&text,4);memcpy(test+0x38,&len,2);
    CHECK(identify(test,result)==Gauss&&dynamicWeapon&&result==0xad000000);
    const unsigned size=16000;
    std::vector<Byte> input(size+44);
    auto put=[&](unsigned at,unsigned n,int length=4){memcpy(input.data()+at,&n,length);};
    memcpy(input.data(),"RIFF",4);memcpy(input.data()+8,"WAVEfmt ",8);memcpy(input.data()+36,"data",4);
    put(4,size+36);put(16,16);put(20,1,2);put(22,1,2);put(24,8000);put(28,16000);put(32,2,2);put(34,16,2);put(40,size);
    auto signal=[&](int hz,bool steady){
        for(int j=0;j<8000;j++){
            short value=short(21000*sinf(float(j)*hz*.00078539816f)*(steady?1.f:expf(-j/700.f)));
            memcpy(input.data()+44+2*j,&value,2);
        }
    };
    ModWave bass{},high{},flat{};
    auto analyze=[&](ModWave& v){return analyzeWave(input.data(),unsigned(input.size()),v);};
    CHECK(analyze(flat)&&flat.length==0);
    signal(80,true);CHECK(analyze(flat)&&!flat.length);
    signal(60,false);CHECK(analyze(bass)&&bass.length==100);
    signal(1700,false);CHECK(analyze(high)&&high.length==100);
    CHECK(bass.frame[4]>high.frame[4]&&high.frame[6]>bass.frame[6]);
    for(unsigned n=0;n<45;n++)CHECK(!analyzeWave(input.data(),n,flat));
    put(40,0xffffffff);CHECK(!analyze(flat));put(40,size);
    put(22,0,2);CHECK(!analyze(flat));put(22,1,2);
    auto duration=[&](unsigned seconds){
        input.resize(size*seconds+44);put(4,size*seconds+36);put(40,size*seconds);
    };
    duration(18);CHECK(analyze(flat)&&flat.length==modFrames);
    duration(30);CHECK(analyze(flat)&&flat.length==modFrames);
    duration(31);CHECK(!analyze(flat));
    duration(1);
    wchar_t temp[160]{};swprintf_s(temp,L"test-mod-%lu",GetCurrentProcessId());
    CHECK(CreateDirectoryW(temp,nullptr));
    auto writeSample=[&](const wchar_t* name){
        wchar_t path[250]{};swprintf_s(path,L"%s\\%s",temp,name);
        FILE* file=nullptr;CHECK(!_wfopen_s(&file,path,L"wb")&&file);
        CHECK(fwrite(input.data(),1,input.size(),file)==input.size());fclose(file);
    };
    writeSample(L"rifle_fire_01.wav");writeSample(L"generator_explosion.wav");
    bank::Builder scan;scan.sources.loose(temp);scan.generate({});scan.publish();CHECK(cacheReady==1);
    auto testPath=classify("FX/rifle_fire_01.wav");auto wave=lookupWave(testPath.path);
    CHECK(wave&&wave->length==100&&!memcmp(wave->frame,high.frame,400));
    for(auto n:{L"rifle_fire_01.wav",L"generator_explosion.wav"}){
        wchar_t path[250]{};swprintf_s(path,L"%s\\%s",temp,n);CHECK(DeleteFileW(path));
    }
    CHECK(RemoveDirectoryW(temp));
    SceneSynth synth;Scene local;local.add({334,testPath.id,100,0,testPath.path,true});synth.sync(local,Settings{});
    CHECK(synth.players[0].wave==wave);float peak=0;
    for(int j=0;j<96000;j++){
        float l=0,q=0;synth.sample(l,q);
        if(fabsf(q)>peak)peak=fabsf(q);
        if(j>=38400&&(l!=0||q!=0))CHECK(false);
    }
    CHECK(peak>.005f);
    printf("Mod WAV scan, modulation, dry run, timeout and weapon checks passed. Peak %.3f\n",peak);
}
int main(int argc,char** argv){
    {
        auto check=[](const char* path,unsigned flags=0){return cueFor(path,flags,0);};
        const char* replacement="fx/obj/vertibird/blades/obj_vertibird_blades_a_lp.ogg";
        auto ogg=route(replacement,0,0,check(replacement),-1,false);
        CHECK(ogg.id==demos[0]&&ogg.path==oggMarker&&!ogg.novel);
        CHECK(check("amb_thestripgate_alarm_01.ogg",0x121)==extraBase+8);
        CHECK(check("amb_thestripgate_alarm_01.ogg",0x122)<0);
        for(int id=extraBase;id<cueCount;++id){
            CHECK(!oneShot::allowed(id,16,0)&&!oneShot::allowed(id,0,0x20000));
            CHECK(oneShot::allowed(id,0x121,0)==(id!=templeCue)&&!oneShot::allowed(id,0x12a,0)&&!oneShot::allowed(id,0x921,0));
            CHECK(cueIndex(cues[id].hash)==(id==templeCue?-1:id));
        }
        // A load into an already collapsed temple is silent.
        StoryEdge collapseEdge{};Scene sceneTest{};
        collapseEdge.observe(1,0,1,100);collapseEdge.apply(sceneTest,templeCue,7,210,90);CHECK(!sceneTest.count);
        collapseEdge.observe(0,0,1,300);collapseEdge.observe(1,0,1,400);
        collapseEdge.apply(sceneTest,templeCue,7,520,90);CHECK(sceneTest.count==1);
        sceneTest={};collapseEdge.observe(1,0,1,3050);collapseEdge.apply(sceneTest,templeCue,7,3050,90);CHECK(!sceneTest.count);
        for(int id=0;id<cueCount;id++){
            auto tag=oneShot::category(id);if(tag<oneShot::Departure||tag>=oneShot::Groups||id==templeCue)continue;
            CHECK(!oneShot::allowed(id,16,0)&&!oneShot::allowed(id,0,0x20000));
            CHECK(!oneShot::allowed(id,0,0x410)&&!oneShot::allowed(id,0x100000,0));
            StoryLimit flood{};CHECK(flood.admit(id,7,0));
            for(DWORD t=20;t<=60000;t+=20){
                CHECK(!flood.admit(id,t+8,t));
                CHECK(flood.admit(id,7,t)==(t<gateTicks(id)*10u));
            }
            CHECK(flood.admit(id,99,80000));
        }
        CHECK(cueFor("npc_ede_flyaway.ogg",0,0)>=0);
        CHECK(cueFor("fx_explosion_nuke_small_2d.wav",0x1121,0)>=0);
        CHECK(cueFor("qst_missilelaunch_explode_pt1.wav",0x122,0)>=0);
        CHECK(cueFor("qst_dividerumble.wav",0x1122,0)>=0);
        CHECK(cueFor("qst_dividerumble.wav",0x1132,0)<0);
        CHECK(cueFor("obj_bombcollar_deathbeep.wav",0x1121,0)>=0);
        CHECK(cueFor("obj_bombcollar_deathbeep.wav",0x1131,0)<0);
        StoryLimit guard{};
        CHECK(guard.admit(extraBase+5,7,0));
        CHECK(!guard.admit(extraBase+6,8,50));
        for(DWORD t=1000;t<60000;t+=500)
            CHECK(!guard.admit(extraBase+4+int((t/500)%4),t,t));
        CHECK(guard.admit(extraBase+7,200,66000));
    }
    if(argc>1 && !strcmp(argv[1],"--mcm")){
        wchar_t path[MAX_PATH]{};
        CHECK(GetFullPathNameW(L"..\\assets\\Config\\MojaveSense.ini",MAX_PATH,path,nullptr)>0);
        Settings opts;opts.autoExtra=0;opts.hdLevel=0;opts.melee=0;opts.left=0;opts.right=0;
        opts.swim=0;opts.hits=0;opts.recoil=0;opts.kick=0;opts.field=0;opts.sound=0;
        opts.menu(path);
        CHECK(opts.autoExtra==2 && opts.right==3 && opts.left==2 && opts.melee==1 && opts.kick==6);
        CHECK(opts.heart==45 && opts.landing==60 && opts.geiger==35);
        CHECK(opts.hdLevel==78 && opts.swim==70 && opts.hits==85 && opts.recoil==100 && opts.field==86 && opts.sound==80);
    }
    CHECK(scripted(54)&&scripted(437)&&scripted(1278));
    CHECK(cueFor("npc_mrhouse_wakeup.wav",0,0)==demos[11]);
    CHECK(cueFor("npc_mrhouse_electro.wav",0,0)==demos[12]);
    CHECK(cueFor("npc_mrhouse_unplugged.wav",0,0)==demos[13]);
    CHECK(cueFor("fx\\mojavesense\\fort.wav",0,0)==-1);
    CHECK(cueFor("npc_mrhouse_consciouslp.wav",0,0)==-1);
    {
        StoryEdge edge{};Scene c{};
        edge.observe(0,1,0,200);edge.apply(c,fortDemo,5,500,78);CHECK(c.count==0);
        edge.observe(1,1,0,600);edge.observe(0,1,0,700);
        edge.apply(c,fortDemo,5,780,78);CHECK(!c.count);
        edge.apply(c,fortDemo,5,820,78);CHECK(c.count==1 && c.sources[0].id==fortDemo);
        c={};edge.observe(0,1,0,6000);edge.apply(c,fortDemo,5,6100,78);CHECK(!c.count);
        edge.observe(1,1,0,6400);edge.observe(0,1,0,6600);
        c.add({1,437,100,0});edge.apply(c,437,5,6800,78);CHECK(c.count==1&&!edge.active);
        c={};edge.apply(c,437,5,6900,78);CHECK(!c.count);
        StoryLimit guard{};CHECK(guard.admit(demos[11],3,1100));
        CHECK(!guard.admit(demos[11],4,1210));CHECK(guard.admit(demos[11],3,1300));
        for(unsigned t=1400;t<=10800;t+=100)guard.admit(demos[11],3,t);
        CHECK(!guard.admit(demos[11],3,10900));CHECK(guard.admit(demos[11],4,13400));
    }
    checkMods();
    Input i;
    Byte usb[64]={1,0,255,128,127,45,177,7,0x21,0x91,2};
    CHECK(decode(usb,64,false,i));
    CHECK(i.pad.sThumbLX==-32768 && i.pad.sThumbLY==-32768 && !i.pad.sThumbRX && !i.pad.sThumbRY);
    CHECK(i.pad.bLeftTrigger==45 && i.pad.bRightTrigger==177);
    CHECK(i.pad.wButtons==(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_RIGHT|
         XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_THUMB|XINPUT_GAMEPAD_BACK));
    CHECK(i.touch);
    Byte bt[78]={0x31,0x12};memcpy(bt+2,usb+1,63);
    Input b;
    CHECK(decode(bt,78,true,b));
    CHECK(!memcmp(&b.pad,&i.pad,sizeof(i.pad)));
    Byte basic[10]={1,0,255,128,127,0x21,0x91,2,45,177};
    CHECK(decode(basic,10,true,b));
    CHECK(!memcmp(&b.pad,&i.pad,sizeof(i.pad)));
    CHECK(!decode(usb,10,false,i));
    CHECK(!decode(bt,11,true,i));
    CHECK(!decode(nullptr,0,true,i));
    for(int k=0;k<256;k++) {
        CHECK(axis(k)==axis(255-k,true));
        if(k)CHECK(axis(k)>=axis(k-1));
    }
    const WORD hats[]={1,9,8,10,2,6,4,5,0};
    for(int k=0;k<9;k++){
        usb[8]=Byte(k);usb[9]=usb[10]=0;
        CHECK(decode(usb,64,false,i) && i.pad.wButtons==hats[k]);
    }
    const WORD buttons[]={0x4000,0x1000,0x2000,0x8000,0x100,0x200,0x20,0x10,0x40,0x80};
    for(int k=0;k<10;k++){
        usb[8]=8;usb[9]=0;
        if(k<4)usb[8]|=Byte(16<<k);
        else usb[9]=Byte(1<<(k<6?k-4:k-2));
        CHECK(decode(usb,64,false,i) && i.pad.wButtons==buttons[k]);
    }
    Settings c;
    {
        Settings old=c;old.autoExtra=0;
        for(int p0=Relaxed;p0<=LastProfile;++p0) {
            bool stronger=p0==Auto||p0==SMG||p0==Minigun||p0==LaserAuto||p0==LightMG;
            auto a=effects(c,p0,20,0,0),b0=effects(old,p0,20,0,0);
            CHECK(stronger||a==b0);
            CHECK(!memcmp(a.l.v,b0.l.v,11));
            if(stronger){
                CHECK(effects(old,p0,165,0,0,{1,zones(0,7)})==effects(c,p0,165,0,0,{1,zones(0,7)}));
            }
        }
        Settings disabled=c;disabled.right=0;
        CHECK(effects(disabled,Auto,200,0,0,{1,zones(0,7)}).r.v[0]==effects(disabled,Relaxed,0,0,0).r.v[0]);
    }
    Byte out[78]{};
    auto p=effects(c,Sidearm,0,65535,0);
    CHECK(packet(out,48,false,0,p)==48);
    CHECK(out[0]==2 && out[1]==15 && out[2]==0 && out[3]==0 && out[4]==190);
    CHECK(out[11]==0x25 && out[12]==0x24 && out[13]==0 && out[14]==2);
    CHECK(out[22]==0x21 && out[23]==0xf8 && out[24]==3);
    CHECK(packet(out,78,true,21,p)==78);
    CHECK(out[0]==0x31 && out[1]==0x50 && out[2]==0x10 && out[13]==0x25 && out[24]==0x21);
    CHECK(crc32((const Byte*)"23456789",8,'1')==0xcbf43926);
    uint32_t crc=0;memcpy(&crc,out+74,4);
    CHECK(crc==crc32(out,74));
    printf("BT CRC %08X\n",crc);
    CHECK(!packet(out,47,false,0,p) && !packet(out,77,true,0,p));
    Byte wide[547];memset(wide,0xcc,sizeof(wide));
    CHECK(packet(wide,547,true,21,p)==547&&!memcmp(wide,out,78)&&!wide[78]&&!wide[546]);
    CHECK(effects(c,Auto,120,40000,0).r.v[0]==0x25);
    {
        // A push over the whole travel, then no force at all until the next round.
        auto push=effects(c,Auto,120,0,0,{1,zones(0,8)}),rest=effects(c,Auto,120,0,0,{1,Effect{}});
        CHECK(push.r.v[0]==0x21&&push.r.v[1]==0xff&&push.r.v[2]==3&&push.r.v[3]==0xff);
        CHECK(!memcmp(rest.r.v,Effect{}.v,11));
        CHECK(effects(c,Flamer,120,0,0,{1,zones(0,4,22)}).r.v[0]==0x26);
        CHECK(effects(c,Auto,20,0,0,{1,zones(0,8)}).r.v[0]==0x25);
        CHECK(!memcmp(effects(c,Rifle,0,0,0,{},true).r.v,Effect{}.v,11));
        CHECK(effects(c,Rifle,0,0,0,{},true).l.v[0]==0x21);
    }
    CHECK(effects(c,Auto,120,0,0).r.v[0]==0x25);
    CHECK(effects(c,Heavy,0,0,0).r.v[3]>=4);
    CHECK(effects(c,Melee,0,0,0).r.v[0]==0x21);
    CHECK(effects(c,Relaxed,0,0,0)==Response{});
    bool pressed=false;
    CHECK(synced(120,Sidearm,c,pressed)==0);
    CHECK(synced(128,Sidearm,c,pressed)==128);
    CHECK(synced(119,Sidearm,c,pressed)==119);
    CHECK(synced(99,Sidearm,c,pressed)==0);
    CHECK(synced(90,Relaxed,c,pressed)==90);
    // The kick may push the finger far back. The burst goes on until the trigger is let go.
    pressed=false;CHECK(synced(60,Auto,c,pressed,true)==0);
    CHECK(synced(200,Auto,c,pressed,true)==200&&synced(60,Auto,c,pressed,true)==102&&synced(30,Auto,c,pressed,true)==0);
    c.right=0;c.left=0;c.rumble=0;
    CHECK(effects(c,Heavy,240,65535,65535)==Response{});
    CHECK(synced(120,Auto,c,pressed)==120);
    c.enhanced=1;c.rumble=100;
    CHECK(packet(out,64,false,0,effects(c,Heavy,240,65535,65535))==64);
    CHECK(out[1]==14 && out[3]==255 && out[4]==255 && out[39]==4);
    API api{};Info info{};
    api.version=0x06040090;api.runtime=0x040020d0;
    CHECK(NVSEPlugin_Query(&api,&info));
    api.editor=1;CHECK(!NVSEPlugin_Query(&api,&info));
    api.editor=0;api.runtime=0;CHECK(!NVSEPlugin_Query(&api,&info));
    ScriptAPI mock{};mock.call=fakeCall;mock.compile=fakeCompile;
    strike=fakeStrike;scripts=&mock;send=fakeSend;stop=fakeStop;arm=fakeArm;move=fakeMove;
    audio=false;emit=fakeEmit;
    dispatch(Deferred);CHECK(received==Relaxed);
    dispatch(Loop);CHECK(scriptState==101 && received==Relaxed);
    form[4]=0x28;
    auto equip=[](unsigned id){memcpy(form+12,&id,4);lastForm=ticks()-200;};
    equip(0xe3778);dispatch(Postload);weaponCode=64+1+12*32;dispatch(Loop);CHECK(received==Sidearm);
    weaponCode-=32;dispatch(Loop);CHECK(tally[Shot]==1);
    observedHP=155;dispatch(Loop);CHECK(tally[Hit]==1);
    weaponCode=64+11+11*32;dispatch(Loop);CHECK(tally[Reload]==1);
    weaponCode=64+11+0*32;dispatch(Loop);CHECK(tally[Shot]==1);
    equip(0x8ed0a);dispatch(Loop);CHECK(received==Shotgun);
    equip(0x8f216);dispatch(Loop);CHECK(received==Revolver);
    equip(0x8f21c);dispatch(Loop);CHECK(received==Sniper);
    equip(0x433f);dispatch(Loop);CHECK(received==Minigun);
    equip(0x15837b);dispatch(Loop);CHECK(received==Gauss);
    equip(0x4336);dispatch(Loop);CHECK(received==Laser);
    equip(0x4322);dispatch(Loop);CHECK(received==Alien);
    equip(0x8f217);dispatch(Loop);CHECK(received==SMG);
    equip(0x7ea25);dispatch(Loop);CHECK(received==Launcher);
    weaponCode=0;dispatch(Loop);CHECK(received==Relaxed);
    dispatch(Preload);CHECK(received==Relaxed);
    dispatch(NewGame);weaponCode=1;dispatch(Loop);CHECK(intro && muted && received==Relaxed);
    weaponCode=64+1+10*32;lockedControls=1;dispatch(Loop);CHECK(intro && muted);
    lockedControls=0;equip(0xe9c3b);dispatch(Loop);CHECK(received==Rifle);
    dispatch(MainMenu);dispatch(Loop);CHECK(received==Relaxed);
    dispatch(Exit);CHECK(closed);
    CHECK(soundType("sound\\fx\\wpn\\rep\\fire_2d\\wpn_rep_fire_2d_01.wav",0,0)==Shot);
    CHECK(soundType("sound\\fx\\wpn\\reload.wav",0,0)==Reload);
    CHECK(soundType("sound\\fx\\fx\\explosion\\mininuke.wav",0,0)==Blast);
    CHECK(soundType("sound/fx/weather/thunder.wav",0,0)==Thunder);
    CHECK(soundType("sound/fx/impacts/bullet.wav",0,0)==Impact);
    CHECK(soundType("sound/fx/ricochet.wav",0,0)==Ricochet);
    for(const char* x:{"Radio","Music","Voice","Dialogue","UI","Footsteps"}) {
        char file[128];sprintf_s(file,"sound/%s/explosion.wav",x);
        CHECK(soundType(file,0,0)==-1);
    }
    for(unsigned flags:{4,8,0x800,0x100000})CHECK(soundType("explosion.wav",flags,0)==-1);
    CHECK(soundType("explosion.wav",0,0x400)==-1);
    CHECK(soundType("explosion.wav",0,0x10)==-1);
    Playing live{};live.volume=.7f;live.key=27;strcpy_s(live.path,"sound/fx/explosion.wav");
    Node entry{nullptr,27,&live};Node* bucket=&entry;AudioView view{};
    view.levels[0]=1;view.levels[3]=.8f;view.running={nullptr,1,&bucket,1};
    SoundBatch batch;CHECK(collect(&view,&batch)&&batch.used==1&&batch.items[0].kind==Blast&&batch.items[0].level==42);
    Tracker tm;CHECK(!tm.seen(0)&&tm.seen(0)&&!tm.seen(5)&&tm.seen(5));
    Mixer mixer;Settings dyn;
    CHECK(mixer.push(Shot,100,Shotgun,1000));CHECK(!mixer.push(Shot,75,Shotgun,1020));
    WORD lo=0,hi=0;mixer.mix(dyn,1030,lo,hi);CHECK(lo==65535&&hi==65535);
    CHECK(mixer.recoil(dyn,1030,Shotgun).phase&&!mixer.recoil(dyn,1030,Rifle).phase);
    lo=hi=0;mixer.mix(dyn,1600,lo,hi);CHECK(!lo&&!hi&&!mixer.recoil(dyn,1600,Shotgun).phase);
    for(int k=1;k<=LastProfile;k++){
        CHECK(shape(k).ms>0);
        Mixer one;one.push(Shot,100,k,5000);
        auto first=one.recoil(dyn,5020,k);
        CHECK((first.phase!=0)==(ranged(k)||k==Flamer||k==Cryo));
        CHECK(!first.phase||first.effect.v[0]!=5);
        CHECK(!one.recoil(dyn,6200,k).phase);
        // Every step moves the lever: a push of 40 ms or more, and time to fall back between two.
        const Feel f=feelOf(k,WeaponTag{},dyn);CHECK(f.length()<760&&f.point>=0&&f.point<=8);
        for(int n=0;n<f.steps;n++){
            const bool now=f.kick[n].effect.v[0]==0x21;if(now)CHECK(f.kick[n].ms>=38&&f.kick[n].ms<=165);
            if(now&&n)CHECK(f.kick[n-1].effect.v[0]==5&&f.kick[n-1].ms>=40);
        }
        CHECK(effects(dyn,k,0,0,0).r.v[0]!=5);
    }
    for(const auto& rule:rules)CHECK(rule.file<sizeof(masters)/sizeof(*masters) && rule.mode<=LastProfile && rule.mode>=0);
    {
        auto images=glyphs::bundle();images.resize(22);
        std::string fixture="# menu\r\nsolid.dds\t\tInterfaceShared0.dds, 0, 2D, 0.801025, 0.816650, 0.000000, 0.007324, 0.007324\r\n";
        std::string reference=fixture;
        for(auto& f:images){
            std::wstring name=f.path.substr(f.path.find_last_of(L'\\')+1);
            for(auto ch:name)fixture+=char(ch);
            fixture+="\t\tInterfaceShared0.dds, 0, 2D, 0.000488, 0.000488, 0.000000, 0.061523, 0.061523\r\n";
        }
        bool refused=false;
        try{glyphs::mapButtons(atlas::Bytes(reference.begin(),reference.end()),images);}
        catch(...){refused=true;}
        CHECK(refused && images.size()==22);
        glyphs::mapButtons(atlas::Bytes(fixture.begin(),fixture.end()),images);
        CHECK(images.size()==24);
        glyphs::addDecals(images);
        CHECK(images.size()==glyphs::fileCount);
        for(size_t j=24;j<30;j++){
            auto& tex=images[j].bytes;
            CHECK(tex.size()==5616 && atlas::at(tex,84)==0x33545844 && atlas::at(tex,28)==7);
            CHECK(tex!=images[j^1].bytes);
        }
        auto& table=images[23].bytes;
        std::string mapped(table.begin(),table.end());
        CHECK(mapped.compare(0,reference.size(),reference)==0);
        CHECK(images[23].path==L"Data\\textures\\interface\\InterfaceShared.tai");
        CHECK(images[22].path==L"Data\\textures\\interface\\MojaveSense0.dds");
        auto& sheet=images[22].bytes;
        CHECK(sheet.size()==131200 && atlas::at(sheet,84)==0x35545844);
        CHECK(atlas::at(sheet,16)==512 && atlas::at(sheet,12)==256);
        size_t pos=0;
        for(size_t k=0;k<22;k++){
            pos=mapped.find("MojaveSense0.dds, 1, 2D,",pos);
            CHECK(pos!=std::string::npos);++pos;
            int white=0;
            for(int y=0;y<64;y++)for(int x=0;x<64;x++){
                size_t block=128+(((k/8)*16+y/4)*128+(k%8)*16+x/4)*16;
                uint64_t bits=0;memcpy(&bits,sheet.data()+block+2,6);
                unsigned code=(bits>>(((y%4)*4+x%4)*3))&7;
                int level=code==0?7:code==1?0:8-code;
                int alpha=images[k].bytes[128+(y*64+x)*4+3];
                if(level!=(alpha*7+127)/255){CHECK(false);}
                if(level>=5)white++;
            }
            CHECK(white>90 && white<1400);
        }
        CHECK(mapped.find("MojaveSense0.dds",pos)==std::string::npos);
    }
    {
        Settings opts;
        CHECK(opts.left==2&&opts.right==3&&opts.melee==1&&opts.kick==6);
        for(int p2:{int(Melee),int(HeavyMelee),int(Saw)}){
            auto r=effects(opts,p2,255,65535,65535,Mixer{}.recoil(opts,10,p2));
            CHECK(r.l.v[0]==5 && r.r.v[0]==0x21 && r.r.v[3]==0 && r.r.v[4]==0 && r.r.v[5]==0 && r.r.v[6]==0);
        }
        auto report=effects(opts,Rifle,200,65535,65535,{1,zones(0,7)});report.pcm=true;
        CHECK(packet(out,48,false,0,report)==48&&out[1]==12&&out[3]==0&&out[4]==0&&out[11]==0x21);
        float block[480*4]{};
        for(int sound=0;sound<LastProfile+7;sound++){
            WaveBus bus;
            HapticFrame frame{};frame.enabled=true;frame.updated=2000;
            int k=sound<LastProfile?Shot:sound-LastProfile+1;
            int gun=k==Shot?sound+1:Relaxed;
            frame.mixer.push(k,100,gun,2000);
            float peak=0;bool valid=true;double spread=0;
            for(int t=0;t<66;t++){
                frame.updated=2000+t*10;
                bus.render(block,480,frame,opts,frame.updated);
                for(int j=0;j<480;j++){
                    float a=block[4*j+2],z=block[4*j+3];
                    if(block[4*j]!=0||block[4*j+1]!=0||!std::isfinite(a+z))valid=false;
                    peak=fmaxf(peak,fmaxf(fabsf(a),fabsf(z)));spread+=fabsf(a-z);
                }
            }
            CHECK(valid && peak>.06f && peak<=.92f);
            CHECK(!bus.render(block,480,frame,opts,frame.updated));
            if(gun==Shotgun||gun==Laser||k==Ricochet)CHECK(spread>4);
            frame.updated=3000;frame.mixer.push(k,100,gun,3000);
            CHECK(bus.render(block,480,frame,opts,3000));
            frame.enabled=false;CHECK(!bus.render(block,480,frame,opts,3001));
            frame.enabled=true;CHECK(!bus.render(block,480,frame,opts,3300));
        }
    }
    {
        int families[swimFamily+1]{};int total=0;
        CHECK(cueGain(diveFamily)==.71f && cueGain(swimFamily)==.64f);
        for(const auto& cue:cues){
            CHECK(basicTicks(total)>0&&basicTicks(total)<=gateTicks(total));
            CHECK(cue.family>0 && cue.family<=swimFamily && cueGain(cue.family)>0);
            ++families[cue.family];++total;
            Byte point[4]{};basicPoint(total-1,0,point);
            if(int d=gearDelay(total-1)){
                CHECK(!point[0]&&!point[1]&&!point[2]);
                basicPoint(total-1,d+13,point);
            }
            CHECK(point[0]||point[1]||point[2]);
        }
        int groups=0;for(int f=1;f<=swimFamily;f++)if(families[f])++groups;CHECK(groups>=20);
        printf("Rules and fallback synthesis for %d events, %d groups\n",total,groups);
        for(const char* x:{"fst","fol","sprint","emsprint","swim","wading","splash","footstep","treadsurface","voice","radio","music","dialog","ui"}){
            char file[128];sprintf_s(file,"sound/fx/%s/explosion.wav",x);
            CHECK(soundType(file,0,0)<0&&cueFor(file,0,0)<0);
        }
        CHECK(cueFor("Data/Sound/FX/OBJ/VERTIBIRD/BLADES/obj_vertibird_blades_a_lp.wav",0,0)==demos[0]);
        CHECK(cueFor("obj_vertibird_blades_a_lp.wav",0,0)==demos[0]);
        CHECK(cueFor("obj_vertibird_blades_a_lp.wav",4,0)<0);
        CHECK(cueFor("obj_vertibird_blades_a_lp.wav",8,0)<0);
        for(const auto* name:{"data/sound/fx/obj/obj_generator_stage04_lp.wav",
                "sound/fx/npc/bighorner/impact/npc_bighorner_impact_01.wav",
                "npc_bighorner_impact_02.wav","fx/npc/bighorner/jumpland/npc_bighorner_attack_01.wav",
                "fx/npc/bighorner/atk_right/npc_bighorner_atkright_01.wav","npc_bighorner_foot_01.wav",
                "fx/fst/earth/walk/walk.wav","npc_securitron_movement_lp.wav",
                "fx/emt/ventshaft/sfx_ventshaftmetal_os_01.wav","fx/obj/obj_elevator_idle_lp.wav",
                "fx/amb/amb_greenhouse_compressor.wav","fx/obj/obj_reactor_rumble_loop.wav"}){
            CHECK(cueFor(name,0,0)<0 && soundType(name,0,0)<0);
        }
        {
            RepeatGuard guard;
            for(int f:{13,15,18,20,21}){
                bool ok=true;
                for(DWORD t=0;t<60000;t+=20){
                    if(guard.admit(f,t,80)!=(t<2400))ok=false;
                    if(!guard.admit(10,t,80)||!guard.admit(storyFamily,t,40))ok=false;
                }
                CHECK(ok);CHECK(!guard.admit(f,61000,8));CHECK(guard.admit(f,62000,50));
            }
        }
        Playing shot{};shot.volume=.8f;shot.key=56;
        strcpy_s(shot.path,"sound/fx/wpn/plasmadefender/fire_3d_dist/wpn_plasmadefender_fire_3d_dist_02.wav");
        Node second{nullptr,56,&shot};entry.next=&second;view.running.count=2;
        for(const char* path:{"sound/fx/fst/human/run.wav","sound/fx/npc/human/swim/swim/npc_human_swim_01.wav"}){
            strcpy_s(live.path,path);batch={};CHECK(collect(&view,&batch)&&batch.used<=1);
            CHECK(!batch.used||batch.items[0].kind<0);
            Scene filtered{};selectScene(batch,true,false,7000,filtered);
            CHECK(filtered.count==0);
            CHECK(!batch.used||batch.items[0].key!=56);
        }
        Settings opts;float block[480*4]{};
        {
            // Water sounds can come from anybody. Only the player's own motion makes a stroke.
            SoundBatch water{};water.used=1;water.items[0]={901,-1,96,demos[9],1};
            Scene mix{};selectScene(water,true,false,400,mix);CHECK(!mix.count);
            Mover body;double at[3]{-190000,40,90};DWORD t=1000;
            auto go=[&](bool wet,double x,double z,int steps,int dt=16){
                for(int k=0;k<steps;k++){t+=dt;at[0]+=x*dt*.001;at[2]+=z*dt*.001;body.update(t,wet,at);}
            };
            go(false,150,0,40);CHECK(!body.out.wet&&fabsf(body.out.speed-150)<8&&!body.out.landing);
            go(true,150,0,60);CHECK(body.out.wet&&fabsf(body.out.speed-150)<8&&!body.out.splash);
            at[0]+=9000;go(true,0,0,1);CHECK(body.out.speed==0);
            go(true,0,0,40);CHECK(body.out.wet&&body.out.speed==0);
            go(false,0,-330,8);go(false,100,0,8);CHECK(!body.out.landing);
            go(false,0,-900,16);go(false,100,0,8);CHECK(body.out.landing==1&&body.out.impact>.3f&&body.out.impact<=1);
            go(false,0,-900,16);go(true,60,-20,8);CHECK(body.out.landing==1&&body.out.splash==1);
            body.vital(1000,true,.2,true,10);body.vital(1200,true,.2,true,11);
            CHECK(body.out.rads>0&&body.out.health<.25f);
            for(int k=0;k<20;k++)body.vital(1400+k*200,true,1,true,11);
            CHECK(body.out.rads==0);
            // Both palms push the water at the same time, clearly above the 0.02 of the first builds.
            auto play=[&](Motion m,const Settings& cfg,int ms,float& peak,double (&e)[2]){
                WaveBus bus;HapticFrame f{};f.enabled=true;f.mixer.body=m;peak=0;e[0]=e[1]=0;double together=0;
                for(int k=0;k<ms;k+=10){
                    f.updated=9000+k;f.mixer.body.updated=9000+k;
                    if(k==20){f.mixer.body.landing=m.landing?1:0;f.mixer.body.splash=m.splash?1:0;}
                    else if(k<20)f.mixer.body.landing=f.mixer.body.splash=0;
                    bus.render(block,480,f,cfg,f.updated);
                    for(int j=0;j<480;j++){
                        const float l=block[4*j+2],r=block[4*j+3];
                        if(!std::isfinite(l)||!std::isfinite(r)||block[4*j]!=0||block[4*j+1]!=0)CHECK(false);
                        e[0]+=l*l;e[1]+=r*r;together+=l*r;peak=fmaxf(peak,fmaxf(fabsf(l),fabsf(r)));
                    }
                }
                e[0]=sqrt(e[0]/(ms*48));e[1]=sqrt(e[1]/(ms*48));return together/(ms*48);
            };
            float peak=0;double e[2]{};Motion m{};m.wet=1;m.speed=150;
            const double both=play(m,opts,8000,peak,e);
            printf("Swimming: peak %.2f, L %.3f, R %.3f, hands together %.2f\n",peak,e[0],e[1],both/(e[0]*e[1]));
            CHECK(peak>.35f&&peak<=.92f&&e[0]>.1&&e[1]>.1&&fabs(e[0]/e[1]-1)<.25&&both/(e[0]*e[1])>.6);
            const double moving=e[0];m.speed=0;play(m,opts,8000,peak,e);CHECK(e[0]>.01&&e[0]<moving*.5);
            Settings off;off.swim=0;play(m,off,2000,peak,e);CHECK(peak==0);
            m={};play(m,opts,2000,peak,e);CHECK(peak<.0001f);
            m.landing=1;m.impact=.7f;play(m,opts,600,peak,e);CHECK(peak>.25f);
            off=Settings{};off.landing=0;play(m,off,600,peak,e);CHECK(peak<.0001f);
            m={};m.health=.12f;play(m,opts,6000,peak,e);CHECK(peak>.1f&&e[0]<.12);
            m.health=.6f;play(m,opts,2000,peak,e);CHECK(peak<.0001f);
            m={};m.rads=4;play(m,opts,6000,peak,e);CHECK(peak>.05f&&e[0]<.05);
            off=Settings{};off.geiger=0;play(m,off,3000,peak,e);CHECK(peak<.0001f);
            WORD lo2=0,hi2=0;m={};m.wet=1;m.speed=150;m.updated=9000;int strong=0;
            for(DWORD k=9000;k<9250;k+=5){lo2=hi2=0;bodyRumble(m,opts,k,lo2,hi2);if(lo2>20000)++strong;}
            (void)strong;lo2=hi2=0;bodyRumble(m,opts,9800,lo2,hi2);CHECK(!lo2&&!hi2);
        }
        {
            // The lever needs time to travel and time to fall back. Check every rate of fire.
            Settings cfg;
            for(int rate:{4,6,8,10,12,15,20,30}){
                Mixer gun;const int gap=1000/rate;int pushes=0,longest=0,run=0,rests=0;bool before=false;
                for(int t=0;t<3000;t++){
                    if(t%gap==0)gun.push(Shot,100,Auto,20000+t);
                    if(t<1000)continue;
                    const auto k=gun.recoil(cfg,20000+t,Auto);
                    CHECK(k.phase||rate<6);
                    const bool now=k.effect.v[0]==0x21;
                    if(now){if(!before)++pushes;++run;if(run>longest)longest=run;}else{run=0;++rests;}
                    before=now;
                }
                CHECK(longest>=50&&longest<=82&&rests>=700&&pushes>=7&&pushes<=24);
            }
        }
        {
            // No two guns share a trigger. Damage, weight, magazine, rate and type of a few known ones.
            struct Gun{int mode;WeaponTag t;};auto gun=[](int mode,unsigned id,float d,float w,int clip,float rate,int type){
                WeaponTag t;t.form=id;t.damage=d;t.weight=w;t.clip=clip;t.rate=rate;t.type=type;return Gun{mode,t};};
            const Gun guns[]={gun(Sidearm,1,9,3,16,3.5f,3),gun(Sidearm,2,16,1.5f,13,3.1f,3),gun(Sidearm,3,22,3,12,2.75f,3),gun(Sidearm,4,40,3.5f,7,2.75f,3),
                gun(Revolver,5,26,2,6,1.75f,3),gun(Revolver,6,36,3.5f,6,1.9f,3),gun(Revolver,7,58,4,5,1.5f,3),gun(Revolver,8,62,4,5,1.7f,3),
                gun(Rifle,9,18,5.5f,5,1.2f,5),gun(Rifle,10,18,8.5f,20,4.2f,6),gun(Rifle,11,52,6,5,.95f,5),gun(Rifle,12,24,6,20,5.7f,6),
                gun(Lever,13,32,5,7,1.7f,5),gun(Lever,14,48,5.5f,8,1.5f,5),gun(Lever,15,75,5,6,1.2f,5),
                gun(Shotgun,16,50,7,1,2.6f,5),gun(Shotgun,17,45,3,2,3.2f,5),gun(Shotgun,18,100,4,2,2.3f,3),gun(Shotgun,19,70,7.5f,5,1.7f,5),gun(Shotgun,20,67,5,12,4,6),
                gun(Sniper,21,45,8,5,1.9f,6),gun(Sniper,22,110,20,8,.45f,5),gun(Auto,23,13,6,24,12,6),gun(Auto,24,19,7,24,8,6),
                gun(SMG,25,14,4,30,11,3),gun(SMG,26,19,5,30,9,3),gun(SMG,27,36,5,21,9,6),gun(SMG,28,10,8,180,11,6),gun(LightMG,29,21,15,90,12,6),
                gun(Minigun,30,12,25,240,20,8),gun(LaserAuto,31,10,18,240,30,8),gun(LaserAuto,32,15,4,60,9,6),gun(Laser,33,12,3,30,3.75f,4),gun(Laser,34,22,8,24,3,7),
                gun(Plasma,35,33,3,32,1.75f,4),gun(Plasma,36,47,8,24,1.4f,6),gun(Gauss,37,120,7,5,3,6),gun(Gauss,38,80,8,20,1.3f,9),
                gun(Flamer,39,16,15,60,8,8),gun(Flamer,40,1,12,30,2,8),gun(Launcher,41,125,20,1,1.6f,9),gun(Launcher,42,400,30,1,1.6f,9),
                gun(Launcher,43,2,12,4,.56f,5),gun(Launcher,44,2,6,1,2.1f,5),gun(Launcher,45,5,15,30,3,8),gun(Heavy,46,65,20,10,3,8),
                gun(Railway,47,30,9,8,2,6),gun(Alien,48,75,2,10,1.75f,4),gun(Cryo,49,15,12,50,8,8),gun(Dart,50,6,3,1,1,3)};
            for(int right:{3,6})for(int kickForce:{6,7}){
                Settings cfg;cfg.right=right;cfg.kick=kickForce;if(right==6)cfg.autoExtra=4;
                // What the finger gets during half a second of firing at the gun's own rate.
                auto trace=[&](const Gun& g){
                    std::vector<int> v;auto keep=[&](const Effect& e){int h=0;for(Byte b:e.v)h=h*31+b;v.push_back(h);};
                    keep(feelOf(g.mode,g.t,cfg).rest);Mixer m;m.tag=g.t;const int every=int(1000/g.t.rate);
                    for(int ms=0;ms<700;ms+=4){if(ms%every<4)m.push(Shot,100,g.mode,40000+ms);keep(m.recoil(cfg,40000+ms,g.mode).effect);}
                    return v;
                };
                for(size_t one=0;one<sizeof(guns)/sizeof(*guns);one++)for(size_t two=0;two<one;two++){
                    const auto here=trace(guns[one]),there=trace(guns[two]);int apart=here[0]!=there[0]?20:0;
                    for(size_t k=1;k<here.size();k++)apart+=here[k]!=there[k];
                    if(apart<3)printf("guns %zu and %zu feel the same\n",one+1,two+1);
                    CHECK(apart>=3);
                }
            }
            // The .44 is the reference the rest is built around.
            Settings cfg;cfg.right=6;cfg.kick=7;const Feel f=feelOf(Revolver,guns[5].t,cfg);
            CHECK(f.point==6&&f.kick[0].effect.v[0]==0x21&&f.kick[0].effect.v[6]==0x3f&&abs(f.kick[0].ms-86)<=6&&f.steps==2);
            CHECK(!memcmp(f.rest.v,wall(3,6,8).v,11));
            Settings none;none.right=0;for(const auto& g:guns)CHECK(feelOf(g.mode,g.t,none).rest.v[0]==5);
        }
        {
            // Rounds of a burst stay apart, and each weapon has its own recoil.
            auto burst=[&](WeaponTag tag,int mode,int gap,int count,std::vector<float>& out){
                WaveBus bus;HapticFrame f{};f.enabled=true;f.mixer.tag=tag;out.clear();
                for(int k=0;k<gap*count;k+=10){
                    f.updated=30000+k;if(k%gap==0)f.mixer.push(Shot,100,mode,f.updated);
                    bus.render(block,480,f,opts,f.updated);
                    double sum=0;for(int j=0;j<480;j++){sum+=block[4*j+2]*block[4*j+2];CHECK(fabsf(block[4*j+2])<=.92f);}
                    out.push_back(float(sqrt(sum/480)));
                }
            };
            WeaponTag light{0x11,0,0,14,3,0},heavy{0x22,0,0,60,14,0};std::vector<float> a,weighty;
            burst(light,Auto,100,12,a);
            float top=0,bottom=1;for(size_t k=60;k<a.size();k++){top=fmaxf(top,a[k]);bottom=fminf(bottom,a[k]);}
            printf("Automatic fire: %.2f on the beat, %.2f between rounds\n",top,bottom);
            CHECK(top>.25f&&bottom<top*.3f);
            burst(light,Rifle,600,2,a);burst(heavy,Rifle,600,2,weighty);
            double ea=0,eb=0,diff=0,rounds=0;
            for(int k=0;k<60;k++){ea+=a[k];eb+=weighty[k];diff+=fabsf(a[k]-weighty[k]);rounds+=fabsf(a[k]-a[k+60]);}
            CHECK(eb>ea*1.15&&diff>ea*.15&&rounds>ea*.01);
        }
        unsigned hashes[sizeof(demos)/sizeof(*demos)]{};int used=0;
        for(int id:demos){
            WaveBus bus;HapticFrame frame{};frame.enabled=true;
            frame.mixer.scene.add({73,id,100,0});
            float peak=0;double spread=0;bool valid=true;unsigned h=2166136261u;
            for(unsigned t=0;t<playTicks(id);t++){
                frame.updated=frame.mixer.refreshed=3000+t*10;
                bus.render(block,480,frame,opts,frame.updated);
                for(int j=0;j<480;j++){
                    float a=block[4*j+2],z=block[4*j+3];
                    if(block[4*j]!=0||block[4*j+1]!=0||!std::isfinite(a+z))valid=false;
                    peak=fmaxf(peak,fmaxf(fabsf(a),fabsf(z)));spread+=fabsf(a-z);
                    h=(h^unsigned(int(a*30000)+33000))*16777619u;
                }
            }
            CHECK(valid && peak>.005f && peak<=.92f && spread>1);
            for(int j=0;j<used;j++)CHECK(hashes[j]!=h);
            hashes[used++]=h;
            for(int j=0;j<8;j++)bus.render(block,480,frame,opts,frame.updated); // the output filter rings out
            CHECK(!bus.render(block,480,frame,opts,frame.updated));
            frame.mixer.scene={};bus.render(block,480,frame,opts,frame.updated);
            CHECK(bus.world.players[0].id==-1);
        }
        HapticFrame frame{};frame.enabled=true;
        // Rotor starts are now single actions. Use an actual repeating weapon for the wrap test.
        CHECK(oneShot::boundedLoop(demos[0]));
        CHECK(cueFor("obj_vertibird_blades_a_lp.wav",0x1132,0x20000)==demos[0]);
        CHECK(!oneShot::live(cueFor("wpn_teleporter_lp.wav",0,0),0));
        CHECK(!oneShot::live(cueFor("obj_medarm_saw.wav",0,0),0));
        int repeatID=cueFor("fx/wpn/minigun/wpn_minigun_spin_lpm.wav",0,0);
        CHECK(repeatID>=0&&!oneShot::managed(repeatID));
        WaveBus bus;frame.mixer.scene.add({11,repeatID,95,1});
        for(unsigned t=0;t<playTicks(repeatID)+5u;t++){
            frame.updated=frame.mixer.refreshed=1000+t*10;
            bus.render(block,480,frame,opts,frame.updated);
        }
        CHECK(bus.world.players[0].frame==5*480);
        bool stuck=false;
        for(unsigned t=playTicks(repeatID)+5u;t<6000;t++){
            frame.updated=frame.mixer.refreshed=1000+t*10;
            bool vib=bus.render(block,480,frame,opts,frame.updated);
            if(t>=1000 && vib)stuck=true;
        }
        CHECK(!stuck);
        printf("60 s loop and 60 s repeated incidental sounds: silent after limits.\n");
        frame.updated+=200;
        for(int j=0;j<5;j++)bus.render(block,480,frame,opts,frame.updated);
        CHECK(bus.world.players[0].id==-1);
        frame.mixer.refreshed=frame.updated;opts.field=0;
        CHECK(!bus.render(block,480,frame,opts,frame.updated));
    }
    if(argc>1 && !strcmp(argv[1],"--catalog")){
        FILE* file=nullptr;CHECK(fopen_s(&file,"catalog.tsv","rb")==0 && file);
        char line[1024]{};int matched=0,generic=0,all=0,wrong=0;
        while(fgets(line,sizeof(line),file)){
            char* tab=strchr(line,'\t');CHECK(tab!=nullptr);*tab++=0;
            tab[strcspn(tab,"\r\n")]=0;
            int expect=atoi(line),got=cueFor(tab,0,0),fallbackKind=soundType(tab,0,0);
            auto classified=route(tab,0,0,got,fallbackKind,true);
            CHECK(!classified.novel&&classified.id==expect&&classified.kind==(expect<0?-1:fallbackKind));
            if(got!=expect || (got<0 && classified.kind>=0)){
                if(wrong++<25)printf("mismatch: %s (%d %d %d)\n",tab,expect,got,fallbackKind);
            }
            if(got>=0)matched++;
            else if(classified.kind>=0)generic++;
            ++all;
        }
        fclose(file);
        printf("Runtime catalog %d, recognized %d, fallback %d, mismatches %d\n",all,matched,generic,wrong);
        CHECK(!wrong && matched==cueCount-3);
    }
{
        auto checkSample=[](const char* path,int level=100){
            Playing s{};s.key=101;s.volume=level*.01f;strcpy_s(s.path,path);
            Node node{nullptr,s.key,&s};Node* head=&node;AudioView v{};
            v.running={nullptr,1,&head,1};v.levels[0]=v.levels[3]=1;
            SoundBatch b;CHECK(collect(&v,&b));return b.used;
        };
        for(auto path:{"sound/fx/wpn/laser/reload/clip.wav","fx/wpN/mod/pistol_fire_2d.wav",
                       "fx/wpn/plasma/fire_3d_dist/wpN_plasma_fire_3d_dist_02.ogg",
                       "fx/amb/~regions/generic/rumble/ambr_generic_rumble_01_2d.wav",
                       "fx/amb/~regions/cave/crumble/ambr_cave_crumble_02.ogg",
                       "fx/amb/ceilingcrumble/ceilingcrumble_01.wav","fx/obj/obj_vaultgearconsole_unlock.wav",
                       "fx/drs/drs_vaultgear_open_steam_01.wav","fx/mods/dustfall_collapse.ogg",
                       "fx/mods/rock_dustfall_explosion.wav","fx/mods/bullet_impact_metal.wav",
                       "fx/mods/ricochet.wav","fx/mods/gunshot.wav","fx/mods/distant_explosion.wav",
                       "fx/phy/wood/phy_wood_l_01.wav","fx/mods/siren_explosion.wav",
                       "fx/john/missilelauncher/rumble.wav","fx/obj/obj_computerterminal_arc.wav",
                       "fx/amb/~uniques/nellis_explosions/a/amb_nellis_dstntexpl_a_01.wav",
                       "fx/~awso2~ explosions/explosive/mines/shared handling/tick.wav",
                       "fx/amb/abandonedshack/oneshots/dirtdebris/emt_dirtdebris_01.wav",
                       "fx/amb/~roomtones/generic/rumbles/amb_roomtone_rumble_b_2dlp.wav",
                       "fx/fx/artillery/far/fx_artillery_far_01.wav"})CHECK(!checkSample(path));
        const char* frag="fx/fx/explosion/grenade/frag/low/fx_explosion_grenade_frag_low_01.wav";
        CHECK(checkSample(frag)==1&&checkSample(frag,20)==0);
        CHECK(checkSample(frag,34)==0&&checkSample(frag,35)==1);
        CHECK(checkSample("fx/qst/b29_bomber/sfx_b29_flyby.wav")==1);
        CHECK(checkSample("fx/mods/attackexplosion.wav")==1);
        CHECK(checkSample("fx/mods/gate_open.wav")==1);
        CHECK(checkSample("fx/mods/door_open.wav")==0);
        CHECK(checkSample("fx/mods/explosion_distant.wav")==0);
        CHECK(checkSample("fx/~awso2~ explosions/explosive/ammunition type/40mm grenade/high/40mm grenade highs (1).wav")==1);
        {
            // Place a sound in the world and check who made it, how far away and on which side.
            Ear ear;ear.known=ear.facing=true;ear.at[0]=1000;ear.at[1]=2000;ear.at[2]=500;ear.front[1]=1;ear.top[2]=1;
            auto hear=[&](const char* path,float x,float y,unsigned flags=2){
                Playing s{};s.key=140;s.volume=1;s.flags=flags;strcpy_s(s.path,path);
                s.origin[0]=1000+x;s.origin[1]=2000+y;s.origin[2]=500;
                Node node{nullptr,s.key,&s};Node* head=&node;AudioView v{};
                v.running={nullptr,1,&head,1};v.levels[0]=v.levels[3]=1;
                SoundBatch b;CHECK(collect(&v,&b,true,ear));return b;
            };
            const char* boom="fx/fx/explosion/grenade/frag/low/fx_explosion_grenade_frag_low_01.wav";
            auto close=hear(boom,150,150),mid=hear(boom,-1500,0),far2=hear(boom,0,3900);
            CHECK(close.used==1&&close.items[0].level>90&&mid.used==1&&mid.items[0].level<60&&!far2.used);
            CHECK(mid.items[0].side<-.95f&&hear(boom,900,0).items[0].side>.95f&&fabsf(hear(boom,0,900).items[0].side)<.05f);
            CHECK(hear("fx/mods/gate_open.wav",300,0).used==1&&!hear("fx/mods/gate_open.wav",1600,0).used);
            // Somebody else's gun is silent at any distance, in either perspective.
            for(auto path:{"fx/wpn/pistol_police/fire_2d/wpn_policepistol_fire_2d_01.wav","fx/wpn/plasmacaster/fire_3d/wpn_plasmacaster_fire_3d_03.wav",
                           "fx/wpn/minigun/wpn_minigun_spin_lpm.wav","fx/mods/bigrifle_fire.wav"})
                for(float d:{20.f,200.f,900.f})for(unsigned flags:{1u,2u,0x40002u})CHECK(!hear(path,d,0,flags).used);
            CHECK(hear("fx/wpn/pistol_police/fire_2d/wpn_policepistol_fire_2d_01.wav",0,0,0x40001).fire!=0);
            CHECK(hear("fx/wpn/pistol_police/fire_2d/wpn_policepistol_fire_2d_01.wav",20,0,2).fire==0);
            // Liberty Prime walks for minutes. Every step counts, and it fades with distance.
            const char* step="fx/npc/robotlibertyprime/foot/near/npc_robotlibertyprime_foot_l_near.wav";
            auto prime=hear(step,-600,0,0x0a);CHECK(prime.used==1&&prime.items[0].heavy&&prime.items[0].novel&&prime.items[0].side<-.9f);
            CHECK(!hear(step,6000,0,0x0a).used&&hear(step,3000,0,0x0a).items[0].level<prime.items[0].level*.6);
            CHECK(!hear("fx/npc/robotlibertyprime/foot/far/npc_robotlibertyprime_foot_l_far.wav",300,0,0x0a).used);
            CHECK(!hear("fx/npc/deathclaw/foot/npc_deathclaw_foot_01.wav",100,0,0x0a).used);
            for(int k=0;k<200;k++){prime.items[0].key=9000+k;Scene march{};selectScene(prime,true,false,70000+k*900,march);CHECK(march.count==1&&march.sources[0].heavy);}
            {
                // Things the player causes: heard only in the right moment and within reach.
                auto listen=[&](const char* path,float x,Busy busy,unsigned flags=2){
                    Playing s{};s.key=150;s.volume=1;s.flags=flags;strcpy_s(s.path,path);s.origin[0]=1000+x;s.origin[1]=2000;s.origin[2]=500;
                    Node node{nullptr,s.key,&s};Node* head=&node;AudioView v{};v.running={nullptr,1,&head,1};v.levels[0]=v.levels[3]=1;
                    SoundBatch b;CHECK(collect(&v,&b,true,ear,busy));return b;
                };
                const char* contact="fx/fx/melee/knife/flesh/fx_melee_knife_flesh_01.wav";const char* parry="fx/wpn/block/pipe/wpn_block_pipe_02.wav";
                const char* pick="fx/ui/lockpicking/pickbreak/ui_lockpicking_pickbreak_01.wav";
                CHECK(!listen(contact,60,{}).used&&!listen(parry,60,{}).used);
                CHECK(!listen(contact,60,{false,true}).used&&!listen(parry,60,{true,false}).used);
                CHECK(listen(contact,90,{true,false}).items[0].what==Touching::Blow&&!listen(contact,900,{true,false}).used);
                CHECK(listen(parry,60,{false,true}).items[0].touch);
                // Tried and turned down: doors, boxes, switches, aiming and the menus stay still.
                for(auto no:{"fx/drs/containers/drs_footlockermetal_open.wav","fx/obj/switch/obj_switch_button_b.wav",
                    "fx/weaponfoleyis/4/in/pistoladsup 1.wav","fx/ui/repairweapon/ui_repairweapon_01.wav","fx/ui/pipboy/ui_pipboy_tab.wav","fx/ui/items/generic/up/ui_items_generic_up_01.wav","fx/ui/ui_levelup.wav","fx/ui/vats/ui_vats_selecttarget.wav"}){
                    CHECK(claimOf(no).what==Touching::None);for(unsigned f:{1u,2u,0x40001u})CHECK(!listen(no,60,{true,true,true},f).used);
                }
                // Scenes placed in the world carry the flag 2 while they play. They must not be mistaken for something else.
                for(auto stage:{"fx/obj/vertibird/blades/obj_vertibird_blades_a_lp.wav","fx/fx/explosion/nuke/small/fx_explosion_nuke_small_3d.wav","fx/amb/thethorn/gate/amb_thethorn_gate_01.ogg","fx/qst/missilelaunch/qst_missilelaunch_explode_pt1.wav",
                    "fx/qst/qst_rockslide.wav","fx/obj/forcefield/obj_forcefield_deactivate.wav","fx/amb/~uniques/thefort_thunder/amb_thefort_thunder_01.wav"}){
                    const bool rotor=strstr(stage,"blades")!=nullptr;const auto seen=listen(stage,200,{},rotor?0x132u:0x122u);CHECK(seen.used==1&&seen.items[0].id>=0&&!seen.items[0].touch);
                }
                CHECK(!listen("fx/amb/~uniques/thestrip_gate/alarm/amb_thestripgate_alarm_01.wav",200,{},0x122).used&&!listen("fx/fx/neon/sfx_neonsign_pt1.wav",200,{},0x122).used);
                {   // The verdict is remembered per sound, but never carried over to another one.
                    Playing one{},two{};one.key=two.key=150;one.volume=two.volume=1;one.flags=two.flags=2;strcpy_s(one.path,"fx/drs/vault/drs_vaultvertical_01_open.wav");strcpy_s(two.path,"fx/wpn/pistol44magnum/fire_3d/wpn_44revolv_fire_3d_01.wav");
                    for(int turn=0;turn<3;turn++){CHECK(judge(one,100,true).decision==Decision::World);CHECK(judge(two,100,true).decision==Decision::Actor);one.state^=0x20;CHECK(judge(one,20,true).decision==Decision::Distant);CHECK(judge(one,100,false).id>=0);}
                }
                // Weapon parts from animation packs nobody has listed: mine are felt, a neighbour's are not.
                for(auto part:{"fx/newpack/m1911/sliderelease.wav","fx/newpack/leverdown2.wav","fx/newpack/ak/magout.wav","fx/newpack/shotgun/shellin (3).wav","fx/newpack/rifle/drum_in.wav","fx/newpack/lmg_cover_open.wav"}){
                    const auto held2=listen(part,0,{},0x40001);CHECK(held2.used==1&&held2.items[0].own);CHECK(!listen(part,400,{}).used);
                }
                for(auto part:{"fx/newpack/image1.wav","fx/newpack/opening.wav","fx/newpack/pistol_whip_hit.wav","fx/newpack/margin.wav"})CHECK(!listen(part,0,{},0x40001).used);
                // Doors that shook the hands before still do, the vault ones first of all.
                for(auto door:{"fx/drs/vault/drs_vaultvertical_01_open.wav","fx/drs/vault/drs_vaultverticalrusty_01_open.wav","fx/drs/vault/drs_vault_blast_01_open.wav","fx/drs/vault_door/drs_vaultdoor_opn.wav","fx/drs/drs_vaultgear_open.wav","fx/drs/drs_metalheavysingle_01_open.wav"}){
                    const auto opened=listen(door,140,{});CHECK(opened.used==1&&!opened.items[0].touch&&opened.items[0].level>60);
                }
                auto lock=listen(pick,0,{},1);CHECK(lock.used==1&&lock.items[0].what==Touching::Ui&&lock.items[0].novel);
                CHECK(listen("fx/npc/human/using/stimpak/npc_human_using_stimpak_01.wav",40,{}).used==1&&!listen("fx/npc/human/using/stimpak/npc_human_using_stimpak_01.wav",400,{}).used);
                for(auto quiet2:{"fx/ui/menu/ui_menu_ok.wav","fx/ui/pipboy/ui_pipboy_scroll.wav","fx/ui/radio/ui_radio_static.wav","fx/ui/hacking/ui_hacking_fanhum.wav"})CHECK(!listen(quiet2,0,{true,true},1).used);
                for(auto jam:{"fx/rock/blow2.wav","fx/hit/blowbarrel.wav","fx/rock/wpn_jam_punch.wav","fx/wpn/pistollaser/wpn_pistollaser_jam.wav","fx/rock/canshake.wav","fx/rock/smg_jam_smack.wav"}){
                    CHECK(listen(jam,0,{},0x40001).used==1&&listen(jam,60,{}).used==1);CHECK(!listen(jam,500,{}).used); // mine, not the neighbour's
                }
                CHECK(listen("fx/rock/blow2.wav",0,{},0x40001).items[0].what==Touching::Air);
                for(auto other:{"fx/obj/vertibird/vertibird/sfx_vertibird_blowup.wav","fx/npc/human/beatslave/slap/npc_human_beatslave_slap_01.wav","fx/fol/idle/swatting/slap/npc_idle_swat_slap_01.wav"})CHECK(claimOf(other).what==Touching::None);
                const char* row="fx/ui/menu/ui_menu_focus.wav";Busy screen;screen.terminal=true;
                CHECK(!listen(row,0,{},1).used&&listen(row,0,screen,1).items[0].what==Touching::Ui);
                for(auto key2:{"fx/ui/hacking/char/single/ui_hacking_charsingle_01.wav","fx/ui/hacking/char/multiple/ui_hacking_charmultiple_02.wav","fx/ui/hacking/char/enter/ui_hacking_charenter_01.wav"})CHECK(listen(key2,0,{},1).used==1);
                CHECK(!listen("fx/ui/hacking/char/ui_hacking_charscroll_lp.wav",0,screen,1).used);
                // The menu pauses the game, not the lock.
                Scene menu{};selectScene(lock,false,false,60000,menu);CHECK(menu.count==1&&menu.sources[0].touch==1);
                menu={};auto hit=listen(contact,90,{true,false});selectScene(hit,false,false,60000,menu);CHECK(!menu.count);
                selectScene(hit,true,false,60000,menu);CHECK(menu.count==1);
            }
            {
                HitFacts h;h.ok=true;h.health=20;h.type=5;h.from[0]=200;h.from[1]=2000;h.from[2]=500;
                auto total=[&]{int n=0;for(int v:struckKind)n+=v;return n;};strike=fakeStrike;
                memset(struckKind,0,sizeof(struckKind));hitEvent(90000,h,true,ear);CHECK(struckKind[0]==1&&struckSide<-90&&total()==1);   // shot from the left
                h.from[0]=1900;h.flags=0x80;hitEvent(90500,h,true,ear);CHECK(struckKind[0]==2&&struckKind[Broken+1]==1&&struckSide>40);
                h.flags=0x2000;hitEvent(91000,h,true,ear);CHECK(struckKind[Scorched+1]==1&&struckKind[0]==2);
                h.flags=1;h.type=2;h.health=0;hitEvent(91500,h,true,ear);CHECK(struckKind[Guard+1]==1&&parryAt==91500);
                memset(struckKind,0,sizeof(struckKind));h.flags=0;h.health=15;h.type=5;hitEvent(92000,h,false,ear);CHECK(!total());   // an ordinary bullet that landed stays silent
                h.flags=4;hitEvent(92300,h,false,ear);CHECK(!total());                      // neither does a critical one
                h.flags=0x400;for(int k=0;k<10;k++)hitEvent(92500+k*20,h,false,ear);CHECK(struckKind[Ambush+1]==1);
                h.flags=0;h.type=1;h.mass=12;hitEvent(93000,h,false,ear);CHECK(struckKind[Contact+1]==1&&blowAt==93000);
                // Loading a tube: one press per cartridge, and no second one when the animation has a sound.
                {
                    const auto keepSend=send;const auto keepEmit=emit;equip(0x8ed0a);dispatch(Postload);observedHP=200;memset(struckKind,0,sizeof(struckKind));
                    weaponCode=64+2+2*32;dispatch(Loop);
                    for(int n=3;n<=6;n++){roundAt=0;toolAt=0;weaponCode=64+2+17+n*32;dispatch(Loop);dispatch(Loop);}
                    CHECK(struckKind[Round+1]==4);
                    roundAt=0;toolAt=ticks();weaponCode=64+2+17+7*32;dispatch(Loop);CHECK(struckKind[Round+1]==4);
                    dispatch(MainMenu);memset(struckKind,0,sizeof(struckKind));toolAt=roundAt=0;(void)keepSend;(void)keepEmit;
                }
                priorPose=-1;reactions(0,1);reactions(0,10);reactions(0,10);CHECK(struckKind[Reel+1]==1);reactions(0,1);
                blowAt=parryAt=hurtAt=ambushAt=0;
                // Every event is strong enough to feel, distinct from the others, and follows its side.
                std::vector<double> prints[Moments];
                for(int k=0;k<Moments;k++)for(float s:{0.f,-1.f}){
                    WaveBus bus2;HapticFrame f{};f.enabled=true;float out2[1920]{},peak=0;double l=0,r=0;std::vector<double> print;Settings o;
                    f.mixer.strike(k,100,s,5010); // straight after silence, together with the first frame
                    for(int n=0;n<62;n++){f.updated=5010+n*10;bus2.render(out2,480,f,o,f.updated);double e2=0;
                        for(int j=0;j<480;j++){const float lh=out2[4*j+2],rh=out2[4*j+3];peak=fmaxf(peak,fmaxf(fabsf(lh),fabsf(rh)));l+=lh*lh;r+=rh*rh;e2+=lh*lh;}print.push_back(e2);}
                    CHECK(peak>(k==Click?.10f:.25f)&&peak<=.92f);
                    if(s<0)CHECK(l>r*3);else prints[k]=print;
                }
                for(int one=0;one<Moments;one++)for(int two=0;two<one;two++){double d=0,n=0;for(int k=0;k<62;k++){d+=fabs(prints[one][k]-prints[two][k]);n+=prints[one][k]+prints[two][k];}CHECK(d>n*.08);}
            }
            const char* mag="fx/wpn/pistol_10mm/reload/wpn_pistol10mm_reloadchamber.wav";
            auto own=hear(mag,30,0,0x40001);CHECK(own.used==1&&own.items[0].own&&!hear(mag,600,0).used);
            handlingWeapon=false;Scene idle{};selectScene(own,true,false,50000,idle);CHECK(!idle.count);
            handle(50000,400);selectScene(own,true,false,50100,idle);CHECK(idle.count==1&&idle.sources[0].own);
            idle={};selectScene(own,true,false,50500,idle);CHECK(!idle.count);
            // The same blast shakes the hand on its own side.
            HapticFrame f{};f.enabled=true;Track t{5,close.items[0].id,95,0};t.side=-1;f.mixer.scene.add(t);
            WaveBus bus;float buffer[1920]{};double e[2]{};Settings opts;
            for(int k=0;k<40;k++){f.updated=f.mixer.refreshed=4000+k*10;bus.render(buffer,480,f,opts,f.updated);
                for(int j=0;j<480;j++){e[0]+=buffer[4*j+2]*buffer[4*j+2];e[1]+=buffer[4*j+3]*buffer[4*j+3];}}
            CHECK(e[0]>e[1]*4);
            CHECK(soundFolder("fx\\wpn\\rifle\\fire_2d\\")==soundFolder("FX/wpn/Rifle/fire_2d/a_01.wav"));
            CHECK(soundFile("Sound/FX/wpn/a.ogg")==soundFile("fx\\wpn\\a.wav")&&soundFolder("fx\\wpn")!=0);
        }
        Settings cfg;
        for(auto path:{"fx/drs/drs_vaultgear_open.wav","fx/drs/drs_vaultgear_open_stereo.wav"}){
            int id=cueFor(path,0,0);CHECK(id>=0&&gearDelay(id)>0);
            HapticFrame frame{};frame.enabled=true;frame.mixer.scene.add({77,id,100,0});
            float buffer[1920]{},peak=0;WaveBus bus;
            for(int t=0;t<gearDelay(id)+790;t++){
                frame.updated=frame.mixer.refreshed=3000+t*10;
                bus.render(buffer,480,frame,cfg,frame.updated);
                for(float a:buffer)peak=std::max(peak,fabsf(a));
                if(t<gearDelay(id))CHECK(peak==0);
            }
            CHECK(peak>.02f&&peak<.45f);
        }
    }



    if(argc>1 && !strcmp(argv[1],"--render-all")){
        Settings opts;float block[480*4]{};
        int passed=0;unsigned long long samples=0;
        for(int id=0;id<cueCount;id++){
            WaveBus bus;HapticFrame frame{};frame.enabled=true;
            frame.mixer.scene.add({73,id,100,0});float peak=0;bool valid=true;
            for(unsigned t=0;t<playTicks(id);t++){
                frame.updated=frame.mixer.refreshed=3000+t*10;
                bus.render(block,480,frame,opts,frame.updated);
                for(int j=0;j<480;j++){
                    float a=block[4*j+2],z=block[4*j+3];
                    if(block[4*j]!=0||block[4*j+1]!=0||!std::isfinite(a+z))valid=false;
                    peak=fmaxf(peak,fmaxf(fabsf(a),fabsf(z)));
                }
                samples+=480;
            }
            if(!valid || peak<=.0001f || peak>.92f)printf("Invalid cue %d, peak %f\n",id,peak);
            CHECK(valid && peak>.0001f && peak<=.92f);
            ++passed;
        }
        printf("Rendered %d complete cues, %llu stereo frames.\n",passed,samples);
    }
    printf("OK: %d checks\n",verified);
    if(argc>1 && !strcmp(argv[1],"--usb-pulse")){
        Device pad;
        CHECK(pad.open() && !pad.bt);
        CHECK(pad.read(i,400)==1);
        Settings test;test.left=1;test.right=2;test.rumble=50;
        bool startOk=pad.write(effects(test,Sidearm,0,32000,22000));
        Sleep(170);
        bool stopOk=pad.write(Response{});
        Sleep(40);
        bool reset=pad.write(Response{});
        printf("USB DualSense: input=OK, gentle pulse=%d, reset=%d/%d, status=%lu\n",startOk,stopOk,reset,pad.error);
        CHECK(startOk && stopOk && reset);
    }
    return 0;
}
