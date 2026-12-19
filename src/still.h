#pragma once
#include <shobjidl.h>
#include <utility>

namespace still {
static constexpr UINT Failed=WM_APP+52;

struct ShellString {
    PWSTR value=nullptr;
    ~ShellString(){CoTaskMemFree(value);}
};
struct Desktop {
    ComPtr<IDesktopWallpaper> api;
    S monitor;
    fs::path current;
    bool slideshow=false;
    bool read(){
        if(FAILED(CoCreateInstance(__uuidof(DesktopWallpaper),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&api))))return false;
        UINT count=0;
        if(FAILED(api->GetMonitorDevicePathCount(&count)))return false;
        for(UINT i=0;i<count;i++){
            ShellString id;RECT rect{};
            if(api->GetMonitorDevicePathAt(i,&id.value)!=S_OK||!id.value||
               api->GetMonitorRECT(id.value,&rect)!=S_OK||IsRectEmpty(&rect))continue;
            // The playback surface is on the primary display, whose origin is (0,0).
            if(rect.left||rect.top)continue;
            monitor=id.value;
            ShellString previous;
            if(FAILED(api->GetWallpaper(monitor.c_str(),&previous.value)))return false;
            current=previous.value?previous.value:L"";
            DESKTOP_SLIDESHOW_STATE state{};
            slideshow=SUCCEEDED(api->GetStatus(&state))&&(state&DSS_SLIDESHOW);
            return true;
        }
        return false;
    }
    bool set(const fs::path& path){
        return api->SetWallpaper(monitor.c_str(),path.c_str())==S_OK;
    }
};

// Unpaired movies (including downloads) need one still only. Never read
// back a playing D3D texture, or write anything to the user's movie folder.
static bool firstFrame(const fs::path& movie,const fs::path& dest){
    std::vector<BYTE> bgr;
    UINT w=0,h=0,stride=0;
    {
        Reader reader;reader.open(utf(movie.wstring()).c_str(),rates::low);
        if(!reader.next())return false;
        auto f=reader.frame;
        if(f->width<=0||f->height<=0||f->decode_error_flags)return false;
        double factor=std::min({1.,3840./f->width,2160./f->height});
        w=std::max(1,int(f->width*factor));h=std::max(1,int(f->height*factor));
        stride=(w*3+31)&~31u;
        bgr.resize(stride*h+64);
        std::unique_ptr<SwsContext,decltype(&sws_freeContext)> scaler(
            sws_getCachedContext(nullptr,f->width,f->height,AVPixelFormat(f->format),w,h,
                AV_PIX_FMT_BGR24,SWS_BILINEAR,nullptr,nullptr,nullptr),sws_freeContext);
        BYTE* planes[4]={bgr.data()};int lines[4]={int(stride)};
        if(!scaler||sws_scale(scaler.get(),f->data,f->linesize,0,f->height,planes,lines)!=int(h))return false;
    }
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    auto fmt=GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
        SUCCEEDED(factory->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromFilename(dest.c_str(),GENERIC_WRITE))&&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&enc))&&
        SUCCEEDED(enc->Initialize(stream.Get(),WICBitmapEncoderNoCache))&&
        SUCCEEDED(enc->CreateNewFrame(&frame,nullptr))&&SUCCEEDED(frame->Initialize(nullptr))&&
        SUCCEEDED(frame->SetSize(w,h))&&SUCCEEDED(frame->SetPixelFormat(&fmt))&&fmt==GUID_WICPixelFormat24bppBGR&&
        SUCCEEDED(frame->WritePixels(h,stride,h*stride,bgr.data()))&&
        SUCCEEDED(frame->Commit())&&SUCCEEDED(enc->Commit());
}

static bool samePath(const fs::path& a,const fs::path& b){
    return !_wcsicmp(a.c_str(),b.c_str());
}
static fs::path generated(const fs::path& movie,const fs::path& dir,const fs::path& active){
    posters::Stamp key{};
    if(!posters::identify(movie,key))return {};
    fs::create_directories(dir);
    fs::path target;
    for(auto name:{L"Frame-A.png",L"Frame-B.png"}){
        auto image=dir/name;
        auto meta=image;meta+=L".key";
        posters::Stamp previous{};
        if(std::ifstream(meta,std::ios::binary).read(reinterpret_cast<char*>(&previous),sizeof(previous))
            &&previous==key&&existsFile(image))return image;
        if(target.empty()&&!samePath(active,image))target=image;
    }
    // Only replace the inactive slot. A failed encode leaves the visible
    // desktop untouched and no partially written image is selected.
    if(target.empty())return {};
    wchar_t temporary[MAX_PATH]{};
    if(!GetTempFileNameW(dir.c_str(),L"bws",0,temporary))return {};
    const fs::path temp(temporary);
    struct PendingFile {
        const fs::path& path;
        ~PendingFile(){DeleteFileW(path.c_str());}
    } cleanup{temp};
    if(!firstFrame(movie,temp))return {};
    auto meta=target;meta+=L".key";
    std::ofstream out(meta,std::ios::binary|std::ios::trunc);
    if(!out||!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING))return {};
    out.write(reinterpret_cast<const char*>(&key),sizeof(key));
    return target;
}

struct Job {
    fs::path movie,cache;
    HWND panel=nullptr;
    unsigned id=0;
};
template<class Target>
static bool apply(const Job& job,Target& target,const std::atomic<unsigned>& latest){
    if(job.id!=latest)return true;
    auto image=posterFor(job.movie);
    if(image.empty())image=generated(job.movie,job.cache,target.current);
    if(image.empty())return false;
    if(job.id!=latest)return true;
    if(!target.slideshow&&samePath(image,target.current))return true;
    return target.set(image);
}

static bool sync(const Job& job,const std::atomic<unsigned>& latest){
    Desktop desktop;
    return desktop.read()&&apply(job,desktop,latest);
}

// At most one Windows thread-pool callback runs at once. New selections
// replace pending work, and normal shutdown drains the final selection.
class Queue {
    using Handler=bool(*)(const Job&,const std::atomic<unsigned>&);
    Handler handler;
    PTP_WORK work=nullptr;
    std::mutex gate;
    std::atomic<unsigned> latest{0};
    Job pending;
    bool running=false;
    void run(){
        HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        for(;;){
            Job job;
            {
                std::lock_guard lock(gate);
                if(!pending.id){running=false;break;}
                job=std::exchange(pending,Job{});
            }
            bool ok=false;
            try{if(SUCCEEDED(co))ok=handler(job,latest);}catch(...){}
            if(!ok&&job.panel&&job.id==latest)PostMessageW(job.panel,Failed,job.id,0);
        }
        if(SUCCEEDED(co))CoUninitialize();
    }
    static void CALLBACK invoke(PTP_CALLBACK_INSTANCE,void* context,PTP_WORK){
        static_cast<Queue*>(context)->run();
    }
public:
    explicit Queue(Handler fn=sync):handler(fn){}
    ~Queue(){finish();}
    bool submit(HWND panel,const fs::path& movie,const fs::path& cache){
        Job job{fs::absolute(movie),cache,panel};
        std::lock_guard lock(gate);
        if(!work)work=CreateThreadpoolWork(invoke,this,nullptr);
        if(!work)return false;
        job.id=++latest;pending=std::move(job);
        if(!running){running=true;SubmitThreadpoolWork(work);}
        return true;
    }
    bool current(unsigned id)const{return id==latest;}
    void finish(){
        if(work){
            WaitForThreadpoolWorkCallbacks(work,FALSE);
            CloseThreadpoolWork(work);work=nullptr;
        }
    }
};
static Queue queue;
}
