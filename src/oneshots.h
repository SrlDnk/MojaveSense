// Included from field.h inside ms. These are sound records, not new
// directories to auto-enable. Several variants can play during one action.
namespace oneShot {
enum Group {Arc, Gate, Alarm,
    Departure, Forge, Drop, Vent, Satellite, Success, Transition, LiftStart, Distant, Launch, Divide, Slide, Warning, Flash, Barrier, Storm, DeepGate, ImpactSoil, Aircraft, DamBattle, NearBlast, LaunchTwo, LaunchThree, Caesar, RobotSaw, Temple, Groups};
struct Rule {Group group;unsigned ticks,pause;int minimum;};
// Ticks are 10 ms. Require quiet across the entire group before retriggering.
constexpr Rule rules[]={
    {Arc,38,2600,40},        // large electrical discharge
    {Gate,135,4200,32},      // The Thorn
    {Alarm,60,4000,18},      // X-13, not the Strip speaker
    {Departure,390,10000,11},
    {Forge,265,4500,26},
    {Drop,126,2300,17},
    {Vent,45,10500,23},
    {Satellite,109,6500,32},
    {Success,53,4800,25},
    {Transition,45,4500,28},
    {LiftStart,105,4800,27},
    {Distant,162,5000,8},
    {Launch,1820,7000,10},
    {Divide,194,7500,15},
    {Slide,248,5400,12},
    {Warning,41,750,9},
    {Flash,175,4500,13},
    {Barrier,89,2700,22},
    {Storm,5000,8000,18},
    {DeepGate,189,3100,23},
    {ImpactSoil,39,1550,33},
    {Aircraft,338,7000,16},
    {DamBattle,1510,11000,16},
    {NearBlast,225,4100,10},
    {LaunchTwo,2100,7000,10},
    {LaunchThree,1850,7000,10},
    {Caesar,335,10500,15},
    {RobotSaw,948,11000,28},
    {Temple,218,15000,12},
};
constexpr Group groups[]={Arc,Arc,Arc,Arc,Gate,Gate,Gate,Gate,Alarm,Alarm,Alarm,
    Departure,Forge,Drop,Vent,Vent,Satellite,Satellite,Success,Transition,LiftStart,Caesar,Caesar,Temple};
static_assert(sizeof(groups)/sizeof(*groups)==cueCount-extraBase);
static_assert(sizeof(rules)/sizeof(*rules)==Groups);
inline Group category(int id){
    if(id>=extraBase&&id<cueCount)return groups[id-extraBase];
    switch(id){
        case 1071:return Distant;
        case 713:return Launch;
        case 1867:return Divide;
        case 1460:return Slide;
        case 825:case 609:return Warning;
        case 1655:return Flash;
        case 230:return Barrier;
        case 845:case 1304:case 621:case 1262:case 539:case 1189:case 1183:case 264:case 1251:case 525:case 1307:case 1191:case 707:case 1411:case 513:return Storm;
        case 363:case 1193:case 2:case 448:case 1276:case 634:return DeepGate;
        case 693:case 1464:case 522:return ImpactSoil;
        case 1282:case 1373:case 1172:case 455:return Aircraft;
        case 1899:return DamBattle;
        case 1471:return NearBlast;
        case 981:return LaunchTwo;
        case 1824:return LaunchThree;
        case 1653:return RobotSaw;
        default:return Groups;
    }
}
inline bool managed(int id){return category(id)!=Groups;}
inline const Rule& rule(int id){return rules[category(id)];}
inline bool cinematic(int id){
    auto g=category(id);
    if(g!=Groups&&g>=Departure&&g!=Storm&&g!=ImpactSoil)return true;
    switch(id){
        case 17:case 54:case 144:case 163:case 180:case 182:case 216:case 245:case 322:case 437:case 552:case 562:case 596:case 652:case 695:case 734:case 765:case 801:case 828:case 982:case 1041:case 1048:case 1083:case 1107:case 1108:case 1178:case 1216:case 1222:case 1301:case 1408:case 1415:case 1421:case 1503:case 1681:case 1729:case 1965:case 1998:return true;
        default:return false;
    }
}
inline bool boundedLoop(int id){
    auto g=category(id);return g==Storm||g==Aircraft||g==RobotSaw;
}
inline bool live(int id,unsigned flags){
    // Weapon hum and the stationary medical arm are not actions.
    switch(id){case 337:case 1625:case 1791:return false;default:break;}
    // Shared with ordinary neon signs and a background camp alarm.
    // The X-13 script requests only the non-positional (2D) instances.
    Group g=category(id);
    if((g==Success||g==Transition)&&!(flags&64u))return false;
    return true;
}
inline bool allowed(int id,unsigned flags,unsigned state){
    // Restrict these two record-flag exceptions to the reviewed sound IDs.
    const auto tag=category(id);
    if(tag==Groups||tag==Temple)return false;
    if(tag==DeepGate||tag==Barrier||tag==ImpactSoil||tag==Aircraft||tag==Distant||tag==Launch||tag==Divide||tag==Flash)flags&=~0x800u;
    if(tag==Warning)flags&=~4u;
    if((flags&(2u|4u|8u|16u|256u|0x800u|0x100000u))||(state&(0x410|0x20000)))return false;
    if(flags&&rule(id).group==Alarm&&!(flags&64))return false;
    return true;
}
}
