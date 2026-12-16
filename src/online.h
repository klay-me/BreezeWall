#pragma once
#include <winhttp.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <array>
#include <deque>
#include "catalog.h"
#include <random>

namespace online {
static constexpr UINT IMAGE=WM_APP+40, COMPLETE=WM_APP+41, PROGRESS=WM_APP+42;
static fs::path cache,downloads;
static std::array<fs::path,count> available;
static std::array<bool,count> stars{};
static std::vector<int> rows;
static int category=0,sortBy=0,active=-1;
static bool browsing=false,applyWhenDone=false;
static std::atomic<int> progress{0};
static std::atomic<bool> stop{false},cancel{false};
static std::thread previews,download;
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
struct Http {
    HINTERNET h;
    Http(HINTERNET h):h(h){}
    Http(const Http&)=delete;
    ~Http(){if(h)WinHttpCloseHandle(h);}
    operator HINTERNET()const{return h;}
};
enum Result{Ok,Cancelled,NoSpace,Network,Invalid,Disk,Busy};
static Result fetch(int id,bool picture,unsigned epoch=0){
    auto& a=catalog[id];
    auto finalPath=picture?thumb(id):dest(id);
    auto expected=picture?a.pngSize:a.size;
    auto quit=[&](){return stop.load()||(picture?generation.load()!=epoch:cancel.load());};
    if(quit())return Cancelled;
    if(matches(finalPath,expected))return Ok;
    std::error_code ec;
    fs::create_directories(finalPath.parent_path(),ec);
    if(ec)return Disk;
    if(fs::exists(finalPath,ec))return Busy;
    auto space=fs::space(finalPath.parent_path(),ec);
    if(!ec&&space.available<expected+16*1024*1024)return NoSpace;
    Http session(WinHttpOpen(L"BreezeWall/1.1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0));
    if(!session.h)return Network;
    WinHttpSetTimeouts(session,5000,7000,7000,12000);
    Http connection(WinHttpConnect(session,L"sylvan.apple.com",INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection.h)return Network;
    Http request(WinHttpOpenRequest(connection,L"GET",picture?a.image:a.video,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE));
    if(!request.h)return Network;
    DWORD flags=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES;
    if(!WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags)))return Network;
    if(!WinHttpSendRequest(request,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(request,nullptr))return Network;
    DWORD code=0,sz=sizeof(code);
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&sz,nullptr)||code!=200)return Network;
    wchar_t len[48]{};sz=sizeof(len);
    if(WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH,nullptr,len,&sz,nullptr)&&_wcstoui64(len,nullptr,10)!=expected)return Invalid;
    if(quit())return Cancelled;
    // Never overwrite an existing video. Publish the result only after a complete download.
    struct Partial {
        fs::path path; HANDLE file=INVALID_HANDLE_VALUE;
        ~Partial(){if(file!=INVALID_HANDLE_VALUE){CloseHandle(file);DeleteFileW(path.c_str());}}
    } part{finalPath.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".part"};
    std::vector<unsigned char> buf(128*1024);
    part.file=CreateFileW(part.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(part.file==INVALID_HANDLE_VALUE)return Disk;
    uint64_t total=0;int last=-1;unsigned char signature[12]{};
    while(!quit()){
        DWORD n=0;
        if(!WinHttpReadData(request,buf.data(),DWORD(buf.size()),&n))return Network;
        if(!n)break;
        if(total+n>expected)return Invalid;
        if(total<12)memcpy(signature+total,buf.data(),std::min<uint64_t>(n,12-total));
        DWORD written=0;
        if(!WriteFile(part.file,buf.data(),n,&written,nullptr)||written!=n)return Disk;
        total+=n;
        if(!picture){
            int pct=int(total*100/expected);
            if(pct!=last){progress=last=pct;PostMessageW(mainWin,PROGRESS,0,0);}
        }
    }
    if(quit())return Cancelled;
    if(total!=expected||total<12)return Invalid;
    if(picture?memcmp(signature,"\x89PNG\r\n\x1a\n",8)!=0:memcmp(signature+4,"ftyp",4)!=0)return Invalid;
    if(!FlushFileBuffers(part.file))return Disk;
    CloseHandle(part.file);part.file=INVALID_HANDLE_VALUE;
    if(!MoveFileW(part.path.c_str(),finalPath.c_str())){DeleteFileW(part.path.c_str());return Disk;}
    return Ok;
}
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
        for(;;){
            std::unique_lock<std::mutex> lock(gate);
            wake.wait(lock,[]{return stop||!requested.empty();});
            if(stop)return;
            int id=requested.front();requested.pop_front();unsigned gen=generation;
            lock.unlock();
            Result result=Network;
            try{result=fetch(id,true,gen);}catch(...){}
            if(!stop&&gen==generation)PostMessageW(mainWin,IMAGE,id,result);
        }
    });
    std::lock_guard<std::mutex> lock(gate);
    requested.swap(pending);
    wake.notify_one();
}
static void start(int id){
    active=id;progress=0;cancel=false;applyWhenDone=true;
    download=std::thread([id]{
        Result result=Network;
        try{result=fetch(id,false);}catch(...){}
        if(!stop)PostMessageW(mainWin,COMPLETE,id,result);
    });
}
static void finish(){
    stop=true;cancel=true;clearRequests();wake.notify_all();
    if(previews.joinable())previews.join();
    if(download.joinable())download.join();
    if(editFont)DeleteObject(editFont);
}
}
