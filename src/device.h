#pragma once
#include "effects.h"
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
}
#pragma comment(lib,"hid.lib")
#pragma comment(lib,"setupapi.lib")

namespace ms {
// One owner per device. Overlapped reads let us service feedback even when idle.
class Device {
    HANDLE file=INVALID_HANDLE_VALUE;
    OVERLAPPED rx{}, tx{};
    DWORD inputSize=0, outputSize=0;
    Byte incoming[128]{}, seq=0;
    bool pending=false;
    static void cancel(HANDLE h,OVERLAPPED& op) {
        CancelIoEx(h,&op);
        DWORD ignored=0;
        GetOverlappedResult(h,&op,&ignored,TRUE);
    }
public:
    bool bt=false,edge=false;
    DWORD error=0;
    Device() {
        rx.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        tx.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    }
    Device(const Device&)=delete;
    Device& operator=(const Device&)=delete;
    ~Device(){ close(); if(rx.hEvent) CloseHandle(rx.hEvent); if(tx.hEvent) CloseHandle(tx.hEvent); }
    bool open() {
        close();
        error=0;
        if(!rx.hEvent||!tx.hEvent){error=ERROR_NOT_ENOUGH_MEMORY;return false;}
        GUID hid; HidD_GetHidGuid(&hid);
        HDEVINFO devices=SetupDiGetClassDevsW(&hid,nullptr,nullptr,DIGCF_DEVICEINTERFACE|DIGCF_PRESENT);
        if(devices==INVALID_HANDLE_VALUE){ error=GetLastError(); return false; }
        SP_DEVICE_INTERFACE_DATA iface{}; iface.cbSize=sizeof(iface);
        for(DWORD i=0;SetupDiEnumDeviceInterfaces(devices,nullptr,&hid,i,&iface);i++) {
            alignas(void*) BYTE storage[4096]{};
            auto path=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage);
            path->cbSize=sizeof(*path);
            if(!SetupDiGetDeviceInterfaceDetailW(devices,&iface,path,sizeof(storage),nullptr,nullptr))continue;
            // Windows encodes the BT vendor as VID&0002054C, and USB as VID_054C.
            wchar_t name[2048]{};
            wcsncpy_s(name,path->DevicePath,_TRUNCATE); _wcslwr_s(name);
            if(!wcsstr(name,L"054c") || (!wcsstr(name,L"0ce6") && !wcsstr(name,L"0df2")))continue;
            HANDLE h=CreateFileW(path->DevicePath,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
            if(h==INVALID_HANDLE_VALUE){error=GetLastError();continue;}
            HIDD_ATTRIBUTES attr{}; attr.Size=sizeof(attr);
            PHIDP_PREPARSED_DATA prep=nullptr; HIDP_CAPS caps{};
            bool match=HidD_GetAttributes(h,&attr) && attr.VendorID==0x054c &&
                (attr.ProductID==0x0ce6 || attr.ProductID==0x0df2) && HidD_GetPreparsedData(h,&prep)
                && HidP_GetCaps(prep,&caps)==HIDP_STATUS_SUCCESS &&
                caps.UsagePage==1 && caps.Usage==5;
            if(prep) HidD_FreePreparsedData(prep);
            if(!match){CloseHandle(h);continue;}
            inputSize=caps.InputReportByteLength; outputSize=caps.OutputReportByteLength;
            bt=(inputSize==78);
            // Windows reports the longest Bluetooth report here, which is not the one we send.
            if((bt && (outputSize<78 || outputSize>1024)) || (!bt && (inputSize!=64 || outputSize<48 || outputSize>64))) {
                error=ERROR_BAD_LENGTH; CloseHandle(h); continue;
            }
            edge=attr.ProductID==0x0df2;
            file=h; seq=0; error=0;
            break;
        }
        SetupDiDestroyDeviceInfoList(devices);
        return isOpen();
    }
    bool isOpen() const { return file!=INVALID_HANDLE_VALUE; }
    void close() {
        if(!isOpen())return;
        if(pending){cancel(file,rx);pending=false;}
        CloseHandle(file); file=INVALID_HANDLE_VALUE;
    }
    // Returns 1 for a fresh report, 0 on timeout/unknown report, -1 if disconnected.
    int read(Input& input,DWORD timeout) {
        DWORD n=0;
        if(!isOpen()) return -1;
        if(!pending) {
            ResetEvent(rx.hEvent);
            if(ReadFile(file,incoming,inputSize,&n,&rx))
                return decode(incoming,n,bt,input)?1:0;
            error=GetLastError();
            if(error!=ERROR_IO_PENDING) return -1;
            error=0; pending=true;
        }
        DWORD waited=WaitForSingleObject(rx.hEvent,timeout);
        if(waited==WAIT_TIMEOUT) return 0;
        if(waited!=WAIT_OBJECT_0){ error=GetLastError();return -1; }
        pending=false;
        if(!GetOverlappedResult(file,&rx,&n,FALSE)){error=GetLastError();return -1;}
        return decode(incoming,n,bt,input)?1:0;
    }
    bool write(const Response& output) {
        if(!isOpen()) return false;
        Byte buf[1024];
        DWORD n=packet(buf,outputSize,bt,seq++,output), done=0;
        if(!n){error=ERROR_INVALID_PARAMETER;return false;}
        ResetEvent(tx.hEvent);
        if(!WriteFile(file,buf,n,&done,&tx)) {
            error=GetLastError();
            if(error!=ERROR_IO_PENDING)return false;
            if(WaitForSingleObject(tx.hEvent,75)!=WAIT_OBJECT_0) {
                cancel(file,tx);error=ERROR_TIMEOUT;return false;
            }
            if(!GetOverlappedResult(file,&tx,&done,FALSE)){error=GetLastError();return false;}
        }
        error=(done==n?ERROR_SUCCESS:ERROR_WRITE_FAULT);
        return done==n;
    }
};
}
