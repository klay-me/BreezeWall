// Opt-in live tests. Never load the user's settings or write to their library.
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#define BREEZE_NETWORK_TEST
#include <windows.h>
#include <gdiplus.h>
#include <cassert>
#include "desktop.h"
#include "online.h"

int wmain(){
    using namespace online;
    setvbuf(stdout,nullptr,_IONBF,0);
    for(const auto& a:catalog)assert(apple::validPath(a.video)&&apple::validPath(a.image));
    assert(!apple::validPath(L"https://example.com/itunes-assets/a")&&
           !apple::validPath(L"//example.com/itunes-assets/a")&&
           !apple::validPath(L"/itunes-assets/../other")&&
           !apple::validPath(L"/itunes-assets/a\r\nHost: example.org"));
    assert(apple::Proxy::select(L"http=one;https=two:8080")==L"two:8080");
    assert(apple::Proxy::select(L"127.0.0.1:1234")==L"127.0.0.1:1234");
    auto dir=fs::temp_directory_path()/(L"BreezeWall-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    assert(fs::create_directory(dir));
    cache=dir/L"cache";downloads=dir/L"downloads";
    auto clip=downloads/L"probe.bin";
    auto sample=[](Sink& sink){
        const char header[]="1234ftyp1234";
        sink.write(header,5);sink.write(header+5,7);
        return Ok;
    };
    Transfer task;
    assert(receive(clip,12,false,0,[&](Sink& sink){sample(sink);task.cancel=true;return Ok;},&task)==Cancelled);
    task.cancel=false;
    assert(receive(clip,13,false,0,sample)==Invalid);
    assert(receive(clip,11,false,0,sample)==Invalid);
    assert(receive(clip,12,true,0,sample)==Invalid);
    assert(receive(clip,12,true,1,sample)==Cancelled);
    assert(receive(clip,12,false,0,[&](Sink& sink){sample(sink);return response(CURLE_OK,302);})==Network);
    assert(fs::is_empty(downloads));
    assert(receive(clip,12,false,0,sample)==Ok);
    assert(receive(clip,13,false,0,sample)==Busy&&matches(clip,12));
    fs::remove(clip);
    printf("Passed %d catalog paths, origin restrictions, cancellation, file validation, no overwrite\n",count*2);
    {
        apple::Session rejected;
        char invalid[]="not a certificate";
        curl_blob bad{invalid,sizeof(invalid)-1,CURL_BLOB_NOCOPY};
        long status=0;
        Sink sink{INVALID_HANDLE_VALUE,catalog[0].pngSize,true,0};
        auto code=rejected.get(catalog[0].image,sink,status,nullptr,&bad);
        printf("Invalid trust bundle: curl=%d HTTP=%ld bytes=%llu\n",int(code),status,sink.total);
        assert(response(code,status)==Certificate&&sink.total==0&&status==0);
    }
    ULONG_PTR token=0;
    Gdiplus::GdiplusStartupInput options;
    assert(Gdiplus::GdiplusStartup(&token,&options,nullptr)==Gdiplus::Ok);
    apple::Session session;
    for(int i:{0,4,5,6}){
        Result r=fetch(session,i,true);
        printf("Preview %d result=%d ",i,int(r));
        if(r!=Ok)return 2;
        Gdiplus::Bitmap image(thumb(i).c_str());
        assert(image.GetLastStatus()==Gdiplus::Ok&&image.GetWidth()&&image.GetHeight());
        printf("HTTP 200 bytes=%llu decoded=%ux%u\n",fs::file_size(thumb(i)),image.GetWidth(),image.GetHeight());
        assert(matches(thumb(i),catalog[i].pngSize));
        assert(receive(thumb(i),catalog[i].pngSize,true,0,[](Sink&){return Network;})==Ok);
    }
    Gdiplus::GdiplusShutdown(token);
    for(int i:{0,4}){
        auto r=receive(clip,65536,false,0,[&](Sink& sink){
            long status=0;
            auto code=session.get(catalog[i].video,sink,status,"0-65535");
            printf("Video %d curl=%d HTTP=%ld bytes=%llu\n",i,int(code),status,sink.total);
            return response(code,status,206);
        },&task);
        if(r!=Ok)return 3;
        assert(matches(clip,65536)&&task.percent==100);
        fs::remove(clip);
    }
    for(int i:{0,4,5,6})fs::remove(thumb(i));
    assert(fs::remove(downloads)&&fs::remove(cache)&&fs::remove(dir));
    puts("Network tests passed");
}
