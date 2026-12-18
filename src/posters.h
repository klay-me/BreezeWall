#pragma once
#include <wincodec.h>
#include <list>

namespace posters {
#ifdef BREEZE_TESTING
static std::atomic<int> decodes{},diskHits{},memoryHits{};
#endif
constexpr UINT Ready=WM_APP+51;
constexpr UINT width=448,height=252,stride=width*4,bytes=stride*height;
using Pixels=std::array<BYTE,bytes>;
using Image=std::shared_ptr<Pixels>;

struct Stamp {
    uint64_t path=0,modified=0,size=0;
    bool operator==(const Stamp&)const=default;
};
static bool identify(const fs::path& path,Stamp& key){
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(path.empty()||!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)
       ||(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    key.path=14695981039346656037ULL;
    for(wchar_t c:path.native())key.path=(key.path^c)*1099511628211ULL;
    key.modified=uint64_t(data.ftLastWriteTime.dwHighDateTime)<<32|data.ftLastWriteTime.dwLowDateTime;
    key.size=uint64_t(data.nFileSizeHigh)<<32|data.nFileSizeLow;
    return key.size!=0;
}

// A fixed-size index followed by up to 64 BGRA tiles. Slots are overwritten
// in place, without directory scans. Cache I/O is confined to the worker.
class Disk {
    struct Entry {Stamp key;uint64_t used=0;};
    std::array<Entry,64> index{};
    HANDLE file=INVALID_HANDLE_VALUE;
    uint64_t order=0;
    bool transfer(bool write,LONG offset,void* data,DWORD size){
        if(file==INVALID_HANDLE_VALUE||SetFilePointer(file,offset,nullptr,FILE_BEGIN)==INVALID_SET_FILE_POINTER)return false;
        DWORD n=0;
        return (write?WriteFile(file,data,size,&n,nullptr):ReadFile(file,data,size,&n,nullptr))&&n==size;
    }
public:
    explicit Disk(const fs::path& path){
        file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(!transfer(false,0,index.data(),sizeof(index)))index={};
        for(auto& entry:index)order=std::max(order,entry.used);
    }
    ~Disk(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    Image read(Stamp key){
        for(size_t n=0;n<index.size();n++)if(index[n].key==key){
            auto img=std::make_shared_for_overwrite<Pixels>();
            if(transfer(false,LONG(sizeof(index)+n*bytes),img->data(),bytes)){
                index[n].used=++order;
                return img;
            }
            index[n]={};break;
        }
        return {};
    }
    void write(Stamp key,const Image& img){
        if(file==INVALID_HANDLE_VALUE)return;
        auto it=std::min_element(index.begin(),index.end(),[](auto& a,auto& b){return a.used<b.used;});
        const LONG n=LONG(it-index.begin()),offset=n*sizeof(Entry);
        // Invalidate before reusing a slot so an interrupted write is a miss.
        *it={};
        if(!transfer(true,offset,&*it,sizeof(Entry))||
           !transfer(true,LONG(sizeof(index)+n*bytes),img->data(),bytes))return;
        *it={key,++order};
        transfer(true,offset,&*it,sizeof(Entry));
    }
};

class Cache {
    ComPtr<IWICImagingFactory> factory;
    Disk disk;
    struct Tile {Stamp key;Image pixels;};
    std::list<Tile> recent;
    Image decode(const fs::path& file){
        if(!factory)return {};
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> small;
        ComPtr<IWICFormatConverter> convert;
        UINT w=0,h=0;
        if(FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))||
           FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h))||!w||!h||
           FAILED(factory->CreateBitmapScaler(&small))||
           FAILED(small->Initialize(frame.Get(),width,height,WICBitmapInterpolationModeFant))||
           FAILED(factory->CreateFormatConverter(&convert))||
           FAILED(convert->Initialize(small.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
                                     nullptr,0,WICBitmapPaletteTypeCustom)))return {};
        auto pixels=std::make_shared_for_overwrite<Pixels>();
        if(FAILED(convert->CopyPixels(nullptr,stride,bytes,pixels->data())))return {};
        return pixels;
    }
