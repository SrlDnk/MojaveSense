#include "indexer.h"
#include "waves.h"
#include <cstdio>
using namespace ms;
using namespace ms::bank;

// Standalone verification. This process never opens a controller or the game.
static std::vector<Path> paths(const Path& file){
    Reader f;if(!f.open(file)||!f.size||f.size>1024*1024)throw 1;
    auto b=f.read(0,unsigned(f.size));std::string raw(b.begin(),b.end());
    size_t i=raw.compare(0,3,"\xef\xbb\xbf")==0?3:0;std::vector<Path> result;
    while(i<raw.size()){
        size_t end=raw.find_first_of("\r\n",i);auto line=raw.substr(i,end-i);
        i=end==std::string::npos?raw.size():end+1;
        if(line.empty()||line[0]=='#')continue;
        wchar_t buf[4096]{};
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.c_str(),-1,buf,4096))throw 1;
        Path name(buf);std::replace(name.begin(),name.end(),L'/',L'\\');result.push_back(name);
    }
    return result;
}
int wmain(int argc,wchar_t** argv){
    try{
        std::vector<Path> roots;
        Path cacheDir;bool verify=false;Builder b;
        for(int i=1;i<argc;i++){
            Path opt=argv[i];
            if(opt==L"--verify")verify=true;
            else if(opt==L"--no-extra")b.sources.automatic=false;
            else if(i+1==argc)throw 1;
            else if(opt==L"--game-dir")b.gameDirectory=argv[++i];
            else if(opt==L"--data")roots.push_back(argv[++i]);
            else if(opt==L"--roots")roots=paths(argv[++i]);
            else if(opt==L"--cache-dir")cacheDir=argv[++i];
            else throw 1;
        }
        if(roots.empty()||cacheDir.empty())throw 1;
        for(auto& d:roots){
            auto attr=GetFileAttributesW(d.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY))throw 1;
        }
        CreateDirectoryW(cacheDir.c_str(),nullptr);
        Path file=cacheDir+L"\\MojaveSense-test-v5.bin";
        auto start=GetTickCount64();
        b.sources.collect(roots);b.generate(file);
        printf("archives=%u unreadable=%u selected=%u known=%u extra=%u muted=%u invalid=%u bytes=%u\n",
            b.sources.archives,b.sources.badArchives,unsigned(b.sources.chosen.size()),b.known,b.added,b.muted,b.invalid,b.bytes);
        printf("warm=%d generated=%u reused=%u removed=%u saved=%d ms=%llu\n",b.warm,b.generated,b.reused,b.removed,b.saved,GetTickCount64()-start);
        printf("ogg=%u decoded=%u skipped=%u\n",b.oggCount,b.oggDecoded,b.oggSkipped);
        fflush(stdout);
        if(b.changed&&!b.saved)return 2;
        Entries persisted;if(!loadCache(file,persisted)||persisted.size()!=b.entries.size())return 3;
        for(auto& row:persisted){
            auto& e=b.entries.at(row.first);auto& disk=row.second;
            if(disk.data!=e.data||disk.identity!=e.identity||disk.slot!=e.slot||disk.ogg!=e.ogg||disk.twin!=e.twin||disk.content!=e.content)return 4;
        }
        if(verify){
            b.publish();unsigned voices=0,quiet=0;float maxPeak=0;
            for(auto& row:persisted)if(row.second.slot<0){
                auto* wave=lookupWave(row.first);
                if(!wave||wave->path!=row.first||wave->length!=row.second.data.size()/tickSize)return 8;
                if(!persisted.count(row.second.twin)&&lookupWave(row.second.twin)!=wave)return 9;
            }
            for(int i=0;i<cueCount;i++)for(bool ogg:{false,true}){
                const auto& src=ogg?oggVoices[i]:localVoices[i];
                auto v=localVoice(i,ogg);
                if(!src.frames){
                    const auto& other=ogg?localVoices[i]:oggVoices[i];
                    if(v.frames!=other.frames||v.count!=other.count)return 12;
                    continue;
                }
                if(v.frames!=src.frames||v.count!=src.count)return 10;
                if(!v.count)continue;
                HapticFrame frame{};frame.enabled=true;
                frame.mixer.scene.add({1,i,100,0,ogg?oggMarker:0});
                WaveBus mixer;float block[480*4]{},peak=0;Settings defaults;
                for(unsigned j=0;j<v.count;j++){
                    frame.updated=frame.mixer.refreshed=3000+j*10;
                    mixer.render(block,480,frame,defaults,frame.updated);
                    if(j==0&&mixer.world.players[0].voice.frames!=src.frames)return 11;
                    for(unsigned k=0;k<480;k++){
                        float l=block[k*4+2],r=block[k*4+3];
                        if(!std::isfinite(l)||!std::isfinite(r)||block[k*4]||block[k*4+1])return 5;
                        peak=std::max({peak,fabsf(l),fabsf(r)});
                    }
                }
                if(peak>.92f)return 7;
                ++voices;if(peak<.00001f)++quiet;
                maxPeak=std::max(maxPeak,peak);
            }
            printf("rendered=%u quiet=%u peak=%.4f\n",voices,quiet,maxPeak);
            if(voices&&maxPeak==0)return 6;
        }
        return 0;
    }catch(...){
        fprintf(stderr,"banktool (--data directory | --roots list.txt) --cache-dir scratch [--game-dir game] [--verify] [--no-extra]\n");return 1;
    }
}
