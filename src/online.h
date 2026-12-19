#pragma once
#include "apple_http.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <array>
#include <deque>
#include "catalog.h"
#include "downloads.h"
#include <random>

namespace online {
static constexpr UINT IMAGE=WM_APP+40, COMPLETE=WM_APP+41, PROGRESS=WM_APP+42;
static fs::path cache,downloads;
static std::array<fs::path,count> available;
static std::array<bool,count> stars{};
static std::vector<int> rows;
static int category=0,sortBy=0;
static bool browsing=false;
static std::atomic<bool> stop{false};
static std::thread previews;
static std::mutex gate;
static std::condition_variable wake;
static std::deque<int> requested;
static std::atomic<unsigned> generation{0};
static S search;
static HWND edit=nullptr;
static HFONT editFont=nullptr;
static fs::path dest(int i){auto& a=catalog[i];return downloads/(S(a.title)+L" - "+a.id+L".mov");}
static fs::path thumb(int i){return cache/(S(catalog[i].id)+L".png");}
static bool matches(const fs::path& p,uint64_t size){
    std::error_code ec;return fs::file_size(p,ec)==size&&!ec;
}
static void init(){
    cache=ini.parent_path()/L"Thumbnails";
    wchar_t dir[MAX_PATH]{};
    downloads=SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_MYVIDEO,nullptr,SHGFP_TYPE_CURRENT,dir))&&dir[0]?
        fs::path(dir)/L"BreezeWall":ini.parent_path()/L"Videos";
    auto fav=get(L"Favorites");
    for(int i=0;i<count;i++)stars[i]=fav.find(catalog[i].id)!=S::npos;
}
static void favorite(int i){
    stars[i]=!stars[i];S s;
    for(int j=0;j<count;j++)if(stars[j])s+=S(catalog[j].id)+L",";
    save(L"Favorites",s);
}
static int matchLocal(const fs::path& p){
    std::error_code ec;auto bytes=fs::file_size(p,ec);if(ec)return -1;
    return identify(p.stem().wstring(),bytes);
}
static void index(const std::vector<fs::path>& files){
    available.fill({});
    for(auto& p:files){int i=matchLocal(p);if(i>=0)available[i]=p;}
    for(int i=0;i<count;i++)if(available[i].empty()&&matches(dest(i),catalog[i].size))available[i]=dest(i);
}
static void filter(){rows=selectRows(category,sortBy,search,stars,available);}
struct Sink {
    HANDLE file;
    uint64_t expected;
    bool picture;
    unsigned epoch;
    Transfer* task=nullptr;
    uint64_t total=0;
    Result error=Ok;
    unsigned char signature[12]{};
    int last=-1;
    bool cancelled()const{
        return stop.load()||(picture?generation.load()!=epoch:task&&task->cancel.load());
    }
    size_t write(const char* data,size_t n){
        if(cancelled()){error=Cancelled;return 0;}
        if(n>expected-total){error=Invalid;return 0;}
        if(total<sizeof(signature)){
            memcpy(signature+total,data,std::min<size_t>(n,sizeof(signature)-total));
            if(total+n>=sizeof(signature)&&(picture?memcmp(signature,"\x89PNG\r\n\x1a\n",8):memcmp(signature+4,"ftyp",4))){
                error=Invalid;return 0;
            }
        }
        DWORD written=0;
        if(!WriteFile(file,data,DWORD(n),&written,nullptr)||written!=n){error=Disk;return 0;}
        total+=n;
        if(task){
            int pct=int(total*100/expected);
            if(pct!=last){
                task->percent=last=pct;
                if(mainWin)PostMessageW(mainWin,PROGRESS,task->id,0);
            }
        }
        return n;
    }
};

