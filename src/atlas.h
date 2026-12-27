#pragma once
#include <vector>
#include <string>
#include <cstdio>
#include <cstdint>
#include <algorithm>
#include <cstring>
// Read the mapping table from the local game archive. No game texture is copied.
namespace atlas {
using Bytes=std::vector<unsigned char>;
using U=uint32_t;
struct Bits {
    const Bytes& src;size_t bit;
    unsigned read(int width) {
        if(width<0 || width>16 || bit+width>src.size()*8)throw 1;
        U result=0;
        for(int i=0;i<width;i++,bit++)result|=((src[bit/8]>>(bit%8))&1u)<<i;
        return result;
    }
};
struct Code {
    unsigned count[16]{},values[320]{};
    Code(const int* lengths,int n) {
        unsigned offsets[16]{};
        if(n<1||n>320)throw 1;
        for(int i=0;i<n;++i){if(lengths[i]<0||lengths[i]>15)throw 1;count[lengths[i]]++;}
        for(int k=2;k<16;k++)offsets[k]=offsets[k-1]+count[k-1];
        for(int i=0;i<n;i++)if(lengths[i])values[offsets[lengths[i]]++]=i;
    }
    int get(Bits& bits)const{
        unsigned code=0,base=0,index=0;
        for(int n=1;n<16;n++){
            code=2*code+bits.read(1);
            if(code>=base&&code-base<count[n])return values[index+code-base];
            base=2*(base+count[n]);index+=count[n];
        }
        throw 1;
    }
};
inline Bytes inflate(const Bytes& data,size_t start,size_t expected,size_t cap=2097152){
    if(expected>cap||start+6>=data.size()||(data[start]&15)!=8)throw 1;
    Bits bits{data,(start+2)*8};Bytes out;out.reserve(expected);
    unsigned finalBlock=0;
    do{
        finalBlock=bits.read(1);
        unsigned type=bits.read(2);
        if(type==3)throw 1;
        if(!type){
            bits.bit=(bits.bit+7)&~size_t(7);
            unsigned n=bits.read(16);if((n^bits.read(16))!=65535 || out.size()+n>expected)throw 1;
            for(unsigned k=0;k<n;k++)out.push_back((unsigned char)bits.read(8));
            continue;
        }
        int lengths[320]{},litCount=288,distCount=32;
        if(type==1){
            for(int i=0;i<320;i++)lengths[i]=i<144?8:i<256?9:i<280?7:i<288?8:5;
        }else{
            litCount=257+bits.read(5);distCount=1+bits.read(5);
            int num=4+bits.read(4);int lengths2[19]{};
            const int order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            for(int i=0;i<num;i++)lengths2[order[i]]=bits.read(3);
            Code tree(lengths2,19);
            for(int j=0;j<litCount+distCount;){
                int code=tree.get(bits);
                if(code<16){lengths[j++]=code;continue;}
                if(!j&&code==16)throw 1;
                int repeat=code==16?3+bits.read(2):code==17?3+bits.read(3):11+bits.read(7);
                if(j+repeat>litCount+distCount)throw 1;
                int v=code==16?lengths[j-1]:0;
                while(repeat--)lengths[j++]=v;
            }
        }
        Code lit(lengths,litCount),dist(lengths+litCount,distCount);
        for(;;){
            int symbol=lit.get(bits);
            if(symbol==256)break;
            if(out.size()>=expected||symbol>285)throw 1;
            if(symbol<256){out.push_back((unsigned char)symbol);continue;}
            constexpr int sizes[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
            int idx=symbol-257;
            int len=sizes[idx]+bits.read(idx<8||idx==28?0:idx/4-1);
            int d=dist.get(bits);if(d>29)throw 1;
            unsigned step=d<4?unsigned(d+1):1+((2u+(d&1))<<(d/2-1))+bits.read(d/2-1);
            if(step>out.size()||out.size()+len>expected)throw 1;
            while(len--)out.push_back(out[out.size()-step]);
        }
    }while(!finalBlock);
    if(out.size()!=expected)throw 1;
    U a=1,b=0;
    for(auto byte:out){a=(a+byte)%65521;b=(b+a)%65521;}
    size_t i=(bits.bit+7)/8;
    if(i+4>data.size()||data[i]!=(b>>8)||data[i+1]!=(b&255)||data[i+2]!=(a>>8)||data[i+3]!=(a&255))throw 1;
    return out;
}
inline U at(const Bytes& b,size_t pos){
    U r=0;if(pos+4>b.size())throw 1;memcpy(&r,b.data()+pos,4);return r;
}
inline Bytes read(FILE* file,size_t n){
    if(n>16777216)throw 1;
    Bytes b(n);if(fread(b.data(),1,n,file)!=n)throw 1;return b;
}
inline Bytes load(FILE* file) {
    auto h=read(file,36);
    if(at(h,0)!=0x00415342 || at(h,4)!=104 || at(h,8)!=36)throw 1;
    const auto flags=at(h,12),dirs=at(h,16),files=at(h,20);
    if(!dirs||dirs>40000||!files||files>300000)throw 1;
    auto folders=read(file,dirs*16);
    size_t index=0;
    std::vector<std::pair<U,U>> records;records.reserve(files);
    for(U k=0;k<dirs;k++){
        int n=fgetc(file);if(n<1||n>255)throw 1;
        auto name=read(file,n);name.push_back(0);
        bool inFolder=!_stricmp(reinterpret_cast<const char*>(name.data()),"textures\\interface");
        auto count=at(folders,k*16+8);if(count>files-index)throw 1;
        auto data=read(file,count*16);
        for(U j=0;j<count;j++){
            records.push_back({inFolder?at(data,j*16+8):0,at(data,j*16+12)});
            index++;
        }
    }
    if(index!=files)throw 1;
    auto names=read(file,at(h,28));size_t p=0;
    for(auto entry:records){
        if(p>=names.size())throw 1;
        const char* text=reinterpret_cast<const char*>(names.data()+p);
        auto n=strnlen_s(text,names.size()-p);if(n>=names.size()-p)throw 1;
        p+=n+1;
        if(!entry.first||_stricmp(text,"interfaceshared.tai"))continue;
        if(_fseeki64(file,entry.second,SEEK_SET))throw 1;
        auto raw=read(file,entry.first&0x3fffffff);
        if(raw.empty())throw 1;
        size_t pos=(flags&256)?size_t(raw[0])+1:0;
        if(pos>=raw.size())throw 1;
        if(((flags&4)!=0)!=((entry.first&0x40000000)!=0))return inflate(raw,pos+4,at(raw,pos));
        return Bytes(raw.begin()+pos,raw.end());
    }
    throw 1;
}
// Make a standalone 512 x 256 DXT5 sheet. The original interface texture and
// every non-button entry in the local TAI index stay untouched.
inline Bytes blank(){
    Bytes result(128+512*256,0);
    auto field=[&](size_t pos,U value){memcpy(result.data()+pos,&value,4);};
    field(0,0x20534444);field(4,124);field(8,0x81007);field(12,256);field(16,512);
    field(20,512*256);field(68,0x5454564e);field(72,0x20000);field(76,32);field(80,4);field(84,0x35545844);field(108,0x1000);
    return result;
}
inline void stamp(Bytes& sheet,const Bytes& icon,int index){
    if(sheet.size()!=131200||icon.size()!=16512||index<0||index>=32)throw 1;
    int x=index%8*64,y=index/8*64;
    for(int row=0;row<64;row+=4)for(int col=0;col<64;col+=4){
        unsigned char* dest=sheet.data()+128+((y+row)/4*128+(x+col)/4)*16;
        dest[0]=255;dest[1]=0;
        uint64_t bits=0;
        for(int j=0;j<16;j++){
            int alpha=icon[128+((row+j/4)*64+col+j%4)*4+3];
            int level=(alpha*7+127)/255;
            int code=level==7?0:level==0?1:8-level;
            bits|=uint64_t(code)<<(j*3);
        }
        memcpy(dest+2,&bits,6);memset(dest+8,0,8);dest[8]=dest[9]=255;
    }
}
}
