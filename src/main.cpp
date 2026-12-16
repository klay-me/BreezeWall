#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include "video.h"
#include "desktop.h"
#include "gallery.h"
#include <windowsx.h>
#include <dbt.h>
#include <initguid.h>
#include <powersetting.h>
static constexpr UINT TRAY=WM_APP+20, REBUILD=WM_APP+21;
static const wchar_t panelClass[]=L"BreezeWall.Panel.1";
static UINT taskbar=0;
static NOTIFYICONDATAW tray{};
static bool quitting=false,changing=false,retry=false,registered=false,first=true;
static double idleAt=0,position=0;
static HPOWERNOTIFY powerNotify=nullptr;
static HICON icon=nullptr;
static void refresh(){
    if(IsWindowVisible(mainWin))InvalidateRect(mainWin,nullptr,FALSE);
    auto text=L"微澜 · "+runtimeText()+(current.empty()?L"":L"\n"+current.stem().wstring());
    wcsncpy_s(tray.szTip,text.c_str(),_TRUNCATE);
    if(registered)Shell_NotifyIconW(NIM_MODIFY,&tray);
}
static void addTray(){
    tray.cbSize=sizeof(tray);tray.hWnd=mainWin;tray.uID=1;
    tray.uCallbackMessage=TRAY;tray.hIcon=icon;
    tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    registered=false;refresh();registered=Shell_NotifyIconW(NIM_ADD,&tray);
}
static void show(){
    if(current.empty() && list.empty())discover();
    ShowWindow(mainWin,SW_RESTORE);SetForegroundWindow(mainWin);refresh();
}
static void hide(){
    if(!registered){addTray();if(!registered)return;}
    ShowWindow(mainWin,SW_HIDE);clearImages();hover=-1;
}
static void notice(const S& s){
    auto data=tray;data.uFlags=NIF_INFO;data.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
    wcscpy_s(data.szInfoTitle,L"微澜  BreezeWall");wcsncpy_s(data.szInfo,s.c_str(),_TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY,&data);
}
static void release(){
    if(player)position=std::max(0.,player->last);
    player.reset();
    HWND old=canvas;canvas=nullptr;
    if(old&&IsWindow(old))DestroyWindow(old);
}
static bool hold(){return manual||locked||monitorOff||covered;}
static void report(S s){
    show();MessageBoxW(mainWin,s.c_str(),L"微澜 · 播放提示",MB_OK|MB_ICONINFORMATION);
}
static bool launch(bool software=false,bool compact=true){
    if(current.empty()||changing||quitting)return false;
    changing=true;release();
    S error;
    try{
        if(!existsFile(current))throw std::runtime_error("File not found");
        if(!attach()){error=L"未找到桌面图层，请确认已开启“显示桌面图标”，然后在托盘选择“重新连接桌面”。";throw std::runtime_error("Explorer");}
        bool soft=software||forcedSoft;
        auto open=[&](bool hw,bool reduced=false){
            player=std::make_unique<Player>(canvas,hw?cap:std::min(15,cap));
            player->open(utf(current.wstring()).c_str(),hw,position,reduced);
        };
        if(!soft){
            try{
                if(compact){
                    try{open(true,true);}
                    catch(const std::exception&){player.reset();open(true,false);}
                }else open(true,false);
            }
            catch(const std::exception&){
                player.reset();open(false);
                notice(L"硬件播放不可用，已改用软件解码。建议检查 Intel 核显驱动。");
            }
        }else open(false);
        save(L"File",current.wstring());
    }catch(const std::exception& e){
        release();
        if(error.empty())error=L"无法打开视频。请检查文件是否仍在本机，格式须为 H.264 或 HEVC 编码的 MOV / MP4。\n\n"+wide(e.what());
    }
    if(!error.empty()){
        manual=true;refresh();report(error);
        changing=false;return false;
    }
    changing=false;refresh();return true;
}
static void choose(const fs::path& p){
    if(changing||!movie(p))return;
    fs::path selected=p;
    release();position=0;manual=false;covered=false;idleAt=0;current=selected;
    if(current.parent_path()!=folder)scan(current.parent_path());
    if(launch()){
        hide();
        if(first){notice(L"壁纸已应用。单击托盘图标选片，右键可暂停或退出。");first=false;}
    }
}
static void browse(){
    wchar_t path[4096]={};
    OPENFILENAMEW o{sizeof(o)};o.hwndOwner=mainWin;o.lpstrFile=path;o.nMaxFile=4096;
    o.lpstrFilter=L"本地视频  ·  MOV / MP4 / M4V\0*.mov;*.mp4;*.m4v\0\0";
    o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    o.lpstrInitialDir=folder.c_str();
    if(GetOpenFileNameW(&o))choose(path);
}
static void updatePause(){
    bool before=covered;
    covered=autoPause&&hiddenDesktop();
    if(before!=covered)refresh();
    if(changing||current.empty()||quitting)return;
    if(hold()){
        if(!idleAt)idleAt=clockNow();
        if(player)player->resume();
        if(player && (locked||monitorOff||(covered && clockNow()-idleAt>45))){
            release();refresh();
        }
    }else{
        idleAt=0;
        if(!player)launch();
    }
}
static void turnPage(int dir){
    int n=std::clamp(page+dir,0,std::max(0,(int(list.size())-1)/6));
    if(page!=n){page=n;clearImages();hover=-1;refresh();}
}
static void restart(){
    if(current.empty()){show();return;}
    release();manual=false;covered=false;idleAt=0;
    launch();
}
static void action(int id){
    if(changing||quitting)return;
    if(id>=0&&id<6 && page*6+id<int(list.size()))choose(list[page*6+id]);
    else if(id==10)browse();
    else if(id==11||id==12)turnPage(id==11?-1:1);
    else if(id>=20&&id<=22){
        cap=15<<(id-20);save(L"Cap",std::to_wstring(cap));
        if(!current.empty())restart();
    }else if(id==24){autoPause=!autoPause;save(L"AutoPause",autoPause?L"1":L"0");updatePause();}
    else if(id==25){
        if(current.empty()){show();return;}
        manual=!manual;if(player)player->resume();updatePause();
    }else if(id==26){show();}
    else if(id==27){restart();}
    else if(id==28){forcedSoft=!forcedSoft;save(L"CPU",forcedSoft?L"1":L"0");restart();}
    else if(id==29){quitting=true;DestroyWindow(mainWin);return;}
    else if(id==30){
        if(list.empty())show();
        else{
            auto it=std::find(list.begin(),list.end(),current);
            choose(it==list.end()||++it==list.end()?list.front():*it);
            auto at=std::find(list.begin(),list.end(),current);
            if(at!=list.end())page=int(at-list.begin())/6;
        }
    }
    refresh();
}
static void popup(){
    HMENU m=CreatePopupMenu();
    auto item=[&](UINT id,S text,bool tick=false){
        AppendMenuW(m,MF_STRING|(tick?MF_CHECKED:0)|(id?0:MF_GRAYED),id,text.c_str());
    };
    auto sep=[&](){AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
    item(0,L"微澜   ·   "+runtimeText());sep();item(26,L"壁纸库");item(10,L"打开本地视频…");
    item(30,L"下一张");item(25,manual?L"继续播放":L"暂停播放");sep();
    item(20,L"15 帧 / 秒     省电",cap==15);item(21,L"30 帧 / 秒     均衡",cap==30);
    item(22,L"60 帧 / 秒     流畅",cap==60);sep();
    item(24,L"窗口最大化或全屏时暂停",autoPause);
    item(28,L"兼容模式（软件解码）",forcedSoft);
    item(27,L"重新连接桌面");sep();item(29,L"退出并恢复原壁纸");
    POINT p;GetCursorPos(&p);SetForegroundWindow(mainWin);
    auto cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,p.x,p.y,0,mainWin,nullptr);
    DestroyMenu(m);PostMessageW(mainWin,WM_NULL,0,0);
    if(player)player->resume();
    if(cmd)action(cmd);
}
static LRESULT CALLBACK wallpaperProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_NCHITTEST)return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        if(player&&player->wnd==h)player->paint(dc);EndPaint(h,&ps);return 0;
    }
    if(msg==WM_NCDESTROY && h==canvas){
        canvas=nullptr;
        if(!quitting&&!changing)PostMessageW(mainWin,REBUILD,0,0);
    }
    return DefWindowProcW(h,msg,w,l);
}
static void sizePanel(UINT dpi,RECT* suggested=nullptr){
    scale=dpi/96.f;RECT r=monitorRect(true);
    scale=std::min({scale,float(r.right-r.left-24)/WW,float(r.bottom-r.top-64)/HH});
    RECT a{0,0,LONG(WW*scale+.5f),LONG(HH*scale+.5f)};
    AdjustWindowRectExForDpi(&a,GetWindowLongW(mainWin,GWL_STYLE),FALSE,0,dpi);
    int width=a.right-a.left,height=a.bottom-a.top;
    SetWindowPos(mainWin,nullptr,suggested?suggested->left:(r.left+r.right-width)/2,
        suggested?suggested->top:(r.top+r.bottom-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
}
static LRESULT CALLBACK panelProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(taskbar && msg==taskbar && mainWin){addTray();PostMessageW(h,REBUILD,0,0);return 0;}
    switch(msg){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT rc{};GetClientRect(h,&rc);
        if(rc.right&&rc.bottom)gallery(dc,rc.right,rc.bottom);EndPaint(h,&ps);return 0;
    }
    case WM_MOUSEMOVE:{
        int i=hit(int(GET_X_LPARAM(l)/scale),int(GET_Y_LPARAM(l)/scale));
        if(i!=hover){hover=i;InvalidateRect(h,nullptr,FALSE);}
        if(i!=-1)SetCursor(LoadCursorW(nullptr,IDC_HAND));
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);return 0;
    }
    case WM_MOUSELEAVE:hover=-1;InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_LBUTTONUP:action(hit(int(GET_X_LPARAM(l)/scale),int(GET_Y_LPARAM(l)/scale)));return 0;
    case WM_MOUSEWHEEL:turnPage(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1);return 0;
    case WM_KEYDOWN:
        if(w==VK_ESCAPE){if(current.empty())action(29);else hide();}
        if(w==VK_LEFT||w==VK_RIGHT)turnPage(w==VK_LEFT?-1:1);
        if(w=='O')browse();
        if(w==VK_SPACE)action(25);
        if(w>='1'&&w<='6')action(int(w-'1'));return 0;
    case WM_DROPFILES:{
        wchar_t p[4096]={};auto drop=(HDROP)w;
        DragQueryFileW(drop,0,p,4096);DragFinish(drop);
        if(movie(p))choose(p);else report(L"请选择本地 MOV 或 MP4 视频。");
        return 0;
    }
    case TRAY:
        if(l==WM_RBUTTONUP)popup();else if(l==WM_LBUTTONUP)show();return 0;
    case WM_APP+11: show();return 0;
    case WM_TIMER:
        if(w==1&&!changing){
            if(!registered)addTray();
            if(player&&!IsWindow(canvas))PostMessageW(h,REBUILD,0,0);
            updatePause();
        }else if(w==2&&!changing){
            KillTimer(h,2);retry=false;release();updatePause();
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case REBUILD:
        if(!quitting){retry=true;SetTimer(h,2,1100,nullptr);}return 0;
    case WM_WTSSESSION_CHANGE:
        if(w==WTS_SESSION_LOCK)locked=true;
        if(w==WTS_SESSION_UNLOCK)locked=false;
        updatePause();return 0;
    case WM_POWERBROADCAST:
        if(w==PBT_POWERSETTINGCHANGE){
            auto state=(POWERBROADCAST_SETTING*)l;
            if(state&&state->DataLength>=4)monitorOff=state->Data[0]==0;
        }else if(w==PBT_APMSUSPEND)monitorOff=true;
        else if(w==PBT_APMRESUMEAUTOMATIC||w==PBT_APMRESUMESUSPEND)monitorOff=false;
        updatePause();return TRUE;
    case WM_DPICHANGED:if(mainWin)sizePanel(LOWORD(w),(RECT*)l);return 0;
    case WM_SYSCOMMAND:if((w&0xfff0)==SC_MINIMIZE && registered){hide();return 0;}break;
    case WM_CLOSE:if(!current.empty()&&registered)hide();else action(29);return 0;
    case WM_ENDSESSION:if(!w)return 0;[[fallthrough]];
    case WM_DESTROY:
        quitting=true;release();clearImages();Shell_NotifyIconW(NIM_DELETE,&tray);
        WTSUnRegisterSessionNotification(h);if(powerNotify)UnregisterPowerSettingNotification(powerNotify);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
    if(auto h=FindWindowW(panelClass,nullptr)){PostMessageW(h,WM_APP+11,0,0);return 0;}
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetErrorMode(SEM_FAILCRITICALERRORS);av_log_set_level(AV_LOG_ERROR);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    G::GdiplusStartupInput input;ULONG_PTR token=0;G::GdiplusStartup(&token,&input,nullptr);
    wchar_t file[4096]={};GetModuleFileNameW(nullptr,file,4096);
    appDir=fs::path(file).parent_path();
    wchar_t local[MAX_PATH]={};SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local);
    ini=fs::path(local)/L"BreezeWall"/L"settings.ini";
    std::error_code ec;fs::create_directories(ini.parent_path(),ec);
    if(!existsFile(ini)){
        std::ofstream config(ini,std::ios::binary);config.write("\xff\xfe",2);
    }
    auto c=get(L"Cap");cap=c==L"15"?15:c==L"60"?60:30;
    autoPause=get(L"AutoPause")!=L"0";forcedSoft=get(L"CPU")==L"1";current=get(L"File");
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv&&argc>=2&&movie(argv[1]))current=argv[1];LocalFree(argv);
    taskbar=RegisterWindowMessageW(L"TaskbarCreated");
    icon=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,0,0,LR_DEFAULTSIZE|LR_SHARED);
    WNDCLASSW wc{};wc.hInstance=instance;wc.hIcon=icon;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpfnWndProc=wallpaperProc;wc.lpszClassName=surfaceClass;RegisterClassW(&wc);
    wc.lpfnWndProc=panelProc;wc.lpszClassName=panelClass;RegisterClassW(&wc);
    mainWin=CreateWindowExW(0,panelClass,L"微澜  ·  BreezeWall",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,740,520,nullptr,nullptr,instance,nullptr);
    if(!mainWin)return 2;
    BOOL dark=TRUE;DwmSetWindowAttribute(mainWin,20,&dark,sizeof(dark));sizePanel(GetDpiForWindow(mainWin));
    DragAcceptFiles(mainWin,TRUE);
    WTSRegisterSessionNotification(mainWin,NOTIFY_FOR_THIS_SESSION);
    powerNotify=RegisterPowerSettingNotification(mainWin,&GUID_CONSOLE_DISPLAY_STATE,DEVICE_NOTIFY_WINDOW_HANDLE);
    addTray();discover();SetTimer(mainWin,1,800,nullptr);
    if(!current.empty()&&registered){if(launch()&&player->d)notice(L"已恢复上次的壁纸。单击托盘图标可更换。");}
    else show();
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
    if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
    MSG m{};
    while(!quitting){
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT){quitting=true;break;}
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        if(quitting)break;
        if(!player||hold()||retry){WaitMessage();continue;}
        try{
            double wait=player->tick(clockNow());
            if(wait<=0)continue;
            wait=std::min(wait,0.25);
            LARGE_INTEGER due;due.QuadPart=-std::max<LONGLONG>(1,LONGLONG(wait*10000000));
            if(timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))
                MsgWaitForMultipleObjectsEx(1,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            else MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(ceil(wait*1000)),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }catch(const std::exception& e){
            bool hw=player&&player->d,reduced=hw&&player->smallPool;release();
            if(hw&&existsFile(current)){
                if(launch(!reduced,false)&&player&&!player->d)notice(L"硬件播放中断，已启用软件兼容模式。");
            }else{manual=true;report(L"播放已停止，请检查视频文件或重新选择。\n"+wide(e.what()));}
        }
    }
    if(timer)CloseHandle(timer);
    G::GdiplusShutdown(token);CoUninitialize();return 0;
}
