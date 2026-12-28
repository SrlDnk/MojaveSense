#pragma once
#include "effects.h"
#include <cmath>
#include <vector>
namespace ms {
constexpr unsigned modFrames=140,cacheCapacity=2048;
// Per 10 ms: three band energies and a balance, then the grain of the sound. The grain is
// ten 1 kHz samples of its 35-240 Hz band at unit level, a pitch and a roughness.
constexpr unsigned bandSize=4,grainSize=12,tickSize=bandSize+grainSize;
struct ModWave{unsigned path=0,length=0;Byte frame[modFrames*bandSize]{},grain[modFrames*grainSize]{};};
inline ModWave* modCache=nullptr; // published once, together with cacheReady
struct Alternate {unsigned key=0,index=0;};
inline Alternate modAlternates[cacheCapacity]{};
inline LONG volatile cacheReady=0;
inline const ModWave* lookupWave(unsigned path){
    if(!path)return nullptr;
    unsigned lo=0,hi=unsigned(InterlockedCompareExchange(&cacheReady,0,0)),n=hi;
    while(lo<hi){unsigned mid=(lo+hi)/2;if(modCache[mid].path<path)lo=mid+1;else hi=mid;}
    if(lo<n&&modCache[lo].path==path)return &modCache[lo];
    lo=0;hi=n;
    while(lo<hi){unsigned mid=(lo+hi)/2;if(modAlternates[mid].key<path)lo=mid+1;else hi=mid;}
    return lo<n&&modAlternates[lo].key==path?&modCache[modAlternates[lo].index]:nullptr;
}
inline unsigned read32(const Byte* b){unsigned n=0;memcpy(&n,b,sizeof(n));return n;}
inline unsigned read16(const Byte* b){unsigned short n=0;memcpy(&n,b,sizeof(n));return n;}
// The two motors follow roughly 45 to 200 Hz. Keep that band of the recording itself, so a
// steel gate, a plasma bolt and a rockslide differ in more than their loudness.
struct Biquad{
    float b0=0,b1=0,b2=0,a1=0,a2=0,x1=0,x2=0,y1=0,y2=0;
    static Biquad make(float hz,float rate,bool high){
        const float w=6.283185307f*hz/rate,cs=cosf(w),alpha=sinf(w)*.70710678f,a0=1+alpha;
        Biquad q;q.b0=(high?1+cs:1-cs)*.5f/a0;q.b1=(high?-(1+cs):1-cs)/a0;q.b2=q.b0;
        q.a1=-2*cs/a0;q.a2=(1-alpha)/a0;return q;
    }
    float run(float x){
        float y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2;
        x2=x1;x1=x;y2=y1;y1=fabsf(y)<1e-20f?0:y;return y1;
    }
};
inline void grain(const Byte* pcm,unsigned ch,unsigned rate,unsigned samples,unsigned ticks,Byte* out){
    Biquad low=Biquad::make(240,float(rate),false),sub=Biquad::make(35,float(rate),true),
           upper=Biquad::make(260,float(rate),true);
    std::vector<float> wave(ticks*10u),level(ticks);
    float top=0,previous=0,gap=0;unsigned pos=0;
    for(unsigned t=0;t<ticks;t++){
        float energy=0,sum=0,squares=0;int crossings=0;
        for(unsigned k=0;k<10;k++){
            const unsigned n=t*10+k;
            unsigned to=unsigned((uint64_t(n+1)*rate+500)/1000);if(to>samples)to=samples;
            float acc=0;const unsigned from=pos;
            for(;pos<to;pos++){
                const Byte* p=pcm+pos*ch*2;
                float v=short(read16(p))/32768.f;if(ch==2)v=.5f*(v+short(read16(p+2))/32768.f);
                acc+=low.run(sub.run(v));
                const float u=upper.run(v);gap+=1;
                if(previous<=0&&u>0){
                    if(gap<rate*.004f){sum+=gap;squares+=gap*gap;++crossings;}
                    gap=0;
                }
                previous=u;
            }
            const float x=pos>from?acc/float(pos-from):0;
            wave[n]=x;energy+=x*x;
        }
        level[t]=sqrtf(energy*.1f);if(level[t]>top)top=level[t];
        Byte* row=out+t*grainSize;
        float pitch=.45f,rough=.5f;
        if(crossings>1){
            const float mean=sum/crossings,hz=rate/mean;
            pitch=logf(hz/250.f)/logf(24.f);
            rough=sqrtf(fmaxf(0,squares/crossings-mean*mean))/mean*1.6f;
        }
        row[10]=Byte(255*fmaxf(0,fminf(1,pitch)));row[11]=Byte(255*fmaxf(0,fminf(1,rough)));
    }
    const float floor=fmaxf(top*.03f,1e-5f);
    auto smooth=[&](int t){
        t=clamp(t,0,int(ticks)-1);const int a=t?t-1:0,b=t+1<int(ticks)?t+1:t;
        return fmaxf(floor,sqrtf((level[a]*level[a]+2*level[t]*level[t]+level[b]*level[b])*.25f));
    };
    for(unsigned t=0;t<ticks;t++){
        const float a=smooth(int(t)-1),b=smooth(int(t)),c=smooth(int(t)+1);
        for(unsigned k=0;k<10;k++){
            const float at=(k+.5f)*.1f,g=at<.5f?a+(b-a)*(at+.5f):b+(c-b)*(at-.5f);
            out[t*grainSize+k]=Byte(clamp(int(128.5f+wave[t*10+k]/g*42.f),1,255));
        }
    }
}
inline bool analyzeWave(const Byte* data,unsigned bytes,ModWave& out,bool steady=false){
    if(!data||bytes<44||memcmp(data,"RIFF",4)||memcmp(data+8,"WAVE",4))return false;
    unsigned ch=0,rate=0,size=0;const Byte* pcm=nullptr;
    unsigned end=read32(data+4);
    if(end<36||end>bytes-8)return false;
    end+=8;
    for(unsigned i=12;i<=end-8;){
        unsigned n=read32(data+i+4);const Byte* p=data+i+8;
        if(n>end-i-8)return false;
        if(!memcmp(data+i,"fmt ",4)){
            if(n<16||read16(p)!=1||read16(p+14)!=16)return false;
            ch=read16(p+2);rate=read32(p+4);
            if(!ch||ch>2||rate<8000||rate>96000||read16(p+12)!=2*ch)return false;
        }
        if(!memcmp(data+i,"data",4)){pcm=p;size=n;break;}
        i+=8+n+(n&1);
    }
    if(!pcm||!ch||!rate||size%(2*ch))return false;
    unsigned samples=size/(2*ch);
    // A one-shot can have a long decay. Only the leading 1.4 s goes into the bank.
    if(samples<rate/100||samples>rate*30)return false;
    unsigned count=(samples*100+rate-1)/rate;
    if(count>modFrames)count=modFrames;
    const float a=1-expf(-716.f/rate),b=1-expf(-3896.f/rate),c=1-expf(-132.f/rate);
    float bass=0,mid=0,dc=0,peak=0,total=0,energy[modFrames][4]{};unsigned pos=0;
    for(unsigned i=0;i<count;i++){
        unsigned to=((i+1)*rate+50)/100;if(to>samples)to=samples;
        unsigned n=to-pos;if(!n){count=i;break;}
        float x=0,y=0,z=0,l=0,r=0;
        for(;pos<to;pos++){
            const Byte* p=pcm+pos*ch*2;
            float left=short(read16(p))/32768.f,right=ch==2?short(read16(p+2))/32768.f:left;
            float v=.5f*(left+right);dc+=c*(v-dc);v-=dc;bass+=a*(v-bass);mid+=b*(v-mid);
            x+=bass*bass;y+=(mid-bass)*(mid-bass);z+=(v-mid)*(v-mid);l+=left*left;r+=right*right;
        }
        float e=sqrtf((x+y+z)/n);
        if(e>peak)peak=e;total+=e;
        energy[i][0]=sqrtf(x/n);energy[i][1]=sqrtf(y/n);energy[i][2]=sqrtf(z/n);
        energy[i][3]=128+115*(r-l)/(r+l+1e-8f);
    }
    // A detected but silent/steady WAV is a veto, not an invitation to play a stock sample.
    if(!count||peak<.004f||(!steady&&count>=42&&total>peak*.73f*count)){out.length=0;return true;}
    const float scale=peak>.075f?peak:.075f;
    for(unsigned i=0;i<count;i++){
        for(unsigned j=0;j<3;j++)
            out.frame[i*4+j]=Byte(clamp(int(230*powf(energy[i][j]/scale,.74f)+.5f),0,255));
        out.frame[i*4+3]=Byte(energy[i][3]+.5f);
    }
    out.length=count;
    grain(pcm,ch,rate,samples,count,out.grain);
    return true;
}
}
