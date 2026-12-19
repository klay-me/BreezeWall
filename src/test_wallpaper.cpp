// Read-only shell query and mock writes. Never change the real system wallpaper.
#define BREEZE_TESTING
#include "main.cpp"
#include <cassert>
#include <cstdio>

struct MockDesktop {
    fs::path current;
    bool slideshow=false;
    int writes=0;
    bool set(const fs::path& p){
        assert(existsFile(p));
        current=p;++writes;return true;
    }
};
static std::promise<void> entered,proceed;
static MockDesktop mock;
static int calls=0;
static bool handle(const still::Job& job,const std::atomic<unsigned>& latest){
    if(++calls==1){entered.set_value();proceed.get_future().wait();}
    return still::apply(job,mock,latest);
}
static HWND surface=nullptr;
static bool childSurface(HWND& window){
    auto module=GetModuleHandleW(nullptr);
    auto parent=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,3840,2160,nullptr,nullptr,module,nullptr);
    if(!parent)return false;
    window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
        surfaceClass,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,0,0,3840,2160,parent,nullptr,module,nullptr);
    if(!window||!SetLayeredWindowAttributes(window,0,255,LWA_ALPHA))return false;
    surface=window;ShowWindow(window,SW_SHOWNOACTIVATE);return true;
}
static void verifySync(const fs::path& movie,const fs::path& cache){
    auto expected=posterFor(movie);
    assert(!expected.empty()&&expected.stem()==movie.stem());
    still::Desktop shell;
    assert(shell.read()&&!shell.monitor.empty());
    printf("Primary display read OK, static already matched: %s\n",
           still::samePath(expected,shell.current)?"yes":"no");
    still::Queue queue(handle);
    current=movie;ini=cache/L"test.ini";
    syncStill(queue);
    assert(entered.get_future().wait_for(std::chrono::seconds(10))==std::future_status::ready);
    syncStill(queue); // renderer restart with no new selection
    assert(queue.current(1));
    assert(queue.submit(nullptr,cache/L"obsolete.mov",cache));
    assert(queue.submit(nullptr,movie,cache));
    proceed.set_value();
    queue.finish(); // quit immediately after choosing the final movie
    assert(calls==2&&mock.writes==1&&mock.current==expected);
    std::atomic<unsigned> generation{1};
    still::Job job{movie,cache,nullptr,1};
    assert(still::apply(job,mock,generation)&&mock.writes==1);
    mock.slideshow=true;
    assert(still::apply(job,mock,generation)&&mock.writes==2);
    puts("Last choice, immediate quit, duplicate and slideshow checks passed");
    auto start=clockNow();
    auto image=still::generated(movie,cache,{});
    assert(!image.empty()&&fs::file_size(image)>0);
    auto initial=fs::last_write_time(image);
    auto elapsed=clockNow()-start;
    assert(still::generated(movie,cache,image)==image);
    assert(initial==fs::last_write_time(image));
    assert(image.extension()==L".png");
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> png;
    assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))));
    assert(SUCCEEDED(factory->CreateDecoderFromFilename(image.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder)));
    GUID container{};
    assert(SUCCEEDED(decoder->GetContainerFormat(&container))&&container==GUID_ContainerFormatPng);
    assert(SUCCEEDED(decoder->GetFrame(0,&png)));
    UINT w=0,h=0;
    assert(SUCCEEDED(png->GetSize(&w,&h))&&w==3840&&h==2160);
    printf("Generated 3840x2160 PNG %llu bytes in %.1f ms, reused without rewrite\n",
           (unsigned long long)fs::file_size(image),elapsed*1000);
}
static void verifyPause(const fs::path& movie,int seconds){
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=surfaceClass;wc.lpfnWndProc=wallpaperProc;
    assert(RegisterClassW(&wc));
    auto test=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,3840,2160,nullptr,nullptr,wc.hInstance,nullptr);
    assert(test);
    for(bool hw:{true,false}){
        Player p(test,hw?60:30);
        p.open(utf(movie.wstring()).c_str(),hw);
        assert(p.r.frame->width==3840&&p.r.frame->height==2160);
        if(hw){
            D3D11_TEXTURE2D_DESC desc{};p.back->GetDesc(&desc);
            assert(desc.Width==3840&&desc.Height==2160);
        }else assert(p.softW==3840&&p.softH==2160);
    }
    // Exercise actual HEVC layer selection and timestamps with a synthetic
    // clock, independent of the machine's instantaneous GPU throughput.
    for(int rate:rates::options){
        Player p(test,rate);
        p.open(utf(movie.wstring()).c_str(),true);
        p.dimmed=true;assert(p.displayCap()==30);
        p.dimmed=false;assert(p.displayCap()==rate);
        if(std::abs(p.r.fps-240)>1||p.r.sourceLayers!=5)continue;
        assert(std::abs(p.r.decodedRate()-(rate==90?120:rate))<.5);
        double first=p.last;
        p.start=100;
        for(int i=1;i<=rate;++i){
            auto prev=p.last;
            double expected=double(i)/rate;
            assert(p.tick(100+expected+.002)==0);
            assert(p.last>prev&&std::abs(p.last-first-expected)<.005);
        }
        assert(p.number==unsigned(rate+1));
        printf("Cap %d, decoded %.2f, %d unique frames in %.4f s of media\n",rate,p.r.decodedRate(),rate,p.last-first);
    }
    DestroyWindow(test);
    puts("3840x2160 source, hardware output and fallback buffer OK");
    current=movie;cap=60;
    player=std::make_unique<Playback>();
    player->open(nullptr,utf(movie.wstring()),60,0,false,true,childSurface);
    assert(player->hardware);
    auto original=player.get();
    Sleep(1000);
    applyCoverage(100);
    Sleep(160);
    auto begin=clockNow();
    printf("Holding the same layered window for %d seconds...\n",seconds);fflush(stdout);
    while(clockNow()-begin<seconds){
        applyCoverage(100);
        assert(player.get()==original&&IsWindow(surface)&&!player->finished());
        Sleep(160);
    }
    auto resume=clockNow();
    applyCoverage(0);
    Sleep(700);
    assert(player.get()==original&&IsWindow(surface)&&!player->finished());
    player->stop();
    const auto& frames=player->submissions;
    const auto& pts=player->mediaTimes;
    auto next=std::lower_bound(frames.begin(),frames.end(),begin);
    assert(next!=frames.end()&&next!=frames.begin()&&*next>=resume);
    auto n=next-frames.begin();
    assert(pts[n]>pts[n-1]&&pts[n]-pts[n-1]<.04);
    printf("Paused %.3fs, no submissions, same canvas, wake %.2f ms, video step %.2f ms\n",
        resume-begin,(*next-resume)*1000,(pts[n]-pts[n-1])*1000);
    release();
}
int wmain(int argc,wchar_t** argv)try{
    if(argc!=4||_wtoi(argv[3])<1){fprintf(stderr,"test_wallpaper.exe movie cache_dir seconds\n");return 2;}
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 3;
    auto movie=fs::absolute(argv[1]),cache=fs::absolute(argv[2]);
    verifySync(movie,cache);
    verifyPause(movie,_wtoi(argv[3]));
    CoUninitialize();
    return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
