#pragma once
#include "vorbis.h"
#include <process.h>

namespace ms::bank {
// A cache belongs to one game directory. A profile change reconciles its
// contents with the next process's view of Data, including MO2 overrides.
constexpr unsigned format=0x05040001, maxEntries=2*(cueCount+1)+cacheCapacity;
constexpr unsigned maxPayload=22u*1024*1024;
struct Entry {unsigned folder=0;int slot=-1;unsigned twin=0;bool ogg=false;Key identity=0,content=0;Bytes data;};
using Entries=std::map<unsigned,Entry>;
inline void put(Bytes& b,Key value,unsigned size=4){
    for(unsigned i=0;i<size;i++,value>>=8)b.push_back(Byte(value));
}
inline Key get(const Bytes& b,size_t& pos,unsigned size=4){
    if(pos>b.size()||b.size()-pos<size)throw 1;
    Key value=0;
    for(unsigned i=0;i<size;i++)value|=Key(b[pos++])<<(8*i);
    return value;
}
inline bool loadCache(const Path& path,Entries& result){
    if(path.empty())return false;
    try{
        Reader f;
        if(!f.open(path)||f.size<20||f.size>maxWave)return false;
        auto raw=f.read(0,unsigned(f.size));size_t end=raw.size()-8,pos=0,tail=end;
        if(get(raw,tail,8)!=fingerprint(raw.data(),end)||get(raw,pos)!=0x4b42534d||get(raw,pos)!=format)return false;
        auto count=get(raw,pos);if(count>maxEntries)return false;
        Entries decoded;unsigned novel=0,used=0;
        for(unsigned i=0;i<count;i++){
            unsigned h=unsigned(get(raw,pos)),code=unsigned(get(raw,pos));
            const bool ogg=(code&0x80000000u)!=0;code&=0x7fffffffu;
            unsigned twin=unsigned(get(raw,pos)),canonical=ogg?twin:h;
            if(code>metalSlot+1u||(!decoded.empty()&&h<=decoded.rbegin()->first))return false;
            int id=int(code)-1;
            if(id<0){if(++novel>cacheCapacity||cueIndex(canonical)>=0||canonical==metalKey())return false;}
            else if(id==metalSlot?canonical!=metalKey():(id==templeCue||id==fortDemo||id==valleyDemo||cues[id].hash!=canonical))return false;
            auto& e=decoded[h];e.slot=id;e.ogg=ogg;e.twin=twin;e.identity=get(raw,pos,8);e.content=get(raw,pos,8);
            unsigned n=unsigned(get(raw,pos));
            if(n%tickSize||n>(id<0?modFrames:maxFrames)*tickSize||pos>end||n>end-pos||n>maxPayload-used)return false;
            e.data.assign(raw.data()+pos,raw.data()+pos+n);pos+=n;used+=n;
        }
        if(pos!=end)return false;
        result.swap(decoded);return true;
    }catch(int){return false;}
}
inline bool storeCache(const Path& path,const Entries& all){
    if(path.empty()||all.size()>maxEntries)return false;
    Bytes b;put(b,0x4b42534d);put(b,format);put(b,all.size());
    for(const auto& item:all){
        auto& e=item.second;put(b,item.first);put(b,unsigned(e.slot+1)|(e.ogg?0x80000000u:0));put(b,e.twin);put(b,e.identity,8);put(b,e.content,8);
        put(b,e.data.size());b.insert(b.end(),e.data.begin(),e.data.end());
    }
    put(b,fingerprint(b.data(),b.size()),8);
    // Write next to the destination. A crash or an interrupted write leaves
    // the previous complete bank readable.
    Path tmp=path+L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD wrote=0;
    bool ok=WriteFile(h,b.data(),DWORD(b.size()),&wrote,nullptr)&&wrote==b.size()&&FlushFileBuffers(h);
    if(!CloseHandle(h))ok=false;
    if(ok&&MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(tmp.c_str());return false;
}
inline Bytes liveFrames[cueCount],liveOggFrames[cueCount];
inline Byte silent[4]{};
inline Voice view(const Bytes& data){
    const unsigned n=unsigned(data.size()/tickSize);
    return {n?data.data():silent,n,n?data.data()+n*bandSize:nullptr};
}
// Band energies alone, for the two collapses mixed from several recordings.
inline Bytes bands(const Bytes& data){return Bytes(data.begin(),data.begin()+data.size()/tickSize*bandSize);}
inline void installVoice(int slot,Bytes&& data,bool ogg=false,bool textured=true){
    auto& frames=ogg?liveOggFrames[slot]:liveFrames[slot];frames=std::move(data);
    auto& dest=ogg?oggVoices[slot]:localVoices[slot];
    dest=textured?view(frames):Voice{frames.empty()?silent:frames.data(),unsigned(frames.size()/bandSize)};
}
struct Builder {
    Sources sources;Path gameDirectory;
    unsigned oggCount=0,oggDecoded=0,oggSkipped=0;
    Entries entries;
    unsigned generated=0,reused=0,invalid=0,removed=0,known=0,added=0,muted=0,bytes=0;
    bool warm=false,changed=false,saved=false;
    void generate(const Path& cache){
        Entries old;warm=loadCache(cache,old);
        std::vector<const Source*> sorted;
        for(auto& row:sources.chosen)sorted.push_back(&row.second);
        std::sort(sorted.begin(),sorted.end(),[](auto a,auto b){
            return a->file!=b->file?a->file<b->file:a->offset<b->offset;
        });
        Reader f;Path opened;Vorbis codec;bool triedVorbis=false;
        for(auto ptr:sorted){
            const auto& s=*ptr;
            try{
                if(s.size<1||s.size>maxWave)throw 1;
                // Unchanged BSAs need only their directory tables read.
                // Loose replacements can preserve size and mtime, so also
                // compare their actual content even on a warm launch.
                auto found=old.find(s.key);
                const bool exists=found!=old.end()&&found->second.slot==s.slot&&
                    found->second.ogg==s.ogg&&found->second.twin==s.twin;
                Entry e;e.slot=s.slot;e.twin=s.twin;e.ogg=s.ogg;e.identity=s.identity;e.folder=s.folder;
                if(exists&&s.archive&&found->second.identity==s.identity){
                    e=std::move(found->second);e.folder=s.folder;++reused;
                }else{
                    if(opened!=s.file){
                        opened.clear();if(!f.open(s.file))throw 1;
                        opened=s.file;
                    }
                    if(!s.archive)e.identity=f.stamp;
                    auto raw=s.decode(f);e.content=fingerprint(raw.data(),raw.size());
                    if(exists&&e.content==found->second.content){
                        if(e.identity!=found->second.identity)changed=true;
                        e.data=std::move(found->second.data);++reused;
                    }else{
                        if(s.ogg){
                            if(!triedVorbis){triedVorbis=true;codec.init(gameDirectory);}
                            Bytes wave;
                            if(!codec.decode(raw,wave)){++oggSkipped;throw 1;}
                            raw.swap(wave);++oggDecoded;
                        }
                        if(s.slot<0){
                            ModWave wave{};
                            if(!analyzeWave(raw.data(),unsigned(raw.size()),wave,s.steady))throw 1;
                            e.data.assign(wave.frame,wave.frame+wave.length*bandSize);
                            e.data.insert(e.data.end(),wave.grain,wave.grain+wave.length*grainSize);
                        }else{
                            Bytes texture;
                            if(!analyze(raw,e.data,&texture))throw 1;
                            if(!e.data.empty()&&s.slot!=metalSlot)shape(e.data,s.slot);
                            texture.resize(e.data.size()/bandSize*grainSize,128);
                            e.data.insert(e.data.end(),texture.begin(),texture.end());
                        }
                        ++generated;changed=true;
                    }
                }
                if(e.data.size()>maxPayload-bytes)throw 1;
                if(s.ogg)++oggCount;
                if(s.slot<0)++added;else if(s.slot!=metalSlot)++known;
                if(e.data.empty())++muted;
                bytes+=unsigned(e.data.size());entries.emplace(s.key,std::move(e));
                if(found!=old.end())old.erase(found);
            }catch(int){++invalid;}
        }
        removed=unsigned(old.size());changed=changed||removed!=0||!warm;
        if(changed&&!cache.empty())saved=storeCache(cache,entries);
    }
    // Called once by the worker. After publication the game only reads.
    void publish(){
        if(InterlockedCompareExchange(&readyVoices,0,0))return;
        unsigned n=0;
        const Bytes* metal=nullptr;
        auto waves=new ModWave[added?added:1];auto firing=new Take[entries.size()+1];unsigned shots=0;
        for(auto& item:entries){
            auto& e=item.second;
            if(e.slot==metalSlot){if(!metal||!e.ogg)metal=&e.data;continue;}
            if(e.slot>=0)installVoice(e.slot,std::move(e.data),e.ogg);
            else if(n<cacheCapacity&&n<added){
                modAlternates[n]={e.twin,n};
                auto& w=waves[n++];w.path=item.first;w.length=unsigned(e.data.size()/tickSize);
                if(w.length){
                    memcpy(w.frame,e.data.data(),w.length*bandSize);
                    memcpy(w.grain,e.data.data()+w.length*bandSize,w.length*grainSize);
                }
                if(w.length&&e.folder)firing[shots++]={e.folder,{w.frame,w.length,w.grain}};
            }
            if(e.slot>=0&&e.folder){
                auto v=(e.ogg?oggVoices:localVoices)[e.slot];
                if(v.count)firing[shots++]={e.folder,v};
            }
        }
        std::sort(firing,firing+shots,[](const Take& a,const Take& b){return a.folder<b.folder;});
        modCache=waves;takes=firing;takeCount=shots;
        std::sort(modAlternates,modAlternates+n,[](auto a,auto b){return a.key<b.key;});
        const Bytes sample=metal?bands(*metal):Bytes{};
        auto native=[](int i){return bands(localVoices[i].frames?liveFrames[i]:liveOggFrames[i]);};
        if(!sample.empty()||!native(351).empty()||!native(1071).empty()){
            for(int id:{fortDemo,valleyDemo})
                installVoice(id,collapse(id==valleyDemo,sample,native(351),native(1071)),false,false);
        }
        InterlockedExchange(&cacheReady,LONG(n));InterlockedExchange(&readyVoices,1);
    }
};
inline Path localDir(){
    wchar_t path[32768]{};DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",path,32768);
    return len&&len<32768?Path(path):Path{};
}
inline Path cacheFile(Path dir,bool create){
    Path p=localDir();if(p.empty()||dir.empty())return {};
    while(!dir.empty()&&(dir.back()==L'\\'||dir.back()==L'/'))dir.pop_back();
    p+=L"\\MojaveSense";if(create)CreateDirectoryW(p.c_str(),nullptr);
    return p+L"\\bank-nv-v5-"+std::to_wstring(nameKey(lower(dir)))+L".bin";
}
inline std::vector<Path> pluginOrder(){
    std::vector<Path> out;
    auto dir=localDir();if(dir.empty())return out;
    Reader f;if(!f.open(dir+L"\\FalloutNV\\plugins.txt")||f.size>1024*1024)return out;
    auto bytes=f.read(0,unsigned(f.size));
    std::string text(bytes.begin(),bytes.end());size_t p=0;
    if(text.compare(0,3,"\xef\xbb\xbf")==0)p=3;
    while(p<text.size()&&out.size()<256){
        size_t end=text.find_first_of("\r\n",p);auto line=text.substr(p,end-p);
        p=end==std::string::npos?text.size():end+1;
        if(!line.empty()&&line.front()=='*')line.erase(0,1);
        if(line.empty()||line.front()=='#'||line.size()>250)continue;
        wchar_t buf[260]{};
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.c_str(),-1,buf,260)&&
           !MultiByteToWideChar(CP_ACP,0,line.c_str(),-1,buf,260))continue;
        Path name=lower(Path(buf));auto dot=name.find_last_of(L'.');
        if(dot!=Path::npos&&(name.substr(dot)==L".esm"||name.substr(dot)==L".esp"))out.push_back(name.substr(0,dot));
    }
    return out;
}
}
namespace ms {
inline unsigned __stdcall indexMods(void* noauto){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    try{
        wchar_t buf[32768]{};DWORD n=GetModuleFileNameW(nullptr,buf,32768);if(!n||n>=32768)return 1;
        bank::Path dir(buf);auto pos=dir.find_last_of(L"\\/");
        if(pos==bank::Path::npos)return 1;
        dir.resize(pos);
        bank::Builder b;b.gameDirectory=dir;b.sources.automatic=!noauto;
        b.sources.collect({dir+L"\\Data"},bank::pluginOrder());
        b.generate(bank::cacheFile(dir,true));b.publish();return 0;
    }catch(...){return 1;} // Keep the procedural response and trigger support.
}
}
