#pragma once
#include "effects.h"
namespace ms {
// Per-session diagnostic counters only. No controller history or save data.
constexpr wchar_t signalName[]=L"Local\\MojaveSense-Feedback-v32";
struct Status {
    LONG schema,connected,wireless,front,plugin,profile;
    LONG polls,rumble,outputs,errors,script;
    LONG audioReady,seen,filtered,sfx,shots,damage,weapon,activeMode;
    LONG hd,pcmFrames,quiet,lastCue,hdError,worldCount,worldVoices,family,lastWorld;
    LONG source,autoCount,dynamicWeapon;
};
inline Status snapshot(){
    Status s{};
    HANDLE shared=OpenFileMappingW(FILE_MAP_READ,FALSE,signalName);
    if(shared) {
        auto view=MapViewOfFile(shared,FILE_MAP_READ,0,0,sizeof(Status));
        if(view) {memcpy(&s,view,sizeof(s));UnmapViewOfFile(view);}
        CloseHandle(shared);
    }
    return s;
}
}
