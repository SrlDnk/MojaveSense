// Build-time tool. The input supplies only the HUD layout, never texture pixels.
#include "glyphs.h"
#include <filesystem>
#include <fstream>
namespace fs=std::filesystem;
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 2;
    try{
        fs::path file(argv[1]),out(argv[2]);
        atlas::Bytes layout;
        if(file.extension()==L".bsa"){
            FILE* f=nullptr;
            if(_wfopen_s(&f,argv[1],L"rb")||!f)return 3;
            try{layout=atlas::load(f);}catch(...){fclose(f);throw;}
            fclose(f);
        }else{
            std::ifstream input(file,std::ios::binary);
            if(!input||fs::file_size(file)>262144)return 4;
            layout.assign(std::istreambuf_iterator<char>(input),{});
        }
        auto files=glyphs::bundle();
        glyphs::mapButtons(layout,files);
        glyphs::addDecals(files);
        for(auto& f:files){
            auto dest=out/f.path;
            fs::create_directories(dest.parent_path());
            std::ofstream stream(dest,std::ios::binary);
            stream.write(reinterpret_cast<const char*>(f.bytes.data()),f.bytes.size());
            stream.close();
            if(!stream)return 5;
        }
    }catch(...){return 6;}
    return 0;
}
