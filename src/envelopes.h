#pragma once
#include "field.h"
#include <algorithm>
#include <vector>

namespace ms::bank {
using Bytes=std::vector<Byte>;
constexpr unsigned maxWave=24u*1024*1024,maxFrames=12000;
inline Byte byte(double x){return Byte(x<=0?0:x>=255?255:int(x+.5));}
inline double sq(double x){return x*x;}
inline double bump(double x,double center,double spread){return exp(-sq((x-center)/spread));}

// A tick stores three band energies and a stereo balance. Never copy PCM
// into the cache. Unsupported data returns false. Real silence returns {}.
inline bool analyze(const Bytes& data,Bytes& out,Bytes* texture=nullptr){
    out.clear();
    if(data.size()<44||data.size()>maxWave||memcmp(data.data(),"RIFF",4)||memcmp(data.data()+8,"WAVE",4))return false;
    const unsigned size=read32(data.data()+4);
    if(size<36||size>data.size()-8)return false;
    unsigned end=size+8,ch=0,rate=0,samples=0;
    const Byte* pcm=nullptr;
    for(unsigned at=12;at<=end-8;){
        auto b=data.data()+at;unsigned n=read32(b+4);
        if(n>end-at-8)return false;
        if(!memcmp(b,"fmt ",4)){
            auto p=b+8;
            if(n<16||read16(p+14)!=16)return false;
            unsigned fmt=read16(p);
            if(fmt==65534 && n>=40)fmt=read32(p+24);
            ch=read16(p+2);rate=read32(p+4);
            if(fmt!=1||ch<1||ch>2||read16(p+12)!=2*ch||rate<8000||rate>96000)return false;
        }
        if(!memcmp(b,"data",4)){
            if(!ch)return false;
            pcm=b+8;samples=std::min(n/(2*ch),rate*120);break;
        }
        at+=8+n+(n&1);
    }
    if(!pcm||!samples)return false;
    unsigned ticks=(samples*100+rate-1)/rate;
    struct Levels{double l,m,h,pan;};
    std::vector<Levels> levels(ticks);std::vector<double> peaks(ticks);
    const double r=6.283185307179586/rate;
    double a=1-exp(-114*r),b=1-exp(-620*r),g=1-exp(-21*r),lo=0,mid=0,dc=0;
    unsigned pos=0;
    for(unsigned t=0;t<ticks;t++){
        double x=0,y=0,z=0,left=0,right=0;
        unsigned to=std::min(samples,((t+1)*rate+50)/100),len=std::max(1u,to-pos);
        for(;pos<to;pos++){
            const Byte* p=pcm+pos*ch*2;
            double l=short(read16(p))/32768.,rr=ch==1?l:short(read16(p+2))/32768.;
            double v=(l+rr)*.5;dc+=(v-dc)*g;v-=dc;lo+=(v-lo)*a;mid+=(v-mid)*b;
            x+=lo*lo;y+=sq(mid-lo);z+=sq(v-mid);left+=l*l;right+=rr*rr;
        }
        levels[t]={sqrt(x/len),sqrt(y/len),sqrt(z/len),128.+118.*(right-left)/(right+left+1e-8)};
        peaks[t]=sqrt((x+y+z)/len);
    }
    double top=*std::max_element(peaks.begin(),peaks.end());
    if(top<.001)return true;
    unsigned nth=unsigned(.96*(ticks-1));std::nth_element(peaks.begin(),peaks.begin()+nth,peaks.end());
    double scale=std::max({.035,peaks[nth],.24*top});
    auto norm=[&](double v){return byte(220*pow(std::max(0.,(v-.0007)/scale),.74));};
    out.resize(4*ticks);
    for(unsigned i=0;i<ticks;i++){
        auto v=levels[i];auto p=out.data()+4*i;
        p[0]=norm(v.l);p[1]=norm(v.m);p[2]=norm(v.h);p[3]=byte(v.pan);
    }
    if(texture){texture->resize(grainSize*ticks);grain(pcm,ch,rate,samples,ticks,texture->data());}
    return true;
}
inline void stroke(Bytes& a,unsigned ticks){
    unsigned n=unsigned(a.size()/4);Bytes shaped(ticks*4);
    for(unsigned j=0;j<ticks;j++){
        unsigned start=j*n/ticks,end=std::max(start+1,(j+1)*n/ticks);
        double gate=pow(sin(3.141592653589793*pow((j+.5)/ticks,.78)),1.25);
        for(int k=0;k<3;k++){
            double e=0;for(unsigned i=start;i<end;i++)e+=sq(a[i*4+k]);
            shaped[4*j+k]=byte(gate*sqrt(e/(end-start)));
        }
        shaped[4*j+3]=128;
    }
    a.swap(shaped);
}
inline void singleAction(Bytes& a,int id){
    auto r=oneShot::rule(id);
    unsigned n=std::min(unsigned(a.size()/4),r.ticks);
    a.resize(n*4);
    for(unsigned i=0;i<n;i++){
        Byte* p=a.data()+4*i;
        double e=sqrt(sq(p[0])+sq(p[1])+sq(p[2]));
        double g=0,body=0;
        switch(r.group){
            case oneShot::Arc:g=.58*(.58+.42*sq(sin(i*.88)));break;
            case oneShot::Gate:g=.55*(.36+.64*exp(-double(i)/55.));body=.24;break;
            case oneShot::Alarm:g=.56*bump(i,12,7)+.4*bump(i,37,8);break;
            default:break;
        }
        g*=std::min({1.,(i+1)/2.,(n-i)/9.});
        p[0]=byte(g*(p[0]+body*e));p[1]=byte(g*p[1]);p[2]=byte(g*p[2]);
    }
}
// Pulse centres are measured in 10 ms source frames. Mod replacements
// keep their own dynamics. Silence never gets a synthesized waveform.
inline bool accent(Bytes& data,int id){
    auto group=oneShot::category(id);
    if(group<oneShot::Departure||group>=oneShot::Groups)return false;
    unsigned n=std::min(unsigned(data.size()/4),gateTicks(id));
    data.resize(4*n);
    auto energy=[&](unsigned j){auto p=data.data()+4*j;return sqrt(sq(p[0])+sq(p[1])+sq(p[2]));};
    double peak=0;unsigned at=0;
    for(unsigned j=0;j<n;j++){double v=energy(j);if(v>peak){peak=v;at=j;}}
    if(peak<1)return true;
    // Some weather recordings start with several seconds of silence.
    // Preserve the actual onset and cut the tail, never the leading delay.
    if(group==oneShot::Storm){n=std::min(n,at+101u);data.resize(n*4);}
    for(unsigned j=0;j<n;j++){
        auto p=data.data()+4*j;
        double i=j,t=(i+.5)/n,e=energy(j)/peak,a=0,lo=145,mid=87,hi=50,pan=0;
        auto hit=[&](double center,double width){return bump(i,center,width);};
        switch(group){
        case oneShot::Storm:
            a=.57*hit(at,14)+.26*hit(at+39.,16);lo=180;mid=59;hi=15;break;
        case oneShot::Aircraft:
            a=(.31+.42*sq(cos(i*.77)))*(.33+.67*sin(t*3.14159265));lo=146;pan=74*t-41;break;
        case oneShot::RobotSaw:
            a=(.35*hit(at,14)+.32*hit(61,14)+.28*hit(847,17))*(.48+.52*sq(sin(i*.71)));
            lo=77;hi=135;break;
        case oneShot::DeepGate:
            a=.51*hit(at,13)+.29*hit(24,12)+.28*hit(137,20);lo=178;break;
        case oneShot::ImpactSoil:a=.46*hit(at,6);lo=163;break;
        case oneShot::Barrier:a=.56*hit(at,9)+.25*hit(51,7);hi=127;pan=45;break;
        case oneShot::DamBattle:
            a=.38*hit(80,29)+.32*hit(552,31)+.42*hit(1371,32);lo=171;break;
        case oneShot::NearBlast:
            a=.85*hit(at,16)+.56*hit(51,20)+.31*hit(152,25);lo=210;break;
        case oneShot::LaunchTwo:case oneShot::LaunchThree:
            a=.71*hit(at,28)+.41*hit(132,31)+.34*hit(477,51)+.43*hit(1197,46)+.41*hit(1630,49);
            lo=212;pan=61*(1-2*t);break;
        case oneShot::Caesar:a=.44*hit(19,9)+.26*hit(at,13);lo=147;hi=37;break;
        case oneShot::Departure:
            a=.47*hit(150,45)+.39*hit(205,58)+.19*hit(315,38);pan=145*t-80;mid=139;break;
        case oneShot::Forge:a=.65*hit(131,23)+.41*hit(219,18);break;
        case oneShot::Drop:a=.76*hit(66,10)+.47*hit(92,11);lo=196;pan=26;break;
        case oneShot::Vent:a=.34*hit(at,9)+.17*hit(26,7);lo=52;hi=117;break;
        case oneShot::Satellite:a=.42*hit(at,11)+.24*hit(32,7);pan=55*(1-2*t);break;
        case oneShot::Transition:case oneShot::Success:
            a=.46*hit(at,5)+.19*hit(at+13.,4);hi=127;lo=58;pan=32;break;
        case oneShot::LiftStart:a=.46*hit(10,7)+.62*hit(55,12);break;
        case oneShot::Distant:
            a=.58*hit(at,22)+.38*hit(63,28)+.23*hit(120,20);lo=210;mid=46;hi=15;break;
        case oneShot::Launch:
            a=.29*hit(49,32)+.37*hit(470,65)+.75*hit(1100,115)+.56*hit(1695,75);
            lo=207;pan=62*(2*t-1);break;
        case oneShot::Divide:a=.48*hit(17,11)+.60*hit(63,22)+.42*hit(115,24);lo=211;break;
        case oneShot::Slide:a=.55*hit(22,16)+.68*hit(111,38)+.42*hit(192,24);lo=206;pan=74*t-43;break;
        case oneShot::Warning:a=.51*hit(at,5)+.18*hit(at+13.,3);hi=163;lo=51;break;
        case oneShot::Flash:a=.66*hit(at,18)+.33*hit(91,27);lo=192;break;
        default:return false;
        }
        // Keep a small, short transient even for a differently timed replacement.
        if(group!=oneShot::Launch)
            a=std::max(a,.28*hit(at,5));
        a*=std::min({1.,(i+1)/2.,(n-i)/5.})*sqrt(e);
        p[0]=byte(a*(lo+.14*p[0]));p[1]=byte(a*(mid+.15*p[1]));p[2]=byte(a*(hi+.13*p[2]));
        p[3]=byte(128+pan);
    }
    return true;
}
inline void shapeSource(Bytes& a,int id){
    if(a.empty()||id<0||id>=cueCount)return;
    if(accent(a,id))return;
    if(id>=extraBase){singleAction(a,id);return;}
    if(isStroke(cues[id].family)){stroke(a,gateTicks(id));return;}
    if(id<storyBase||id>=fortDemo)return;
    unsigned n=std::min(unsigned(a.size()/4),gateTicks(id));
    a.resize(n*4);
    double peak=1;
    auto energy=[&](unsigned j){auto p=a.data()+4*j;return sqrt(sq(p[0])+sq(p[1])+sq(p[2]));};
    for(unsigned j=0;j<n;j++)peak=std::max(peak,energy(j));
    for(unsigned j=0;j<n;j++){
        double i=j,t=i/n,amp=0,low=58,mid=53,pan=0;
        Byte* p=a.data()+4*j;
        switch(id){
            case 1995: // Mr House: latch, lift, brake
                amp=.88*bump(i,25,14)+.51*bump(i,110,44)+.67*bump(i,255,73)+.6*bump(i,480,70)+.68*bump(i,715,56)+.61*bump(i,876,15);low=132;break;
            case 1993:amp=.67*(.28+.72*sq(sin(i*.68)));mid=102;break;
            case 1994:case 1998:amp=.72*(1-t)+.3*bump(i,n*.65,7);break;
            case 1997:
                amp=.66*(.38+.62*sin(3.141592653589793*t))*(.63+.37*sq(sin(i*.112)));
                pan=86*(2*t-1);break;
            case 1996:amp=.61*(.56+.44*sq(cos(i*.19)));low=132;break;
            case 1991:amp=.69*(1-.65*t);break;
            case 1992:amp=.42*(.16+.84*pow(cos(i*.099),6));break;
            default:amp=.81*(1-.6*t);low=132;break;
        }
        amp*=std::min({1.,(n-i)/7,(i+1)/2});
        double gain=sqrt(energy(j)/peak);
        for(int k=0;k<3;k++)p[k]=byte(amp*(p[k]*.75+(k==0?low:k==1?mid:32)*gain));
        p[3]=byte(128+(int(p[3])-128)*.55+pan);
    }
}
inline void shape(Bytes& a,int id){
    shapeSource(a,id);
    if(a.size()<400u*4u||oneShot::managed(id)||id>=storyBase)return;
    // Keep distinct transients in a long cutscene, with quiet between them.
    unsigned run=0,rest=0;
    for(size_t j=0;j<a.size();j+=4){
        auto p=&a[j];
        if(rest){p[0]=p[1]=p[2]=0;--rest;continue;}
        if(p[0]+p[1]+p[2]<9){run=0;continue;}
        if(++run>156){
            double gain=(180.-run)/24.;
            for(int k=0;k<3;++k)p[k]=byte(gain*p[k]);
            if(run>=180){run=0;rest=52;}
        }
    }
}

inline Bytes collapse(bool valley,const Bytes& metal,const Bytes& rubble,const Bytes& blast){
    const unsigned n=gateTicks(valley?valleyDemo:fortDemo);
    if(blast.empty()&&rubble.empty()&&metal.empty())return {};
    Bytes out(n*4);
    for(unsigned j=0;j<n;j++){
        double sum[3]{};
        auto add=[&](const Bytes& v,unsigned delay,double strength){
            if(j<delay||(j-delay)*4>=v.size())return;
            unsigned k=j-delay;
            for(unsigned c=0;c<3;c++)sum[c]+=v[4*k+c]*strength*exp(-double(k)/128.);
        };
        if(valley){add(blast,0,.92);add(rubble,88,.58);add(metal,201,.26);}
        else{add(metal,0,.61);add(blast,28,.76);add(rubble,97,.55);add(blast,185,.32);}
        for(int k=0;k<3;k++)out[j*4+k]=byte(sum[k]*std::min(1.,(n-j)/32.));
        out[4*j+3]=byte(128+53*sin(j*.035));
    }
    return out;
}
}