// Stream to a sibling file. The final name is never visible mid-transfer.
template<class Send>
static Result receive(const fs::path& finalPath,uint64_t expected,bool picture,unsigned epoch,Send transfer,Transfer* task=nullptr){
    Sink sink{INVALID_HANDLE_VALUE,expected,picture,epoch,task};
    if(sink.cancelled())return Cancelled;
    if(matches(finalPath,expected))return Ok;
    std::error_code ec;
    fs::create_directories(finalPath.parent_path(),ec);
    if(ec)return Disk;
    if(!picture&&fs::exists(finalPath,ec))return Busy;
    auto space=fs::space(finalPath.parent_path(),ec);
    if(!ec&&space.available<expected+16*1024*1024)return NoSpace;
    struct Partial {
        fs::path path;
        HANDLE file;
        ~Partial(){
            if(file!=INVALID_HANDLE_VALUE){CloseHandle(file);DeleteFileW(path.c_str());}
        }
    } part{finalPath.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".part",INVALID_HANDLE_VALUE};
    part.file=CreateFileW(part.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(part.file==INVALID_HANDLE_VALUE)return Disk;
    sink.file=part.file;
    auto result=transfer(sink);
    if(sink.cancelled())return Cancelled;
    if(sink.error!=Ok)return sink.error;
    if(result!=Ok)return result;
    if(sink.total!=expected||sink.total<sizeof(sink.signature))return Invalid;
    if(!picture&&!FlushFileBuffers(part.file))return Disk;
    if(sink.cancelled())return Cancelled;
    CloseHandle(part.file);part.file=INVALID_HANDLE_VALUE;
    // Only a broken thumbnail cache entry may be replaced, never a user's movie.
    if(!MoveFileExW(part.path.c_str(),finalPath.c_str(),picture?MOVEFILE_REPLACE_EXISTING:0)){
        DeleteFileW(part.path.c_str());return Disk;
    }
    return Ok;
}
static Result response(CURLcode result,long status,long wanted=200){
    if(result==CURLE_PEER_FAILED_VERIFICATION||result==CURLE_SSL_CACERT_BADFILE||
       result==CURLE_SSL_ISSUER_ERROR)return Certificate;
    if(result==CURLE_FILESIZE_EXCEEDED)return Invalid;
    return result==CURLE_OK&&status==wanted?Ok:Network;
}
static Result fetch(apple::Session& session,int id,bool picture,unsigned epoch=0,Transfer* task=nullptr){
    auto& a=catalog[id];
    return receive(picture?thumb(id):dest(id),picture?a.pngSize:a.size,picture,epoch,[&](Sink& sink){
        long status=0;
        auto result=session.get(picture?a.image:a.video,sink,status);
        return response(result,status);
    },task);
}
static DownloadQueue queue([](apple::Session& session,Transfer& task){
    return fetch(session,task.id,false,0,&task);
},[](int id,Result result){
    if(!stop)PostMessageW(mainWin,COMPLETE,id,result);
});
static void clearRequests(){
    std::lock_guard<std::mutex> lock(gate);
    ++generation;requested.clear();
}
template<class HasPoster>
static void requestPage(int page,HasPoster hasPoster){
    clearRequests();
    if(!browsing||stop)return;
    std::deque<int> pending;
    for(int j=page*6;j<std::min(int(rows.size()),page*6+6);j++){
        auto i=rows[j];
        if(!hasPoster(available[i])&&!matches(thumb(i),catalog[i].pngSize))pending.push_back(i);
    }
    if(pending.empty())return;
    if(!previews.joinable())previews=std::thread([]{
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        apple::Session session;
        for(;;){
            std::unique_lock<std::mutex> lock(gate);
            if(requested.empty()){
                lock.unlock();session.close();lock.lock();
                wake.wait(lock,[]{return stop||!requested.empty();});
            }
            if(stop)return;
            int id=requested.front();requested.pop_front();unsigned gen=generation;
            lock.unlock();
            Result result=Network;
            try{result=fetch(session,id,true,gen);}catch(...){}
            if(!stop&&gen==generation)PostMessageW(mainWin,IMAGE,id,result);
        }
    });
    std::lock_guard<std::mutex> lock(gate);
    requested.swap(pending);
    wake.notify_one();
}
static void finish(){
    stop=true;clearRequests();wake.notify_all();
    queue.finish();
    if(previews.joinable())previews.join();
    if(editFont)DeleteObject(editFont);
}
}
