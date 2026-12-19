#pragma once
#include <atomic>
#include <future>
#include <thread>

// The render thread owns the HWND, decoder and DXGI context for their entire
// lifetime. A modal dialog on the panel thread must never hold up Present().
static thread_local Player* painting=nullptr;
static LRESULT CALLBACK wallpaperProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_NCHITTEST)return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        if(painting&&painting->wnd==h)painting->paint(dc);
        EndPaint(h,&ps);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}

class Playback {
    enum : unsigned { Paused=1, Reduced=2, Stop=4 };
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::thread thread;
    std::atomic<unsigned> flags{0};
    std::atomic<bool> ended{false};
    double last=0;
    void loop(Player& p){
        HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,2,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
        struct Timer { HANDLE h; ~Timer(){if(h)CloseHandle(h);} } guard{timer};
        HANDLE handles[]={wake,timer};
        bool paused=false;
        for(;;){
            MSG m;
            while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
                if(m.message==WM_QUIT)return;
                TranslateMessage(&m);DispatchMessageW(&m);
            }
            auto state=flags.load();
            if(state&Stop||!IsWindow(p.wnd))return;
            DWORD count=1,timeout=INFINITE;
            if(state&Paused)paused=true;
            else{
                if(paused){p.resume();paused=false;}
                p.dimmed=(state&Reduced)!=0;
                double wait=p.tick(clockNow());
#ifdef BREEZE_TESTING
                if(!p.ready&&p.d){
                    submissions.push_back(clockNow());
                    mediaTimes.push_back(p.last);
                }
#endif
                if(wait<=0)continue;
                wait=std::min(wait,.25);
                LARGE_INTEGER due;due.QuadPart=-std::max<LONGLONG>(1,LONGLONG(wait*10000000));
                if(timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))count=2;
                else timeout=DWORD(ceil(wait*1000));
            }
            if(MsgWaitForMultipleObjectsEx(count,handles,timeout,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED)
                throw std::runtime_error("Playback wait");
        }
    }
public:
    static constexpr UINT Finished=WM_APP+50;
    bool hardware=false,dimmed=false,missingDesktop=false;
    // Read these only after finished() or stop().
    bool compactPool=false;
    std::string failure;
#ifdef BREEZE_TESTING
    std::vector<double> submissions;
    std::vector<double> mediaTimes;
#endif
    Playback(){if(!wake)throw std::runtime_error("Playback event");}
    ~Playback(){stop();CloseHandle(wake);}
    void open(HWND panel,std::string file,int cap,double pos,bool soft,bool compact,
              bool (*createSurface)(HWND&)=attach){
        std::promise<void> opened;
        auto ready=opened.get_future();
        thread=std::thread([this,panel,file=std::move(file),cap,pos,soft,compact,createSurface,signal=std::move(opened)]()mutable{
            HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            HWND canvas=nullptr;
            std::unique_ptr<Player> renderer;
            bool started=false;
            try{
                if(!createSurface(canvas)){missingDesktop=true;throw std::runtime_error("Explorer");}
                auto start=[&](bool hw,bool reduced){
                    renderer.reset();
                    renderer=std::make_unique<Player>(canvas,hw?cap:std::min(rates::low,cap));
                    renderer->open(file.c_str(),hw,pos,reduced);
                };
                if(soft)start(false,false);
                else{
                    try{
                        if(compact){
                            try{start(true,true);}
                            catch(const std::exception&){start(true,false);}
                        }else start(true,false);
                    }catch(const std::exception&){start(false,false);}
                }
                hardware=renderer->d!=nullptr;
                painting=renderer.get();
                started=true;
                signal.set_value();
                loop(*renderer);
            }catch(const std::exception& e){
                if(!started)signal.set_exception(std::current_exception());
                else failure=e.what();
            }
            painting=nullptr;
            if(started){last=renderer->last;compactPool=renderer->r.compactPool;}
            renderer.reset();
            if(canvas&&IsWindow(canvas))DestroyWindow(canvas);
            if(SUCCEEDED(co))CoUninitialize();
            ended.store(true);
            if(started&&!(flags.load()&Stop))PostMessageW(panel,Finished,0,0);
        });
        ready.get();
    }
    void control(bool pause,bool reduce){
        dimmed=reduce&&hardware;
        unsigned next=(pause?Paused:0)|(dimmed?Reduced:0);
        if(flags.exchange(next)!=next)SetEvent(wake);
    }
    bool finished()const{return ended.load();}
    double stop(){
        if(thread.joinable()){
            flags.fetch_or(Stop);SetEvent(wake);thread.join();
        }
        return std::max(0.,last);
    }
};
