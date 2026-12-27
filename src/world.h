#pragma once
#include "auto_sfx.h"
namespace ms {
// The mixer has paths and levels, not a reliable owner for each playing sound.
// Actor actions come from the player's state. Only vetted world cues reach either output.
enum class Decision { World, Actor, Background, Light, Distant, Secondary, Unknown, BlastNear };
inline Decision worldDecision(const char* raw, const Route& r, int level, unsigned flags, unsigned state){
    if(r.id<0||r.id>=cueCount)return Decision::Unknown;
    const int f=cues[r.id].family;
    char name[260]{};
    fxName(raw,name);
    auto has=[&](const char* q){return strstr(name,q)!=nullptr;};
    // Liberty Prime fights beside the player. His beam and his bombs are the event itself.
    if(heavyStep(name)||has("libertyprime_laser_fire")||has("impactlibertyprime")||has("libertyprime_bomb_equip"))
        return Decision::World;
    if(has("generic_rumble")||has("ceilingcrumble")||has("cave_crumble")||has("dirtdebris")||
       has("dustfall")||has("dust_fall")||has("plaster")||has("dustpuff")||has("rocksprinkle")||
       has("structure_rattle")||has("vaultgearconsole")||has("vaultgear_open_steam")||
       has("siren")||has("alarm")||has("aagunfire")||has("vaultescape_start")||
       has("dust_")||has("roomtone")||has("fallingrocks")||has("dustdebris")||
       has("gravel")||has("distantmetalrumble")||has("dstntexpl")||has("buzzerbell")||has("elevatorbell")||
       has("terminal_arc")||has("terminal_powerdown")||has("switch_button")||has("switch_lights")||
       has("stealthboy_activate")||has("forcefield_impact")||has("laser_impact")||
       has("obj_wallsafe")||has("trp_toilet")||has("pitchingmachine")||has("artillery_far")||
       has("aagunmvmt")||has("spotlight_off")||has("fire_gas")||has("robot_buzz")||
       has("robot_bzzzt")||has("missile_nozzle")||has("electricarc")||has("missiletrail")||
       has("missile_flyby")||has("shootinggallery_")||has("pittcrowd"))
        return Decision::Background;
    if(f==10||f==11||f==20||f==17||r.kind==Shot||r.kind==Reload||r.kind==Action||
       (r.kind==Ricochet&&f!=6&&f!=1&&f!=storyFamily&&!has("battle_flyby"))||
       (r.kind==Nearby&&!has("vertibird")&&!has("rotor"))||has("bullet")||has("ricochet")||
       has("gunshot")||has("gunfire")||has("missileload")||has("melee")||has("swing")||
       has("wpn_can_fire")||has("wpn_explosivecharve")||has("missilelauncher")||
       has("misslauncher_fire")||has("bomb_equip")||(has("wpn_")&&has("_fire"))||
       (f==9&&(has("equip")||has("throw")||has("handling")||has("deploy")||
              has("disarm")||has("reload")||has("fuse")||has("safety pin"))))
        return Decision::Actor;
    if(f==13 || (f==21&&!has("healingarch")&&!has("bbguntarget")&&!has("rollerskatepush")))
        return Decision::Light;
    if(f==12&&(has("doggate")||has("gatechainlink")||has("woodsingle")||has("elevatorhotel")))
        return Decision::Light;
    if(f==12&&!has("gate")&&!has("vault")&&!has("elevator")&&
       !has("iris_")&&!has("paradisefalls")&&!has("rivetcity_large")&&!has("lamplightfront")&&
       !has("blastdoor")&&!has("heavy")&&!has("metro")&&!has("bunker")&&!has("presidential")&&
       !has("security")&&!has("monorail")&&!has("brotherhood")&&!has("securitron")&&!has("armory"))
        return Decision::Light;
    if(f==14 && !has("trap")&&!has("trp_")&&!has("monorail")&&!has("satallite")&&
       !has("sac_chamber")&&!has("vault19blowup")&&!has("aldoor_breakdown")&&!has("radfence")&&
       !has("minekill")&&!has("minearc")&&!has("teleport")&&!has("glassbreak")&&!has("shatter"))
        return Decision::Secondary;
    if(f==9 && has(" explosions\\explosive\\") && !has("highs (") && !has("high (") && !has("lows (") &&
       !has("explosion (") && !has("close 3d (") && !has("explosion 3d ("))
        return Decision::Secondary;
    if(has("explosion_impact")||has("explosion impact")||has("explosions\\impact\\")||
       has("remove safety")||has("mine deploy")||has("arm and throw")||has("molotov fuse")||
       has("detonatorbriefcase")||has("timer_lp")||has("detonator\\")||has("distant 2d")||
       has("destructwarning")||has("explosion_tail")||has("explosion_echo"))
        return Decision::Secondary;
    if(f==9 && !scripted(r.id) && r.kind!=Thunder && !has("thunder") && !has("earthquake")){
        if((flags&16)||(state&0x20000)||has("distant")||has("_far")||has("_dist")||
           has("reverb")||has("echo")||level<35)return Decision::Distant;
        return Decision::BlastNear;
    }
    if(f==12&&level<27)return Decision::Distant;
    return Decision::World;
}
}
