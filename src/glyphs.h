#pragma once
#include "device.h"
#include <string>
#include "atlas.h"
#include <cmath>
#include <algorithm>
namespace glyphs {
using namespace std;
constexpr wchar_t root[]=L"Data\\textures\\interface\\shared\\button\\";
constexpr const wchar_t* labels[]={L"a",L"b",L"x",L"y",L"lb",L"rb",L"lt",L"rt",L"ls",L"rs",L"back",L"start"};
inline float sq(float x){return x*x;}
inline float mag(float x,float y){return sqrtf(x*x+y*y);}
inline float line(float x,float y,float a,float b,float c,float d){
    float u=c-a,v=d-b;
    float f=std::clamp(((x-a)*u+(y-b)*v)/(u*u+v*v),0.f,1.f);
    return mag(x-(a+f*u),y-(b+f*v));
}
inline float rect(float x,float y,float w,float h,float r){
    x=fabsf(x)-w+r;y=fabsf(y)-h+r;
    return mag(max(x,0.f),max(y,0.f))+min(0.f,max(x,y))-r;
}
// Signed distance glyphs in the 64x64 coordinate space of the game's HUD.
inline float glyph(int n,float x,float y){
    auto l=[=](float a,float b,float c,float d){return line(x,y,a,b,c,d);};
    if(n==0)return min(l(-10,-10,10,10),l(10,-10,-10,10))-2.3f;
    if(n==1)return fabsf(mag(x,y)-12)-2.15f;
    if(n==2)return fabsf(rect(x,y,11.4f,11.4f,1.3f))-2.1f;
    if(n==3)return min(l(-13,10,13,10),min(l(0,-12,-13,10),l(0,-12,13,10)))-2.1f;
    if(n==10)return min(l(0,-7,0,-14),min(l(-6,-4,-12,-10),min(l(6,-4,12,-10),fabsf(rect(x,y-6,9,5,3))+.65f)))-1.65f;
    if(n==11)return min(l(-11,-8,11,-8),min(l(-11,0,11,0),l(-11,8,11,8)))-1.9f;
    bool right=n%2!=0;int suffix=1+(n-4)/2;
    float border=fabsf(rect(x,y,17.4f,13.4f,n>=8?10.f:5.f))-1.22f;
    float letter=l(-10,-7,-10,7);
    if(right)letter=min({letter,l(-10,-7,-4,-7),l(-4,-7,-2,-5),l(-2,-5,-2,-2),
        l(-2,-2,-4,0),l(-4,0,-10,0),l(-6,0,-1,7)});
    else letter=min(letter,l(-10,7,-2,7));
    float digit=0;
    if(suffix==1)digit=min({l(4,-4,8,-7),l(8,-7,8,7),l(4,7,11,7)});
    else if(suffix==2)digit=min({l(3,-5,5,-7),l(5,-7,9,-7),l(9,-7,11,-5),l(11,-5,11,-2),l(11,-2,3,6),l(3,6,3,7),l(3,7,11,7)});
    else digit=min({l(3,-7,9,-7),l(9,-7,11,-5),l(11,-5,11,-2),l(11,-2,9,0),l(6,0,9,0),l(9,0,11,2),
        l(11,2,11,5),l(11,5,9,7),l(9,7,3,7)});
    return min(border,min(digit,letter)-1.52f);
}
inline vector<unsigned char> texture(int n,bool glow) {
    vector<unsigned char> bytes(128+64*64*4,0);
    auto field=[&](int pos,unsigned v){memcpy(bytes.data()+pos,&v,4);};
    field(0,0x20534444);field(4,124);field(8,0x100f);field(12,64);field(16,64);field(20,256);
    field(76,32);field(80,0x41);field(88,32);field(92,0xff0000);field(96,0xff00);
    field(100,0xff);field(104,0xff000000);field(108,0x1000);
    for(int y=0;y<64;y++)for(int x=0;x<64;x++){
        float alpha=0;
        for(int dy=0;dy<3;dy++)for(int dx=0;dx<3;dx++){
            float v=glyph(n,x-32.f+(dx+.5f)/3.f,y-32.f+(dy+.5f)/3.f);
            float a=clamp(.65f-v,0.f,1.f);
            if(glow)a=max(a,.40f*expf(-sq(max(v,0.f))/13.f));
            alpha+=a;
        }
        field(128+(y*64+x)*4,0x00ffffffu|(unsigned(alpha*255.f/9.f+.5f)<<24));
    }
    return bytes;
}
struct File {wstring path;vector<unsigned char> bytes;};
inline vector<File>& bundle(){
    static vector<File> files;
    if(!files.empty())return files;
    for(int i=0;i<12;i++)for(int glow=i>=10?1:0;glow<=1;glow++){
        wstring name=wstring(root)+(glow?L"glow_":L"")+L"general_button_"+labels[i]+L".dds";
        files.push_back({name,texture(i,glow!=0)});
    }
    return files;
}
// Separate decals on the 3D controls of the Vit-o-matic. Each state has a
// complete BC2 mip chain so the markings stay legible at grazing angles.
inline atlas::Bytes decal(int n,bool pressed){
    atlas::Bytes out(5616,0);
    auto field=[&](size_t p,unsigned v){memcpy(out.data()+p,&v,4);};
    field(0,0x20534444);field(4,124);field(8,0xa1007);field(12,64);field(16,64);
    field(20,4096);field(28,7);field(76,32);field(80,4);field(84,0x33545844);field(108,0x401008);
    struct Pixel{unsigned cover,ink;};
    Pixel pixels[4096]{};
    for(int y=0;y<64;y++)for(int x=0;x<64;x++){
        auto& p=pixels[y*64+x];
        for(int v=0;v<4;v++)for(int u=0;u<4;u++){
            float a=x-32.f+(u+.5f)*.25f,b=y-32.f+(v+.5f)*.25f;
            float body=n==2?mag(a,b)-22.5f:rect(a,b,29.3f,19.5f,6.f);
            if(body>0)continue;
            ++p.cover;
            float scale=n==2?.91f:1.39f;
            bool mark=glyph(n,a/scale,b/scale)<=0 && (n==2 || (fabsf(a)<18.3f&&fabsf(b)<13.4f));
            if(mark!=pressed)++p.ink;
        }
    }
    size_t off=128;
    for(int w=64;w>=1;w/=2){
        unsigned samples=16u*4096u/(w*w);
        for(int y=0;y<w;y+=4)for(int x=0;x<w;x+=4){
            uint64_t alpha=0;unsigned color=0;
            for(int k=0;k<16;k++){
                Pixel p=pixels[min(y+k/4,w-1)*64+min(x+k%4,w-1)];
                alpha|=uint64_t((p.cover*15+samples/2)/samples)<<(4*k);
                unsigned l=p.cover?(p.ink*3+p.cover/2)/p.cover:0;
                color|=(l==3?0u:l==2?2u:l==1?3u:1u)<<(2*k);
            }
            memcpy(out.data()+off,&alpha,8);field(off+8,0x0841f734);field(off+12,color);off+=16;
        }
        for(int y=0;y<w/2;y++)for(int x=0;x<w/2;x++){
            Pixel sum{};
            for(int i=0;i<4;i++){Pixel p=pixels[(2*y+i/2)*64+2*x+i%2];sum.cover+=p.cover;sum.ink+=p.ink;}
            pixels[y*64+x]=sum;
        }
    }
    if(off!=out.size())throw 1;
    return out;
}
inline void addDecals(vector<File>& files){
    for(int n:{6,7,2})for(int on=0;on<=1;on++){
        wstring path=wstring(L"Data\\textures\\terminals\\bb")+labels[n]+(on?L"on.dds":L"off.dds");
        files.push_back({path,decal(n,on!=0)});
    }
}
constexpr int fileCount=30;
inline void mapButtons(const atlas::Bytes& index, vector<File>& files){
    if(files.size()!=22||index.empty()||index.size()>256*1024)throw 1;
    string map(index.begin(),index.end());
    if(map.find('\0')!=string::npos)throw 1;
    vector<bool> seen(22,false);
    auto sheet=atlas::blank();int count=0;
    for(size_t start=0;start<map.size();){
        auto end=map.find_first_of("\r\n",start);
        if(end==string::npos)end=map.size();
        auto space=map.find_first_of(" \t",start);
        if(space<end && map[start]!='#'){
            wstring name(map.begin()+start,map.begin()+space);
            for(size_t i=0;i<22;i++){
                if(_wcsicmp((wstring(root)+name).c_str(),files[i].path.c_str()))continue;
                size_t offset=map.find_first_not_of(" \t",space);
                if(seen[i]||offset>=end||map.compare(offset,20,"InterfaceShared0.dds")!=0)throw 1;
                seen[i]=true;
                char entry[128]{};
                sprintf_s(entry,"MojaveSense0.dds, 1, 2D, %.6f, %.6f, 0.000000, 0.123047, 0.246094",
                        (64*(count%8)+.5)/512,(64*(count/8)+.5)/256);
                map.replace(offset,end-offset,entry);end=offset+strlen(entry);
                atlas::stamp(sheet,files[i].bytes,count++);
                break;
            }
        }
        start=end+1;
    }
    if(count!=22)throw 1;
    files.push_back({L"Data\\textures\\interface\\MojaveSense0.dds",std::move(sheet)});
    files.push_back({L"Data\\textures\\interface\\InterfaceShared.tai",atlas::Bytes(map.begin(),map.end())});
}
}
