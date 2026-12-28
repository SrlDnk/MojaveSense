#pragma once
#include "auto_sfx.h"
#include "atlas.h"
#include "envelopes.h"
#include <map>
#include <memory>
#include <string>
#include <cwctype>
#include <utility>
namespace ms::bank {
using Path=std::wstring;
using Key=uint64_t;
inline Key fingerprint(const void* ptr,size_t n,Key value=14695981039346656037ull){
    auto p=static_cast<const Byte*>(ptr);
    for(size_t i=0;i<n;i++)value=(value^p[i])*1099511628211ull;
    return value;
}
inline Key nameKey(const Path& name){return fingerprint(name.data(),name.size()*sizeof(wchar_t));}
inline Path lower(Path name){
    for(auto& c:name)if(c>=L'A'&&c<=L'Z')c+=32;
    return name;
}
inline std::string lower(std::string name){
    for(auto& c:name)if(c=='/')c='\\';else if(c>='A'&&c<='Z')c+=32;
    return name;
}
struct Reader {
    HANDLE handle=INVALID_HANDLE_VALUE;
    Key stamp=0,size=0;
    Reader()=default;
    Reader(const Reader&)=delete;
    ~Reader(){close();}
    void close(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);handle=INVALID_HANDLE_VALUE;}
    bool open(const Path& path){
        close();
        handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                          nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        BY_HANDLE_FILE_INFORMATION info{};
        if(handle==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(handle,&info))return false;
        size=Key(info.nFileSizeHigh)<<32|info.nFileSizeLow;
        Key words[]={size,Key(info.ftLastWriteTime.dwHighDateTime)<<32|info.ftLastWriteTime.dwLowDateTime,
                     info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow};
        stamp=fingerprint(words,sizeof(words),nameKey(path));
        return true;
    }
    Bytes read(Key pos,unsigned n){
        if(pos>size||n>size-pos||n>maxWave)throw 1;
        LARGE_INTEGER off{};off.QuadPart=pos;
        if(!SetFilePointerEx(handle,off,nullptr,FILE_BEGIN))throw 1;
        Bytes buf(n);DWORD got=0;
        if(!ReadFile(handle,buf.data(),n,&got,nullptr)||got!=n)throw 1;
        return buf;
    }
};
template<class F> void enumerate(const Path& mask,F fn){
    WIN32_FIND_DATAW f{};HANDLE search=FindFirstFileW(mask.c_str(),&f);
    if(search==INVALID_HANDLE_VALUE)return;
    try{
        do{
            if(!wcscmp(f.cFileName,L".")||!wcscmp(f.cFileName,L"..")||
               (f.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue;
            if(!fn(f))break;
        }while(FindNextFileW(search,&f));
    }catch(...){FindClose(search);throw;}
    FindClose(search);
}
constexpr int metalSlot=cueCount;
inline unsigned metalKey(){return soundKey("fx\\emt\\radiotowerruined\\sfx_radiotowerruined_os_01.wav");}
struct Source {
    Path file;
    unsigned key=0,twin=0,offset=0,size=0,folder=0;
    Key identity=0;
    int slot=-1;
    bool archive=false,compressed=false,prefix=false,ogg=false,steady=false;
    Bytes decode(Reader& reader)const{
        auto bytes=reader.read(offset,size);
        size_t pos=prefix&&!bytes.empty()?1u+bytes[0]:0;
        if(pos>bytes.size())throw 1;
        if(compressed){
            unsigned total=atlas::at(bytes,pos);
            return atlas::inflate(bytes,pos+4,total,maxWave);
        }
        if(pos)bytes.erase(bytes.begin(),bytes.begin()+pos);
        return bytes;
    }
};
struct Sources {
    std::map<unsigned,Source> chosen;
    unsigned folders=0,files=0,archives=0,badArchives=0,novel=0;
    bool automatic=true;
    void consider(std::string raw,Source s){
        if(raw.size()>=250||raw.size()<8||raw.compare(0,3,"fx\\"))return;
        s.ogg=raw.compare(raw.size()-4,4,".ogg")==0;
        if(!s.ogg&&raw.compare(raw.size()-4,4,".wav"))return;
        if(raw.find("\\..\\")!=std::string::npos||raw.find(':')!=std::string::npos||raw.find('\0')!=std::string::npos)return;
        s.key=soundKey(raw.c_str());

        // The engine may report the name in SOUN even if the actual asset
        // has the other extension. Track both, and prefer an exact hit.
        std::string other=raw.substr(0,raw.size()-4)+(s.ogg?".wav":".ogg");
        s.twin=soundKey(other.c_str());
        unsigned canonical=s.ogg?s.twin:s.key;
        // The metal sound is a component of two scripted collapses only.
        if(canonical==metalKey())s.slot=metalSlot;
        else{
            int id=cueFor(raw.c_str(),0,0);
            auto m=route(raw.c_str(),0,0,id,-1,automatic);
            if(m.id<0)return;
            if(m.novel){
                s.steady=wanted(raw.c_str());
                if(!chosen.count(s.key)){
                    if(novel>=cacheCapacity)return;
                    ++novel;
                }
            }else{
                if(id<0||cues[id].hash!=canonical)return;
                s.slot=id;
            }
        }
        // Remember where firing sounds live. A weapon may point at the whole folder.
        auto has=[&](const char* q){return raw.find(q)!=std::string::npos;};
        if((has("fire")||has("shoot")||has("shot_")||(s.slot>=0&&s.slot<cueCount&&cues[s.slot].family==10))&&
           !has("reload")&&!has("dry")&&!has("equip")&&!has("_jam"))
            s.folder=soundKey(raw.substr(0,raw.find_last_of('\\')).c_str());
        chosen[s.key]=std::move(s);
    }
    // Read only directory tables here. Decode the winning WAV after resolving
    // duplicates across archive names, load order and loose overrides.
    void archive(const Path& path){
        Reader f;if(!f.open(path))throw 1;
        auto h=f.read(0,36);auto get=[&](size_t offset){return atlas::at(h,offset);};
        if(get(0)!=0x00415342||(get(4)!=103&&get(4)!=104))throw 1;
        unsigned flags=get(12),nf=get(16),nn=get(20);
        if((flags&3)!=3||!nf||!nn)return;
        Key total=Key(nf)*17+Key(nn)*16+get(24)+Key(get(28));
        if(get(8)<36||total>16u*1024*1024||nf>65536||nn>300000)throw 1;
        auto table=f.read(get(8),unsigned(total));
        size_t at=16u*nf,names=table.size()-get(28);
        unsigned seen=0;
        std::vector<std::pair<std::string,Source>> pending;
        for(unsigned i=0;i<nf;i++){
            const unsigned count=atlas::at(table,16*i+8);
            if(count>nn-seen||at>=names)throw 1;
            unsigned n=table[at++];
            // A root-only dummy archive can use a zero-length directory.
            if(!n&&nf==1)return;
            if(!n||at+n+16*count>names||table[at+n-1]!=0)throw 1;
            std::string folder=lower(std::string(reinterpret_cast<const char*>(table.data()+at),n-1));at+=n;
            const bool fx=folder=="sound\\fx"||folder.rfind("sound\\fx\\",0)==0;
            for(unsigned k=0;k<count;k++,at+=16,seen++){
                if(names>=table.size())throw 1;
                auto end=static_cast<const Byte*>(memchr(table.data()+names,0,table.size()-names));
                if(!end)throw 1;
                size_t len=size_t(end-(table.data()+names));
                if(fx&&len>4&&len<246){
                    auto file=lower(std::string(reinterpret_cast<const char*>(table.data()+names),len));
                    if(file.compare(len-4,4,".wav")==0||file.compare(len-4,4,".ogg")==0){
                        unsigned stored=atlas::at(table,at+8),offset=atlas::at(table,at+12);
                        unsigned bytes=stored&0x3fffffffu;
                        if(Key(offset)+bytes>f.size)throw 1;
                        Source s;s.file=path;s.archive=true;s.offset=offset;s.size=bytes;
                        s.compressed=bool(flags&4)!=bool(stored&0x40000000u);s.prefix=(flags&256)!=0;
                        Key params[]={f.stamp,offset,stored,flags};
                        s.identity=fingerprint(params,sizeof(params));
                        pending.emplace_back(folder.substr(6)+"\\"+file,std::move(s));
                    }
                }
                names+=len+1;
            }
        }
        if(seen!=nn||at!=table.size()-get(28))throw 1;
        ++archives;
        for(auto& el:pending)consider(el.first,std::move(el.second));
    }
    void loose(const Path& dir,const Path& rel=L"fx",int depth=0){
        if(depth>18||++folders>12000||dir.size()>31000)return;
        enumerate(dir+L"\\*",[&](const WIN32_FIND_DATAW& f){
            if(files>60000||folders>12000)return false;
            Path path=dir+L"\\"+f.cFileName,name=rel+L"\\"+f.cFileName;
            if(name.size()>=248)return true;
            if(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){loose(path,name,depth+1);return true;}
            ++files;auto dot=wcsrchr(f.cFileName,L'.');
            if(!dot||(_wcsicmp(dot,L".wav")&&_wcsicmp(dot,L".ogg")))return true;
            char narrow[260]{};
            if(!WideCharToMultiByte(CP_ACP,0,name.c_str(),-1,narrow,sizeof(narrow),nullptr,nullptr)||strchr(narrow,'?'))return true;
            Source s;s.file=path;s.size=f.nFileSizeHigh?0:f.nFileSizeLow;
            consider(lower(std::string(narrow)),std::move(s));return true;
        });
    }
    void collect(const std::vector<Path>& roots,const std::vector<Path>& active={}){
        std::map<Path,Path> visible;
        for(auto& dir:roots)enumerate(dir+L"\\*.bsa",[&](const WIN32_FIND_DATAW& f){
            if(!(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))
                visible[lower(Path(f.cFileName))]=dir+L"\\"+f.cFileName;
            return visible.size()<4096;
        });
        auto order=[&](const Path& name){
            if(name==L"fallout - sound.bsa")return 0;
            for(unsigned i=0;i<active.size();i++){
                auto& stem=active[i];
                if(name==stem+L".bsa"||name.rfind(stem+L" - ",0)==0)return int(i)+10;
            }
            return 500;
        };
        std::vector<std::pair<int,Path>> sorted;
        for(auto& p:visible)sorted.emplace_back(order(p.first),p.first);
        std::sort(sorted.begin(),sorted.end());
        for(auto& p:sorted){
            try{archive(visible.at(p.second));}catch(int){++badArchives;}
        }
        for(auto& root:roots)loose(root+L"\\Sound\\FX");
    }
};
}
