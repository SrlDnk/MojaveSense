#pragma once
#include "waves.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <process.h>
#include <wrl/client.h>
#include <cwchar>
#ifdef small
#undef small
#endif
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")

namespace ms {
class Haptics {
    using Endpoint=Microsoft::WRL::ComPtr<IMMDevice>;
    SRWLOCK lock=SRWLOCK_INIT;
    HANDLE stop=nullptr,thread=nullptr;
    volatile LONG state=0,frames=0,error=0;
    HapticFrame frame{};
    Settings config{};
    bool edge=false;
    static HRESULT find(bool pro,Endpoint& result){
        Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
        if(FAILED(hr))return hr;
        Microsoft::WRL::ComPtr<IMMDeviceCollection> devices;
        hr=enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf());
        if(FAILED(hr))return hr;
        UINT n=0;
        if(FAILED(hr=devices->GetCount(&n)))return hr;
        // Exact USB hardware ID. Never select the Windows default endpoint by name.
        const PROPERTYKEY hardware={{0xb3f8fa53,0x0004,0x438e,{0x90,0x03,0x51,0xa4,0x6e,0x13,0x9b,0xfc}},2};
        for(UINT i=0;i<n;i++){
            Endpoint dev;
            Microsoft::WRL::ComPtr<IPropertyStore> props;
            if(FAILED(devices->Item(i,dev.GetAddressOf()))||FAILED(dev->OpenPropertyStore(STGM_READ,props.GetAddressOf())))continue;
            PROPVARIANT value{};
            bool match=false;
            if(SUCCEEDED(props->GetValue(hardware,&value))&&value.vt==VT_LPWSTR&&value.pwszVal){
                wchar_t id[512]{};wcsncpy_s(id,value.pwszVal,_TRUNCATE);_wcsupr_s(id);
                match=wcsstr(id,pro?L"USB\\VID_054C&PID_0DF2&MI_00\\":L"USB\\VID_054C&PID_0CE6&MI_00\\")!=nullptr;
            }
            PropVariantClear(&value);
            if(match){if(result)return HRESULT_FROM_WIN32(ERROR_DUP_NAME);result=dev;}
        }
        return result?S_OK:HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    HRESULT pump(HANDLE event) {
        Endpoint dev;HRESULT hr=find(edge,dev);if(FAILED(hr))return hr;
        Microsoft::WRL::ComPtr<IAudioClient> client;
        hr=dev->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(client.GetAddressOf()));
        if(FAILED(hr))return hr;
        WAVEFORMATEX* format=nullptr;
        if(FAILED(hr=client->GetMixFormat(&format)))return hr;
        // Reject stereo endpoints and effects that might downmix the rear samples.
        auto ext=reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format);
        const GUID flt={3,0,0x10,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
        bool valid=format->nSamplesPerSec==48000&&format->nChannels==4&&format->wBitsPerSample==32&&
            format->nBlockAlign==16&&format->wFormatTag==WAVE_FORMAT_EXTENSIBLE&&format->cbSize>=22&&
            ext->dwChannelMask==0x33&&IsEqualGUID(ext->SubFormat,flt);
        hr=valid?client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_NOPERSIST,
                                0,0,format,nullptr):AUDCLNT_E_UNSUPPORTED_FORMAT;
        CoTaskMemFree(format);if(FAILED(hr))return hr;
        if(FAILED(hr=client->SetEventHandle(event)))return hr;
        Microsoft::WRL::ComPtr<IAudioRenderClient> out;
        if(FAILED(hr=client->GetService(IID_PPV_ARGS(out.GetAddressOf()))))return hr;
        UINT32 capacity=0;
        if(FAILED(hr=client->GetBufferSize(&capacity)))return hr;
        if(capacity>9600||capacity<48)return AUDCLNT_E_BUFFER_SIZE_ERROR;
        BYTE* data=nullptr;
        if(FAILED(hr=out->GetBuffer(capacity,&data)))return hr;
        if(FAILED(hr=out->ReleaseBuffer(capacity,AUDCLNT_BUFFERFLAGS_SILENT)))return hr;
        if(FAILED(hr=client->Start()))return hr;
        InterlockedExchange(&state,1);
        WaveBus synth{};
        HANDLE events[]={stop,event};
        for(;;){
            DWORD wait=WaitForMultipleObjects(2,events,FALSE,500);
            if(wait==WAIT_OBJECT_0)break;
            if(wait!=WAIT_OBJECT_0+1){hr=HRESULT_FROM_WIN32(ERROR_TIMEOUT);break;}
            UINT32 pending=0;
            if(FAILED(hr=client->GetCurrentPadding(&pending)))break;
            if(pending>=capacity)continue;
            UINT32 n=capacity-pending;
            if(FAILED(hr=out->GetBuffer(n,&data)))break;
            AcquireSRWLockShared(&lock);HapticFrame snap=frame;Settings current=config;ReleaseSRWLockShared(&lock);
            bool active=synth.render(reinterpret_cast<float*>(data),n,snap,current,ticks());
            hr=out->ReleaseBuffer(n,active?0:AUDCLNT_BUFFERFLAGS_SILENT);
            if(FAILED(hr))break;
            if(active)InterlockedExchangeAdd(&frames,LONG(n));
        }
        InterlockedExchange(&state,0);client->Stop();client->Reset();return hr;
    }
    static unsigned __stdcall worker(void* ptr){
        auto& self=*static_cast<Haptics*>(ptr);
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(SUCCEEDED(hr)){
            HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(event){
                do{
                    hr=self.pump(event);
                    InterlockedExchange(&self.error,hr);
                    if(SUCCEEDED(hr))break;
                    InterlockedExchange(&self.state,-1);
                }while(WaitForSingleObject(self.stop,4000)==WAIT_TIMEOUT);
                CloseHandle(event);
            }else hr=HRESULT_FROM_WIN32(GetLastError());
            CoUninitialize();
        }
        InterlockedExchange(&self.error,hr);InterlockedExchange(&self.state,FAILED(hr)?-1:0);
        return 0;
    }
public:
    Haptics()=default;
    Haptics(const Haptics&)=delete;
    Haptics& operator=(const Haptics&)=delete;
    ~Haptics(){end();}
    bool ready()const{return state==1;}
    LONG count()const{return frames;}
    LONG result()const{return error;}
    void begin(bool bt,bool pro,const Settings& c){
        end();if(bt||!c.hd||!c.hdLevel||!c.rumble)return;
        config=c;edge=pro;frame={};frames=0;error=0;state=0;
        stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(stop)thread=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,worker,this,0,nullptr));
    }
    void configure(const Settings& c){
        AcquireSRWLockExclusive(&lock);config=c;ReleaseSRWLockExclusive(&lock);
    }
    void submit(const Mixer& mix,WORD low,WORD high,bool active){
        if(!thread)return;
        AcquireSRWLockExclusive(&lock);
        frame={mix,low,high,ticks(),active};ReleaseSRWLockExclusive(&lock);
    }
    void end(){
        if(thread){SetEvent(stop);WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
        if(stop){CloseHandle(stop);stop=nullptr;}
        state=0;
    }
};
}
