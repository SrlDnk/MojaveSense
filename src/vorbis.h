#pragma once
#include "sources.h"
#include <cstddef>

// Use the game's 32-bit Vorbisfile API on the bank worker only.
// https://xiph.org/vorbis/doc/vorbisfile/ov_open_callbacks.html
// The game already ships the decoder. Never search mod folders for a DLL.
namespace ms::bank {
class Vorbis {
    struct Stream {
        const Bytes& bytes;
        size_t pos=0;
        static size_t __cdecl read(void* dst,size_t unit,size_t count,void* context){
            auto& in=*static_cast<Stream*>(context);
            if(!unit||in.pos>=in.bytes.size())return 0;
            const size_t n=std::min(count,(in.bytes.size()-in.pos)/unit);
            if(n)memcpy(dst,in.bytes.data()+in.pos,n*unit);
            in.pos+=n*unit;return n;
        }
    };
    struct Callbacks {
        decltype(&Stream::read) read;
        int (__cdecl *seek)(void*,int64_t,int);
        int (__cdecl *close)(void*);
        long (__cdecl *tell)(void*);
    };
    struct Format {int version,channels;long rate;};
    using Open=int (__cdecl *)(void*,void*,char*,long,Callbacks);
    using Read=long (__cdecl *)(void*,char*,int,int,int,int,int*);
    using Info=const void* (__cdecl *)(void*,int);
    using Clear=int (__cdecl *)(void*);
    Open open=nullptr;
    Read read=nullptr;
    Info info=nullptr;
    Clear clear=nullptr;
    HMODULE library=nullptr;
    template<class T> void symbol(T& fn,const char* name){
        auto address=GetProcAddress(library,name);
        static_assert(sizeof(fn)==sizeof(address));memcpy(&fn,&address,sizeof(fn));
    }
    // Require one complete logical stream. Reject chained, partial, non-Vorbis
    // and out-of-order input before passing anything to the installed codec.
    static bool valid(const Bytes& b){
        if(b.size()<58||b.size()>maxWave||b[26]!=1||b[27]!=30||b[28]!=1||
           memcmp(b.data()+29,"vorbis",6)||read32(b.data()+35)!=0||
           b[39]<1||b[39]>2||read32(b.data()+40)<8000||read32(b.data()+40)>96000)return false;
        size_t pos=0;unsigned seq=0,serial=read32(b.data()+14);
        while(pos<b.size()){
            if(b.size()-pos<27)return false;
            auto p=b.data()+pos;
            if(memcmp(p,"OggS",4)||p[4]||read32(p+14)!=serial||read32(p+18)!=seq||
               bool(p[5]&2)!=(seq==0)||p[26]>b.size()-pos-27)return false;
            ++seq;pos+=27+p[26];
            for(unsigned k=0;k<p[26];k++)pos+=p[27+k];
            if(pos>b.size())return false;
            if(p[5]&4)return pos==b.size()&&seq>=2;
        }
        return false;
    }
    struct Cleanup {
        void* file;Clear finish;
        ~Cleanup(){finish(file);}
    };
public:
    Vorbis()=default;
    Vorbis(const Vorbis&)=delete;
    Vorbis& operator=(const Vorbis&)=delete;
    ~Vorbis(){if(library)FreeLibrary(library);}
    bool init(const Path& game){
        if(game.empty()||library)return false;
        auto path=game+L"\\libvorbisfile.dll";
        library=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)return false;
        symbol(open,"ov_open_callbacks");symbol(read,"ov_read");symbol(info,"ov_info");symbol(clear,"ov_clear");
        return open&&read&&info&&clear;
    }
    bool decode(const Bytes& src,Bytes& pcm)const{
        pcm.clear();
        if(!open||!read||!info||!clear||!valid(src))return false;
        // Caller-owned opaque OggVorbis_File storage for the Win32 1.x ABI.
        // Overallocate and align it. The library owns its internals until ov_clear.
        alignas(16) Byte state[16384]{};
        Stream input{src};
        if(open(&input,state,nullptr,0,{Stream::read,nullptr,nullptr,nullptr})!=0)return false;
        Cleanup guard{state,clear};
        auto ptr=info(state,-1);if(!ptr)return false;
        Format fmt{};memcpy(&fmt,ptr,sizeof(fmt));
        if(fmt.version||fmt.channels!=src[39]||unsigned(fmt.rate)!=read32(src.data()+40))return false;
        const unsigned block=unsigned(fmt.channels)*2,rate=unsigned(fmt.rate);
        const unsigned cap=std::min(maxWave-44,rate*block*120u)/block*block;
        // Normalize to the same in-memory 16-bit PCM format used by the WAV path.
        // Only the four-byte haptic ticks can reach the on-disk cache.
        Bytes out(44);char buffer[8192];
        while(out.size()-44<cap){
            int link=0;
            int request=int(std::min(unsigned(sizeof(buffer)),cap-unsigned(out.size()-44)));
            long n=read(state,buffer,request,0,2,1,&link);
            if(n<0||n>request||link!=0||unsigned(n)%block)return false;
            if(!n)break;
            out.insert(out.end(),buffer,buffer+n);
        }
        if(out.size()==44)return false;
        auto number=[&](size_t pos,unsigned value,size_t width=4){memcpy(out.data()+pos,&value,width);};
        memcpy(out.data(),"RIFF",4);memcpy(out.data()+8,"WAVEfmt ",8);memcpy(out.data()+36,"data",4);
        number(4,unsigned(out.size()-8));number(16,16);number(20,1,2);number(22,unsigned(fmt.channels),2);
        number(24,rate);number(28,rate*block);number(32,block,2);number(34,16,2);number(40,unsigned(out.size()-44));
        pcm.swap(out);return true;
    }
};
}
