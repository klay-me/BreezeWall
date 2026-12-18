#pragma once
#include <dwmapi.h>
#include <wtsapi32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include "coverage.h"
namespace fs=std::filesystem;
using S=std::wstring;
static std::string utf(const S& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,nullptr,0,nullptr,nullptr);
    std::string a(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,a.data(),n,nullptr,nullptr);
    if(n)a.pop_back();return a;
}
static S wide(const char* s){
    int n=MultiByteToWideChar(CP_UTF8,0,s,-1,nullptr,0);S a(n,0);
    if(n){MultiByteToWideChar(CP_UTF8,0,s,-1,a.data(),n);a.pop_back();}return a;
}
static double clockNow(){
    static double freq=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return double(f.QuadPart);}();
    LARGE_INTEGER q;QueryPerformanceCounter(&q);return q.QuadPart/freq;
}
static fs::path appDir,ini;
static S get(const wchar_t* key,const wchar_t* def=L""){
    wchar_t b[4096]={};GetPrivateProfileStringW(L"Player",key,def,b,4096,ini.c_str());return b;
}
static void save(const wchar_t* key,const S& v){WritePrivateProfileStringW(L"Player",key,v.c_str(),ini.c_str());}
static HWND mainWin=nullptr;
static constexpr wchar_t surfaceClass[]=L"BreezeWall.Surface.1";
static RECT monitorRect(bool work=false){
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),&mi);
    return work?mi.rcWork:mi.rcMonitor;
}
static HWND child(HWND parent,const wchar_t* name){return FindWindowExW(parent,nullptr,name,nullptr);}
static bool sameClass(HWND h,const wchar_t* name){
    wchar_t c[128]={};GetClassNameW(h,c,128);return !wcscmp(name,c);
}
static HWND desktopHost(HWND& below){
    HWND prog=FindWindowW(L"Progman",nullptr);if(!prog)return nullptr;
    DWORD_PTR dw=0;
    SendMessageTimeoutW(prog,0x052c,0x0d,0,SMTO_ABORTIFHUNG,800,&dw);
    SendMessageTimeoutW(prog,0x052c,0x0d,1,SMTO_ABORTIFHUNG,800,&dw);
    below=nullptr;
    // Raised desktop on recent Win11: the icon view and wallpaper are siblings.
    auto raised=[&](){
        HWND view=child(prog,L"SHELLDLL_DefView");
        if(view && child(prog,L"WorkerW")){below=view;return true;}return false;
    };
    if(raised())return prog;
    auto legacy=[](){
        HWND result=nullptr;
        EnumWindows([](HWND h,LPARAM user)->BOOL{
            if(!child(h,L"SHELLDLL_DefView"))return TRUE;
            HWND worker=FindWindowExW(nullptr,h,L"WorkerW",nullptr);
            if(!worker)return TRUE;
            *reinterpret_cast<HWND*>(user)=worker;return FALSE;
        },reinterpret_cast<LPARAM>(&result));
        return result;
    };
    HWND result=legacy();
    if(!result){
        SendMessageTimeoutW(prog,0x052c,0,0,SMTO_ABORTIFHUNG,800,&dw);
        if(raised())return prog;
        result=legacy();
    }
    return result;
}
static bool attach(HWND& canvas){
    HWND below=nullptr,host=desktopHost(below);if(!host)return false;
    RECT a=monitorRect();POINT pos{a.left,a.top};ScreenToClient(host,&pos);
    DWORD ex=WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT;
    if(below)ex|=WS_EX_LAYERED;
    canvas=CreateWindowExW(ex,surfaceClass,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,
            pos.x,pos.y,a.right-a.left,a.bottom-a.top,host,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!canvas)return false;
    if(below && !SetLayeredWindowAttributes(canvas,0,255,LWA_ALPHA))return false;
    return SetWindowPos(canvas,below?below:HWND_TOP,pos.x,pos.y,a.right-a.left,a.bottom-a.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}
static int desktopCoverage(bool partial){
    struct Scan {DesktopCoverage area;HWND shell;};
    Scan scan{DesktopCoverage(monitorRect(true)),GetShellWindow()};
    EnumWindows([](HWND h,LPARAM param)->BOOL{
        auto& scan=*reinterpret_cast<Scan*>(param);
        if(h==scan.shell)return FALSE;
        if(h==mainWin||!IsWindowVisible(h)||IsIconic(h))return TRUE;
        const auto ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
        if(ex&(WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_TOOLWINDOW))return TRUE;
        if(sameClass(h,L"Progman")||sameClass(h,L"WorkerW")||sameClass(h,L"Shell_TrayWnd"))return TRUE;
        DWORD cloaked=0;
        if(FAILED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))||cloaked)return TRUE;
        RECT r{};
        if(FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r))))return TRUE;
        return scan.area.subtract(r);
    },reinterpret_cast<LPARAM>(&scan));
    return scan.area.percent(partial);
}
