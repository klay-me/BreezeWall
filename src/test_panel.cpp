// No Explorer attachment, settings writes or tray registration. The optional
// --online switch loads the first six previews into the isolated cache.
// --downloads adds four capped 1 MiB range requests and another page turn.
// Compile as a console program, then pass a MOV and an isolated cache directory.
#define BREEZE_TESTING
#define BREEZE_NETWORK_TEST
#include "main.cpp"
#include <cassert>
#include <cstdio>

static bool testSurface(HWND& window){
    window=CreateWindowExW(0,surfaceClass,L"",WS_POPUP,0,0,3840,2160,
                           nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    return window!=nullptr;
}
static bool childSurface(HWND& window){
    auto instance=GetModuleHandleW(nullptr);
    auto host=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,3840,2160,nullptr,nullptr,instance,nullptr);
    if(!host)return false;
    window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_LAYERED,
        surfaceClass,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,0,0,3840,2160,host,nullptr,instance,nullptr);
    if(!window||!SetLayeredWindowAttributes(window,0,255,LWA_ALPHA))
        throw std::runtime_error("Layered child: "+std::to_string(GetLastError()));
    ShowWindow(window,SW_SHOWNOACTIVATE);
    return true;
}
static int loaded(){
    int n=0;
    for(auto& slot:posters::slots)if(slot.bitmap)++n;
    return n;
}
static std::atomic<int> transferring{},successes{};
static std::atomic<bool> overlap{};
static online::Result probe(apple::Session& session,online::Transfer& task){
    using namespace online;
    int n=++transferring;assert(n<=2);
    if(n==2)overlap=true;
    int id=task.id;
    auto clip=downloads/(std::to_wstring(id)+L".probe");
    auto result=receive(clip,1048576,false,0,[&](Sink& sink){
        long status=0;
        auto code=session.get(catalog[id].video,sink,status,"0-1048575");
        printf("probe=%d curl=%d HTTP=%ld bytes=%llu\n",id,int(code),status,sink.total);
        return response(code,status,206);
    },&task);
    if(result==Ok){
        assert(matches(clip,1048576)&&task.percent==100);
        fs::remove(clip);++successes;
    }
    --transferring;
    return result;
}
static void pump(HDC dc,int ms,bool untilLoaded=false){
    double end=clockNow()+ms*.001;
    do{
        MSG m;
        while(PeekMessageW(&m,mainWin,online::IMAGE,online::PROGRESS,PM_REMOVE))
            panelProc(mainWin,m.message,m.wParam,m.lParam);
        while(PeekMessageW(&m,mainWin,posters::Ready,posters::Ready,PM_REMOVE))
            panelProc(mainWin,m.message,m.wParam,m.lParam);
        RECT rc;
        if(GetUpdateRect(mainWin,&rc,FALSE)){
            ValidateRect(mainWin,nullptr);gallery(dc,rc);GdiFlush();
        }
        if(untilLoaded&&loaded()==std::min(6,itemCount()-page*6))return;
        Sleep(1);
    }while(clockNow()<end);
    assert(!untilLoaded);
}
struct Sample {int page;double start,end;};
static void stats(const char* label,const std::vector<double>& times,double begin,double end){
    std::vector<double> gaps;
    for(size_t i=1;i<times.size();i++){
        if(times[i]>=begin&&times[i-1]<end)gaps.push_back((times[i]-times[i-1])*1000);
    }
    assert(!gaps.empty());
    std::sort(gaps.begin(),gaps.end());
    int misses=int(gaps.end()-std::upper_bound(gaps.begin(),gaps.end(),33.34));
    printf("%s intervals=%zu p95_ms=%.2f max_ms=%.2f over_33ms=%d\n",
        label,gaps.size(),gaps[(gaps.size()-1)*95/100],gaps.back(),misses);
}
int wmain(int argc,wchar_t** argv)try{
    const bool transfers=argc==4&&!wcscmp(argv[3],L"--downloads");
    const bool live=transfers||(argc==4&&!wcscmp(argv[3],L"--online"));
    if(argc!=3&&!live){fprintf(stderr,"test_panel.exe movie cache_dir [--online|--downloads]\n");return 2;}
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    G::GdiplusStartupInput input;ULONG_PTR token=0;G::GdiplusStartup(&token,&input,nullptr);
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=wallpaperProc;wc.lpszClassName=surfaceClass;
    if(!RegisterClassW(&wc))throw std::runtime_error("register");
    ini=fs::path(argv[2])/L"test.ini";fs::create_directories(ini.parent_path());
    online::cache=ini.parent_path();online::downloads=online::cache/L"empty";
    current=argv[1];scan(current.parent_path());scale=1.5f;cap=60;
    assert(rates::saved(L"")==60&&rates::saved(L"15")==60&&rates::saved(L"invalid")==60);
    for(int i=0;i<4;i++){
        assert(hit(rateX+i*rateWidth+rateWidth/2,515)==20+i);
        assert(rates::saved(std::to_wstring((i+1)*30))==rates::options[i]);
    }
    if(list.size()<30)throw std::runtime_error("Need at least 30 movies with local posters");
    int w=int(WW*scale),h=int(HH*scale);
    mainWin=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
        GetSystemMetrics(SM_XVIRTUALSCREEN)+GetSystemMetrics(SM_CXVIRTUALSCREEN)+100,0,
        w,h,nullptr,nullptr,instance,nullptr);
    if(!mainWin)throw std::runtime_error("test panel");
    HDC screen=GetDC(nullptr);HDC dc=CreateCompatibleDC(screen);
    auto dest=CreateCompatibleBitmap(screen,w,h);
    auto prev=SelectObject(dc,dest);ReleaseDC(nullptr,screen);
    player=std::make_unique<Playback>();
    player->open(mainWin,utf(current.wstring()),cap,0,false,true,testSurface);
    assert(player->hardware);
    Sleep(800);
    double base=clockNow();Sleep(1000);
    std::vector<Sample> samples;
    double begin=clockNow();
    ShowWindow(mainWin,SW_SHOWNOACTIVATE);
    for(int target:{0,1,2,1,0}){
        double t=clockNow();
        if(target==page)loadPage();else turnPage(target-page);
        gallery(dc,{0,0,w,h});GdiFlush();ValidateRect(mainWin,nullptr);
        double first=clockNow();
        pump(dc,15000,true);
        auto complete=clockNow();
        printf("page=%d first_ms=%.1f complete_ms=%.1f source=%d memory=%d disk=%d\n",
            page+1,(first-t)*1000,(complete-t)*1000,posters::decodes.load(),posters::memoryHits.load(),posters::diskHits.load());
        fflush(stdout);
        pump(dc,150);
        samples.push_back({target,t,clockNow()});
    }
    auto rapid=clockNow();
    for(int i=0;i<24;i++){
        turnPage((i/4)%2?-1:1);
        pump(dc,28);
    }
    turnPage(-page);pump(dc,12000,true);
    // A late result from a skipped page must not replace any visible tile.
    std::array<posters::Image,6> expected;
    for(int i=0;i<6;i++)expected[i]=posters::slots[i].pixels;
    auto closed=clockNow();
    ShowWindow(mainWin,SW_HIDE);clearImages(true);
    assert(!loaded());Sleep(120);
    ShowWindow(mainWin,SW_SHOWNOACTIVATE);loadPage();pump(dc,12000,true);
    for(int i=0;i<6;i++)assert(*expected[i]==*posters::slots[i].pixels);
    auto onlineStart=clockNow(),onlineEnd=onlineStart,transferEnd=onlineStart;
    if(live){
        online::browsing=true;online::rows={0,1,2,3,4,5};
        loadPage();pump(dc,60000,true);
        onlineEnd=clockNow();
        printf("Online slots=%d loaded in %.0f ms\n",loaded(),(onlineEnd-onlineStart)*1000);
        if(transfers){
            auto original=list;
            online::queue.setTestFetch(probe);
            for(int id:{0,4,1,5})assert(online::queue.add(id));
            online::queue.forgetChoice(); // Never play probe data or change the desktop.
            assert(online::queue.running()==2&&online::queue.waiting()==2);
            assert(hit(650,123)==34&&taskLabel(1)==L"等待下载");
            online::rows={0,1,2,3,4,5,6,7,8,9,10,11};
            refresh();pump(dc,50);turnPage(1);pump(dc,130);turnPage(-1);
            while(!online::queue.empty()&&clockNow()-onlineEnd<60)pump(dc,15);
            transferEnd=clockNow();
            printf("Concurrent probes=%d overlap=%d elapsed=%.0f ms\n",successes.load(),int(overlap.load()),(transferEnd-onlineEnd)*1000);
            fflush(stdout);
            assert(online::queue.empty()&&successes==4&&overlap&&hit(650,123)!=34);
            list=std::move(original);online::available.fill({});infoLine.clear();
        }
        online::browsing=false;online::finish();loadPage();pump(dc,12000,true);
    }
    auto blocked=clockNow();
    Sleep(1000); // modal UI with no message pump
    auto end=clockNow();
    Sleep(150); // keep the requested pause outside the last measured interval
    player->control(true,false);Sleep(140);
    auto paused=clockNow();Sleep(240);auto resumed=clockNow();
    player->control(false,false);Sleep(500);
    player->control(false,true);Sleep(500);
    player->control(false,false);Sleep(300);
    assert(!player->finished());
    player->stop();
    auto& times=player->submissions;
    assert(!times.empty()&&times.back()>resumed+.9);
    for(double t:times)assert(t<paused||t>resumed);
    stats("baseline",times,base,begin);
    stats("open_pages",times,begin,rapid);
    for(auto& s:samples)stats(("page_"+std::to_string(s.page+1)).c_str(),times,s.start,s.end);
    stats("fast_scroll",times,rapid,closed);
    stats("reopen",times,closed,onlineStart);
    if(live)stats("online_previews",times,onlineStart,onlineEnd);
    if(transfers)stats("parallel_downloads",times,onlineEnd,transferEnd);
    stats("modal",times,blocked,end);
    printf("source=%d memory=%d disk=%d pause/resume OK\n",
        posters::decodes.load(),posters::memoryHits.load(),posters::diskHits.load());
    release();
    // The same rounded card must be drawn at the same coordinates in a partial repaint.
    const int px=int(scale*355),py=int(scale*395);
    gallery(dc,{0,0,w,h});
    const auto color=GetPixel(dc,px,py);
    SetPixel(dc,px,py,color^0xffffff);
    gallery(dc,{380,460,730,717});
    assert(GetPixel(dc,px,py)==color);
    for(int p=1;p*6<itemCount();p++){turnPage(1);pump(dc,10000,true);}
    printf("library=%d source=%d memory=%d disk=%d partial redraw OK\n",
        itemCount(),posters::decodes.load(),posters::memoryHits.load(),posters::diskHits.load());
    turnPage(-page);clearImages(true);
    posters::worker.finish();
    {
        Playback child;
        child.open(mainWin,utf(current.wstring()),60,0,false,true,childSurface);
        Sleep(600);child.stop();
        assert(child.hardware&&child.submissions.size()>10&&child.failure.empty());
        printf("layered child submissions=%zu stop OK\n",child.submissions.size());
    }
    {
        Playback unavailable;
        try{
            unavailable.open(mainWin,"",60,0,false,true,[](HWND&){return false;});
            assert(false);
        }catch(const std::runtime_error&){assert(unavailable.missingDesktop);}
        unavailable.stop();
    }
    DestroyWindow(mainWin);SelectObject(dc,prev);DeleteObject(dest);DeleteDC(dc);
    G::GdiplusShutdown(token);CoUninitialize();return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