public:
    explicit Cache(const fs::path& file):disk(file){
        CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
    }
    void clear(){recent.clear();}
    Image get(const fs::path& movie,int id){
        auto file=posterFor(movie);
        Stamp key;
        if(!identify(file,key)){
            if(id<0&&!movie.empty())id=online::matchLocal(movie);
            if(id<0)return {};
            file=online::thumb(id);
            if(!identify(file,key))return {};
        }
        for(auto it=recent.begin();it!=recent.end();++it){
            if(it->key==key){
#ifdef BREEZE_TESTING
                ++memoryHits;
#endif
                recent.splice(recent.begin(),recent,it);
                return recent.front().pixels;
            }
        }
        auto pixels=disk.read(key);
#ifdef BREEZE_TESTING
        if(pixels)++diskHits;else ++decodes;
#endif
        if(!pixels){
            pixels=decode(file);
            Stamp check;
            if(!pixels||!identify(file,check)||check!=key)return {};
            disk.write(key,pixels);
        }
        recent.push_front({key,pixels});
        if(recent.size()>12)recent.pop_back();
        return pixels;
    }
};

class Worker {
    struct Job {int slot,id;fs::path movie;unsigned generation;};
    std::array<Image,6> completed{};
    std::deque<Job> pending;
    std::thread thread;
    std::mutex gate;
    std::condition_variable wake;
    unsigned generation=0;
    bool stopping=false,discard=false;
    void run(HWND panel,const fs::path& path){
        HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        {
            Cache cache(path);
            for(;;){
                std::unique_lock lock(gate);
                wake.wait(lock,[&]{return stopping||discard||!pending.empty();});
                if(stopping)break;
                if(discard){discard=false;lock.unlock();cache.clear();continue;}
                auto job=std::move(pending.front());pending.pop_front();
                lock.unlock();
                Image img;
                try{img=cache.get(job.movie,job.id);}catch(...){}
                if(!img)continue;
                lock.lock();
                if(stopping||job.generation!=generation)continue;
                completed[job.slot]=std::move(img);
                lock.unlock();
                PostMessageW(panel,Ready,job.slot,job.generation);
            }
        }
        if(SUCCEEDED(co))CoUninitialize();
    }
public:
    ~Worker(){finish();}
    void reset(bool releaseMemory){
        std::lock_guard lock(gate);
        ++generation;pending.clear();completed={};
        if(releaseMemory){discard=true;wake.notify_one();}
    }
    void schedule(int slot,int id,const fs::path& movie){
        if(!thread.joinable())thread=std::thread(&Worker::run,this,mainWin,ini.parent_path()/L"PreviewCache-v1.bin");
        std::lock_guard lock(gate);
        std::erase_if(pending,[&](auto& job){return job.slot==slot;});
        pending.push_back({slot,id,movie,generation});wake.notify_one();
    }
    Image take(int slot,unsigned epoch){
        std::lock_guard lock(gate);
        if(epoch!=generation||slot<0||slot>=6)return {};
        return std::move(completed[slot]);
    }
    void finish(){
        {std::lock_guard lock(gate);stopping=true;pending.clear();completed={};}
        wake.notify_one();
        if(thread.joinable())thread.join();
    }
};
static Worker worker;
// GDI+ objects live entirely on the panel thread. The pixel allocation must
// remain alive until its non-owning Bitmap wrapper has been destroyed.
struct Slot {
    Image pixels;
    std::unique_ptr<G::Bitmap> bitmap;
    void set(Image image={}){
        bitmap.reset();pixels=std::move(image);
        if(pixels)bitmap=std::make_unique<G::Bitmap>(width,height,stride,PixelFormat32bppPARGB,pixels->data());
    }
};
static Slot slots[6];
}
