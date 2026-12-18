// Build with -I pointing to the revision of the player under test.
// A hidden window exercises decoding and video processing without replacing the wallpaper.
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <video.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <chrono>
#include <filesystem>
#include <cstdio>

static double now(){
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
static double cpu(){
    FILETIME a,b,k,u;
    GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);
    auto value=[](FILETIME f){return f.dwHighDateTime*4294967296.+f.dwLowDateTime;};
    return (value(k)+value(u))*1e-7;
}
struct Counters {
    PDH_HQUERY query=nullptr;
    PDH_HCOUNTER engine=nullptr,shared=nullptr;
    std::wstring prefix=L"pid_"+std::to_wstring(GetCurrentProcessId())+L"_";
    Counters(){
        if(PdhOpenQueryW(nullptr,0,&query)!=ERROR_SUCCESS)return;
        PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&engine);
        PdhAddEnglishCounterW(query,L"\\GPU Process Memory(*)\\Shared Usage",0,&shared);
    }
    ~Counters(){if(query)PdhCloseQuery(query);}
    void sample(){if(query)PdhCollectQueryData(query);}
    double read(PDH_HCOUNTER counter,const wchar_t* filter){
        DWORD size=0,n=0;
        if(!counter || PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&n,nullptr)!=PDH_STATUS(PDH_MORE_DATA))return -1;
        std::vector<BYTE> data(size);
        auto entries=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(data.data());
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&n,entries)!=ERROR_SUCCESS)return -1;
        double result=-1;
        for(DWORD i=0;i<n;i++){
            auto& e=entries[i];
            if(!wcsncmp(e.szName,prefix.c_str(),prefix.size()) && wcsstr(e.szName,filter)
               && (e.FmtValue.CStatus==PDH_CSTATUS_VALID_DATA||e.FmtValue.CStatus==PDH_CSTATUS_NEW_DATA))
                result=std::max(result,e.FmtValue.doubleValue);
        }
        return result;
    }
};
int wmain(int argc,wchar_t** argv)try{
    if((argc!=4 && argc!=5) || _wtoi(argv[2])<1 || _wtoi(argv[3])<1){
        fprintf(stderr,"usage: bench_win.exe movie cap seconds [--covered]\n");return 2;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const int cap=_wtoi(argv[2]),duration=_wtoi(argv[3]);
    auto path=std::filesystem::path(argv[1]).u8string();
    HWND h=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,3840,2160,nullptr,nullptr,nullptr,nullptr);
    if(!h)throw std::runtime_error("create window");
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,2,TIMER_ALL_ACCESS);
    if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
    {
        Player p(h,cap);
        p.open(reinterpret_cast<const char*>(path.c_str()),true);
#ifndef BENCH_ORIGINAL
        p.dimmed=argc==5 && !wcscmp(argv[4],L"--covered");
#endif
        auto frames=(AVHWFramesContext*)p.r.frame->hw_frames_ctx->data;
        printf("source=%dx%d@%.3f output=%dx%d codec=%s layer=%d pool=%d b=%d intermediate=%d\n",
            p.r.frame->width,p.r.frame->height,p.r.fps,p.w,p.h,p.r.dec->codec->name,p.r.layers,
            frames->initial_pool_size,p.r.dec->has_b_frames,!!p.intermediate);
        Counters counters;
        auto run=[&](double end){
            while(now()<end){
                auto wait=p.tick(now());
                if(wait<=0)continue;
                LARGE_INTEGER due;
                due.QuadPart=-std::max<LONGLONG>(1,LONGLONG(std::min(.25,wait)*10000000));
                if(!timer||!SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))throw std::runtime_error("timer");
                WaitForSingleObject(timer,INFINITE);
            }
        };
        run(now()+1);
        counters.sample();
        unsigned first=p.number;
        auto kept=p.r.kept,count=p.r.count;
        double start=now(),before=cpu();
        run(start+duration);
        double elapsed=now()-start,used=cpu()-before;
        counters.sample();
        PROCESS_MEMORY_COUNTERS_EX mem{};
        GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&mem,sizeof(mem));
        printf("cap=%d seconds=%.3f submits/s=%.2f packets=%lld/%lld CPU=%.3f%% privateMiB=%.1f sharedGpuMiB=%.1f decode=%.2f process=%.2f 3D=%.2f\n",
            cap,elapsed,(p.number-first)/elapsed,(long long)(p.r.kept-kept),(long long)(p.r.count-count),
            100*used/elapsed/GetActiveProcessorCount(ALL_PROCESSOR_GROUPS),mem.PrivateUsage/1048576.,
            counters.read(counters.shared,L"")/1048576.,counters.read(counters.engine,L"engtype_VideoDecode"),
            counters.read(counters.engine,L"engtype_VideoProcessing"),counters.read(counters.engine,L"engtype_3D"));
    }
    CloseHandle(timer);DestroyWindow(h);return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
