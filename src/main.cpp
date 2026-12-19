#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include "video.h"
#include "desktop.h"
#include "playback.h"
#include "gallery.h"
#include "still.h"
#include <windowsx.h>
#include <dbt.h>
#include <commctrl.h>
#include <initguid.h>
#include <powersetting.h>
static constexpr UINT TRAY=WM_APP+20, REBUILD=WM_APP+21;
static const wchar_t panelClass[]=L"BreezeWall.Panel.1";
static UINT taskbar=0;
static NOTIFYICONDATAW tray{};
static bool quitting=false,changing=false,retry=false,registered=false,first=true;
static bool needsStill=true;
static double position=0;
static HPOWERNOTIFY powerNotify=nullptr;
static HICON icon=nullptr;
static void refresh(){
    if(IsWindowVisible(mainWin))InvalidateRect(mainWin,nullptr,FALSE);
    auto text=L"微澜 · "+runtimeText()+(current.empty()?L"":L"\n"+current.stem().wstring());
    if(registered&&!wcsncmp(tray.szTip,text.c_str(),std::size(tray.szTip)-1))return;
    wcsncpy_s(tray.szTip,text.c_str(),_TRUNCATE);
    if(registered)Shell_NotifyIconW(NIM_MODIFY,&tray);
}
static void addTray(){
    tray.cbSize=sizeof(tray);tray.hWnd=mainWin;tray.uID=1;
    tray.uCallbackMessage=TRAY;tray.hIcon=icon;
    tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    registered=false;refresh();registered=Shell_NotifyIconW(NIM_ADD,&tray);
}
static void loadPage(){
    clearImages();hover=-1;
    failedPreview.fill(online::Ok);
    if(IsWindowVisible(mainWin)){
        for(int i=0;i<6;i++)requestPoster(i);
        try{online::requestPage(page,[](const auto& p){return !p.empty()&&existsFile(posterFor(p));});}
        catch(...){infoLine=L"无法加载预览，请稍后重试";}
    }
    refresh();
}
static void filterPage(){
    online::filter();page=0;loadPage();
}
static void center(bool enabled){
    using namespace online;
    browsing=enabled;infoLine.clear();
    ShowWindow(edit,enabled?SW_SHOW:SW_HIDE);
    SetFocus(mainWin);
    if(enabled){
        online::index(list);filterPage();
    }else{
        scan(folder);loadPage();
    }
}
static void show(){
    login::restore.interact();
    login::readState();
    if(current.empty() && list.empty())discover();
    ShowWindow(mainWin,SW_RESTORE);SetForegroundWindow(mainWin);
    if(online::browsing){online::index(list);online::filter();page=std::min(page,std::max(0,(itemCount()-1)/6));}
    loadPage();
}
static void hide(){
    if(!registered){addTray();if(!registered)return;}
    ShowWindow(mainWin,SW_HIDE);online::clearRequests();clearImages(true);hover=-1;
}
static void notice(const S& s){
    if(login::restore.quiet)return;
    auto data=tray;data.uFlags=NIF_INFO;data.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
    wcscpy_s(data.szInfoTitle,L"微澜  BreezeWall");wcsncpy_s(data.szInfo,s.c_str(),_TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY,&data);
}
static void stillFailed(){
    infoLine=L"静态壁纸同步失败，动态播放不受影响。可重新选择视频重试。";
    if(IsWindowVisible(mainWin))refresh();else notice(infoLine);
}
static void syncStill(still::Queue& queue=still::queue){
    if(!needsStill)return;
    needsStill=false;
    try{
        if(queue.submit(mainWin,current,ini.parent_path()/L"Static"))return;
    }catch(const std::exception&){}
    stillFailed();
}
static void release(){
    if(player)position=player->stop();
    player.reset();
}
static bool hold(){return manual||locked||monitorOff||covered;}
static void report(S s){
    if(login::restore.quiet){
        infoLine=s.substr(0,s.find(L'\n'));
        refresh();return;
    }
    show();MessageBoxW(mainWin,s.c_str(),L"微澜 · 播放提示",MB_OK|MB_ICONINFORMATION);
}
static bool launch(bool software=false,bool compact=true){
    if(current.empty()||changing||quitting)return false;
    changing=true;release();
    bool waitingForDesktop=false;
    S error;
    try{
        if(!existsFile(current))throw std::runtime_error("File not found");
        bool soft=software||forcedSoft;
        player=std::make_unique<Playback>();
        player->open(mainWin,utf(current.wstring()),cap,position,soft,compact);
        player->control(hold()||retry,false);
        if(!soft&&!player->hardware)notice(L"硬件播放不可用，已改用软件解码。建议检查 Intel 核显驱动。");
        save(L"File",current.wstring());
    }catch(const std::exception& e){
        waitingForDesktop=player&&player->missingDesktop;
        if(waitingForDesktop)error=L"未找到桌面图层，请确认已开启“显示桌面图标”，然后在托盘选择“重新连接桌面”。";
        release();
        if(error.empty())error=L"无法打开视频。请检查文件是否仍在本机，格式须为 H.264 或 HEVC 编码的 MOV / MP4。\n\n"+wide(e.what());
    }
    if(!error.empty()){
        if(waitingForDesktop && login::restore.waitForShell(clockNow())){
            changing=false;return false;
        }
        manual=true;refresh();report(error);
        changing=false;return false;
    }
    // Only a successful first frame commits a selection. Reopening the
    // renderer after sleep, a DPI change or a cap change is not a new choice.
    syncStill();
    changing=false;refresh();return true;
}
static void playbackEnded(){
    // An old notification may arrive after the user has selected another file.
    if(changing||quitting||retry||!player||!player->finished())return;
    if(player->failure.empty()){PostMessageW(mainWin,REBUILD,0,0);return;}
    const auto error=wide(player->failure.c_str());
    const bool hw=player->hardware,reduced=player->compactPool;
    release();
    if(hold())return;
    if(hw&&existsFile(current)){
        if(launch(!reduced,false)&&player&&!player->hardware)notice(L"硬件播放中断，已启用软件兼容模式。");
    }else{manual=true;report(L"播放已停止，请检查视频文件或重新选择。\n"+error);}
}
static void choose(const fs::path& p){
    if(changing||!movie(p))return;
    online::queue.forgetChoice();
    nextChange=clockNow()+minutes*60;
    fs::path selected=p;
    release();position=0;manual=false;current=selected;
    needsStill=true;infoLine.clear();
    if(current.parent_path()!=online::downloads){
        save(L"LocalFolder",current.parent_path().wstring());
        if(current.parent_path()!=folder)scan(current.parent_path());
    }else if(std::find(list.begin(),list.end(),current)==list.end())scan(folder);
    if(online::browsing)center(false);
    auto selectedIt=std::find(list.begin(),list.end(),current);
    if(selectedIt!=list.end())page=int(selectedIt-list.begin())/6;
    if(launch()){
        hide();
        if(first){notice(L"壁纸已应用。单击托盘图标选片，右键可暂停或退出。");first=false;}
    }
}
// Native dialogs run a nested message loop. Defer a completed selection until
// the user finishes deciding whether to replace it with a newer one.
static bool picking=false;
static bool applyDownload(){
    if(picking||quitting)return false;
    int id=online::queue.takeChoice();
    if(id<0||changing||locked||monitorOff)return false;
    choose(online::available[id]);return true;
}
static void browse(){
    wchar_t path[4096]={};
    OPENFILENAMEW o{sizeof(o)};o.hwndOwner=mainWin;o.lpstrFile=path;o.nMaxFile=4096;
    o.lpstrFilter=L"本地视频  ·  MOV / MP4 / M4V\0*.mov;*.mp4;*.m4v\0\0";
    o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    o.lpstrInitialDir=folder.c_str();
    picking=true;
    BOOL picked=GetOpenFileNameW(&o);
    picking=false;
    if(picked)choose(path);
    else applyDownload();
}
static void applyCoverage(int percent){
    bool before=covered,slow=player&&player->dimmed;
    const bool canReduce=adaptive&&cap>rates::low;
    covered=autoPause&&percent==100;
    if(before!=covered){
        // F11 can change coverage without changing the foreground HWND.
        if(mainWin)SetTimer(mainWin,1,covered?160:800,nullptr);
        if(before&&minutes&&nextChange<=clockNow())nextChange=clockNow()+minutes*60;
    }
    // Keep the canvas, its last presented frame and the decoder position for
    // any duration of ordinary occlusion. A paused renderer sleeps on an event.
    if(locked||monitorOff){
        if(player){release();refresh();}
    }else if(!manual&&!retry&&!player&&clockNow()>=login::restore.next)launch();
    if(player)player->control(hold()||retry,canReduce&&reduceRefresh(percent,slow));
    if(before!=covered||slow!=bool(player&&player->dimmed))refresh();
}
static void updatePause(){
    if(changing||current.empty()||quitting)return;
    const bool canReduce=adaptive&&cap>rates::low;
    const bool check=(autoPause||canReduce)&&!locked&&!monitorOff;
    applyCoverage(check?desktopCoverage(canReduce):0);
}
static void turnPage(int dir){
    int n=std::clamp(page+dir,0,std::max(0,(itemCount()-1)/6));
    if(page!=n){page=n;infoLine.clear();loadPage();}
}
static void restart(){
    if(current.empty()){show();return;}
    release();manual=false;
    launch();
}
static void advance(){
    if(list.empty()){show();return;}
    auto it=std::find(list.begin(),list.end(),current);
    auto pos=it==list.end()?0:(int(it-list.begin())+1)%int(list.size());
    if(shuffle && list.size()>1 && it!=list.end()){
        static std::mt19937 randGen{unsigned(GetTickCount64())};
        pos=(int(it-list.begin())+std::uniform_int_distribution<int>(1,int(list.size())-1)(randGen))%int(list.size());
    }
    choose(list[pos]);
}
static void rotation(){
    HMENU m=CreatePopupMenu();
    const int modes[]={0,5,15,30,60};
    for(int j=0;j<5;j++){
        S text=j?std::to_wstring(modes[j])+L" 分钟":L"关闭定时轮换";
        AppendMenuW(m,MF_STRING|(minutes==modes[j]?MF_CHECKED:0),j+1,text.c_str());
    }
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING|(shuffle?MF_CHECKED:0),10,L"随机播放本地壁纸");
    POINT pt;GetCursorPos(&pt);
    int command=TrackPopupMenu(m,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWin,nullptr);
    DestroyMenu(m);
    if(command==10){shuffle=!shuffle;save(L"Shuffle",shuffle?L"1":L"0");}
    if(command>=1&&command<=5){
        minutes=modes[command-1];nextChange=clockNow()+minutes*60;
        save(L"Minutes",std::to_wstring(minutes));
    }
}
static void cancelDownload(int id){
    using namespace online;
    if(!queue.contains(id))return;
    auto job=queue.current(id);
    if(job&&job->cancel)return;
    S question=S(L"取消「")+catalog[id].title+L"」的下载？";
    if(job)question+=L"\n\n未完成的文件将被删除。";
    picking=true;
    int answer=MessageBoxW(mainWin,question.c_str(),L"微澜 · 下载中心",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);
    picking=false;
    if(answer==IDYES&&queue.cancel(id))
        infoLine=S(job?L"正在取消   ·   ":L"已移出队列   ·   ")+catalog[id].title;
    applyDownload();
}
static void taskMenu(){
    using namespace online;
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    AppendMenuW(menu,MF_STRING|MF_GRAYED,0,L"选择任务即可取消下载");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    for(int id:queue.items()){
        S line=S(catalog[id].title)+L"\t"+taskLabel(id);
        AppendMenuW(menu,MF_STRING,id+1,line.c_str());
    }
    POINT pt{LONG(612*scale),LONG(143*scale)};
    ClientToScreen(mainWin,&pt);
    picking=true;
    int selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWin,nullptr);
    picking=false;
    DestroyMenu(menu);
    if(selected)cancelDownload(selected-1);
    applyDownload();
}
static void pickOnline(int id){
    using namespace online;
    if(queue.contains(id)){cancelDownload(id);return;}
    auto file=available[id];
    if(!file.empty()&&matches(file,catalog[id].size)){choose(file);return;}
    auto& a=catalog[id];
    S ask=S(queue.running()==DownloadQueue::limit?L"加入下载队列「":L"下载并应用「")+a.title+L"」？\n\n"+
        std::to_wstring((a.size+500000)/1000000)+L" MB   ·   苹果原版 MOV\n保存到 "+downloads.wstring();
    if(!queue.empty())ask+=L"\n\n只自动应用最后选择的壁纸，其他视频仅保存到本地。";
    picking=true;
    int answer=MessageBoxW(mainWin,ask.c_str(),L"微澜 · 下载中心",MB_YESNO|MB_ICONQUESTION);
    picking=false;
    if(answer==IDYES&&!quitting){
        try{if(queue.add(id))infoLine.clear();}
        catch(...){report(L"无法启动下载，请稍后重试。");}
    }
    applyDownload();
}
static void downloaded(int id,online::Result result){
    using namespace online;
    if(quitting||!queue.complete(id,result))return;
    if(result==Ok){
        infoLine=S(L"已保存   ·   ")+catalog[id].title;
        available[id]=dest(id);
        if(std::find(list.begin(),list.end(),available[id])==list.end())list.push_back(available[id]);
        if(applyDownload())return;
        if(browsing&&category==7)filterPage();
        else if(!browsing&&IsWindowVisible(mainWin))loadPage();
    }else if(result==Cancelled)infoLine=L"已取消下载";
    else if(result==NoSpace)infoLine=L"磁盘空间不足，请释放空间后重试";
    else if(result==Invalid)infoLine=L"原片大小或格式与目录不符，已停止下载";
    else if(result==Busy)infoLine=L"下载目录已有同名文件，请先检查该文件";
    else if(result==Certificate)infoLine=L"苹果服务器证书验证失败，已停止下载";
    else infoLine=result==Disk?L"保存失败，请检查下载目录权限和剩余空间":L"连接苹果服务器失败，检查网络后再点击重试";
    if(result!=Ok)infoLine=S(catalog[id].title)+L"   ·   "+infoLine;
    if(!IsWindowVisible(mainWin)&&(result!=Ok||queue.empty()))notice(infoLine);
    refresh();
}
static void toggleStartup(){
    if(!login::toggle()){
        report(login::state==login::State::Conflict?
            L"无法确认启动快捷方式的归属。请按 Win + R，输入 shell:startup，检查 BreezeWall.lnk。未覆盖其他快捷方式。":
            L"启动设置可能已变化或无法写入。请重新打开菜单检查，或查看当前用户的启动文件夹。");
        return;
    }
    const bool enabled=login::state==login::State::On;
    infoLine=enabled?(current.empty()?L"已开启自启动，请先选择一段本地视频":L"已开启自启动，下次登录后将在后台播放上次的壁纸"):
                     L"已关闭自启动，已移除启动快捷方式";
    if(!IsWindowVisible(mainWin))notice(infoLine);
}
static void action(int id){
    if(changing||quitting)return;
    login::restore.interact();
    if(id>=0&&id<6 && page*6+id<itemCount()){
        if(online::browsing)pickOnline(online::rows[page*6+id]);else choose(list[page*6+id]);
    }
    else if(id==10)browse();
    else if(id==11||id==12)turnPage(id==11?-1:1);
    else if(id>=20&&id<20+int(std::size(rates::options))){
        if(cap==rates::options[id-20])return;
        cap=rates::options[id-20];save(L"Cap",std::to_wstring(cap));
        if(!current.empty())restart();
    }else if(id==24){autoPause=!autoPause;save(L"AutoPause",autoPause?L"1":L"0");updatePause();}
    else if(id==25){
        if(current.empty()){show();return;}
        manual=!manual;updatePause();
    }else if(id==26){show();if(online::browsing)center(false);}
    else if(id==27){restart();}
    else if(id==28){forcedSoft=!forcedSoft;save(L"CPU",forcedSoft?L"1":L"0");restart();}
    else if(id==29){quitting=true;DestroyWindow(mainWin);return;}
    else if(id==30)advance();
    else if(id==36)toggleStartup();
    else if(id==37){adaptive=!adaptive;save(L"Adaptive",adaptive?L"1":L"0");updatePause();}
    else if(id==35){show();center(true);}
    else if(id==31){show();center(!online::browsing);}
    else if(id==32)rotation();
    else if(id==33){
        std::error_code ec;fs::create_directories(online::downloads,ec);
        if(ec||INT_PTR(ShellExecuteW(mainWin,L"open",online::downloads.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            report(L"无法打开下载文件夹");
    }else if(id==34&&!online::queue.empty())taskMenu();
    else if(id>=40&&id<48){
        online::category=id-40;infoLine.clear();filterPage();
    }else if(id==49){online::sortBy=(online::sortBy+1)%3;filterPage();}
    else if(id>=50&&id<56&&online::browsing&&page*6+id-50<itemCount()){
        online::favorite(online::rows[page*6+id-50]);
        if(online::category==6)filterPage();
    }
    refresh();
}
static void popup(){
    login::readState();
    HMENU m=CreatePopupMenu();
    auto item=[&](UINT id,S text,bool tick=false){
        AppendMenuW(m,MF_STRING|(tick?MF_CHECKED:0)|(id?0:MF_GRAYED),id,text.c_str());
    };
    auto sep=[&](){AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
    item(0,L"微澜   ·   "+runtimeText());sep();item(26,L"壁纸库");item(35,L"下载中心");item(10,L"打开本地视频…");
    item(30,L"下一张");item(25,manual?L"继续播放":L"暂停播放");sep();
    for(int i=0;i<int(std::size(rates::options));i++){
        int rate=rates::options[i];
        item(20+i,std::to_wstring(rate)+L" 帧 / 秒"+(rate==rates::normal?L"     默认":L""),cap==rate);
    }
    sep();
    item(24,L"桌面完全被遮挡时暂停",autoPause);
    item(37,L"遮挡节能（遮住 75% 时降至 30 帧）",adaptive);
    item(36,login::caption(),login::state==login::State::On);
    item(28,L"兼容模式（软件解码）",forcedSoft);
    item(27,L"重新连接桌面");sep();item(29,L"退出并保留静态壁纸");
    POINT p;GetCursorPos(&p);SetForegroundWindow(mainWin);
    auto cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,p.x,p.y,0,mainWin,nullptr);
    DestroyMenu(m);PostMessageW(mainWin,WM_NULL,0,0);
    if(cmd)action(cmd);
}
static void editLayout(){
    if(!online::edit)return;
    HFONT f=CreateFontW(-int(14*scale),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    SendMessageW(online::edit,WM_SETFONT,(WPARAM)f,TRUE);
    if(online::editFont)DeleteObject(online::editFont);
    online::editFont=f;
    MoveWindow(online::edit,int(518*scale),int(84*scale),int(111*scale),int(21*scale),TRUE);
}
static void sizePanel(UINT dpi,RECT* suggested=nullptr){
    scale=dpi/96.f;RECT r=monitorRect(true);
    scale=std::min({scale,float(r.right-r.left-24)/WW,float(r.bottom-r.top-64)/HH});
    RECT a{0,0,LONG(WW*scale+.5f),LONG(HH*scale+.5f)};
    AdjustWindowRectExForDpi(&a,GetWindowLongW(mainWin,GWL_STYLE),FALSE,0,dpi);
    int width=a.right-a.left,height=a.bottom-a.top;
    SetWindowPos(mainWin,nullptr,suggested?suggested->left:(r.left+r.right-width)/2,
        suggested?suggested->top:(r.top+r.bottom-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
    editLayout();
}
static LRESULT CALLBACK panelProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(taskbar && msg==taskbar && mainWin){addTray();PostMessageW(h,REBUILD,0,0);return 0;}
    switch(msg){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        gallery(dc,ps.rcPaint);EndPaint(h,&ps);return 0;
    }
    case WM_CTLCOLOREDIT:{
        HDC dc=(HDC)w;SetTextColor(dc,RGB(243,248,251));SetBkColor(dc,RGB(27,43,55));
        SetDCBrushColor(dc,RGB(27,43,55));return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_COMMAND:
        if(HIWORD(w)==EN_CHANGE&&(HWND)l==online::edit&&online::browsing){
            wchar_t text[90]{};GetWindowTextW(online::edit,text,90);
            online::search=text;infoLine.clear();filterPage();
        }return 0;
    case posters::Ready:
        if(w<6&&IsWindowVisible(h)){
            if(auto img=posters::worker.take(int(w),unsigned(l))){
                posters::slots[w].set(std::move(img));invalidateItem(int(w));
            }
        }
        return 0;
    case online::IMAGE:
        if(IsWindowVisible(h)&&online::browsing&&w<online::count){
            failedPreview[w]=static_cast<online::Result>(l);
            for(int n=0;n<6&&page*6+n<itemCount();n++)if(online::rows[page*6+n]==int(w)){
                if(l==online::Ok)requestPoster(n);
                else invalidateItem(n);
            }
        }return 0;
    case online::PROGRESS:
        if(IsWindowVisible(h)&&online::browsing){
            for(int n=0;n<6&&page*6+n<itemCount();n++)if(online::rows[page*6+n]==int(w)){
                invalidateArea(34+(n%3)*234,158+(n/3)*167,108,26);break;
            }
        }
        return 0;
    case online::COMPLETE:downloaded(int(w),static_cast<online::Result>(l));return 0;
    case WM_MOUSEMOVE:{
        int i=hit(int(GET_X_LPARAM(l)/scale),int(GET_Y_LPARAM(l)/scale));
        if(i!=hover){invalidateItem(hover);hover=i;invalidateItem(i);}
        if(i!=-1)SetCursor(LoadCursorW(nullptr,IDC_HAND));
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);return 0;
    }
    case WM_MOUSELEAVE:invalidateItem(hover);hover=-1;return 0;
    case WM_LBUTTONUP:SetFocus(h);action(hit(int(GET_X_LPARAM(l)/scale),int(GET_Y_LPARAM(l)/scale)));return 0;
    case WM_MOUSEWHEEL:turnPage(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1);return 0;
    case WM_KEYDOWN:
        if(w==VK_ESCAPE){if(current.empty()&&online::queue.empty())action(29);else hide();}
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
    case still::Failed:if(!quitting&&still::queue.current(unsigned(w)))stillFailed();return 0;
    case Playback::Finished:playbackEnded();return 0;
    case WM_TIMER:
        if(w==1&&!changing){
            if(!registered)addTray();
            playbackEnded();
            updatePause();
            if(minutes && list.size()>1 && player && !hold() && clockNow()>=nextChange &&
               !IsWindowVisible(mainWin) && online::queue.empty() && !retry)advance();
        }else if(w==2&&!changing){
            KillTimer(h,2);retry=false;release();updatePause();
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case REBUILD:
        if(!quitting){retry=true;if(player)player->control(true,false);SetTimer(h,2,1100,nullptr);}return 0;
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
    case WM_CLOSE:if((!current.empty()||!online::queue.empty())&&registered)hide();else action(29);return 0;
    case WM_ENDSESSION:if(!w)return 0;[[fallthrough]];
    case WM_DESTROY:
        quitting=true;online::stop=true;release();clearImages();Shell_NotifyIconW(NIM_DELETE,&tray);
        WTSUnRegisterSessionNotification(h);if(powerNotify)UnregisterPowerSettingNotification(powerNotify);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    const bool atLogin=argv && argc==2 && !wcscmp(argv[1],login::argument);
    fs::path selected;
    if(argv&&argc>=2&&movie(argv[1]))selected=argv[1];
    LocalFree(argv);
    if(auto h=FindWindowW(panelClass,nullptr)){
        if(!atLogin)PostMessageW(h,WM_APP+11,0,0);
        return 0;
    }
    login::restore.quiet=atLogin;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetErrorMode(SEM_FAILCRITICALERRORS);av_log_set_level(AV_LOG_ERROR);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    G::GdiplusStartupInput input;ULONG_PTR token=0;G::GdiplusStartup(&token,&input,nullptr);
    wchar_t file[4096]={};GetModuleFileNameW(nullptr,file,4096);
    login::executable=file;appDir=login::executable.parent_path();
    wchar_t local[MAX_PATH]={};SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local);
    ini=fs::path(local)/L"BreezeWall"/L"settings.ini";
    std::error_code ec;fs::create_directories(ini.parent_path(),ec);
    if(!existsFile(ini)){
        std::ofstream config(ini,std::ios::binary);config.write("\xff\xfe",2);
    }
    online::init();
    auto period=get(L"Minutes");
    for(int m:{5,15,30,60})if(period==std::to_wstring(m))minutes=m;
    shuffle=get(L"Shuffle")==L"1";nextChange=clockNow()+minutes*60;
    cap=rates::saved(get(L"Cap"));
    autoPause=get(L"AutoPause")!=L"0";forcedSoft=get(L"CPU")==L"1";current=get(L"File");
    adaptive=get(L"Adaptive")==L"1";
    if(!selected.empty())current=selected;
    taskbar=RegisterWindowMessageW(L"TaskbarCreated");
    icon=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,0,0,LR_DEFAULTSIZE|LR_SHARED);
    WNDCLASSW wc{};wc.hInstance=instance;wc.hIcon=icon;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpfnWndProc=wallpaperProc;wc.lpszClassName=surfaceClass;RegisterClassW(&wc);
    wc.lpfnWndProc=panelProc;wc.lpszClassName=panelClass;RegisterClassW(&wc);
    mainWin=CreateWindowExW(0,panelClass,L"微澜  ·  BreezeWall",WS_OVERLAPPED|WS_CLIPCHILDREN|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,740,520,nullptr,nullptr,instance,nullptr);
    if(!mainWin)return 2;
    online::edit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL|WS_TABSTOP,0,0,0,0,mainWin,nullptr,instance,nullptr);
    SendMessageW(online::edit,EM_SETLIMITTEXT,80,0);
    SendMessageW(online::edit,EM_SETCUEBANNER,TRUE,(LPARAM)L"搜索地点");
    BOOL dark=TRUE;DwmSetWindowAttribute(mainWin,20,&dark,sizeof(dark));sizePanel(GetDpiForWindow(mainWin));
    DragAcceptFiles(mainWin,TRUE);
    WTSRegisterSessionNotification(mainWin,NOTIFY_FOR_THIS_SESSION);
    powerNotify=RegisterPowerSettingNotification(mainWin,&GUID_CONSOLE_DISPLAY_STATE,DEVICE_NOTIFY_WINDOW_HANDLE);
    addTray();SetTimer(mainWin,1,800,nullptr);
    if(atLogin && !existsFile(current)){
        infoLine=current.empty()?L"请选择一段视频，下次登录后会自动播放":L"找不到上次的壁纸，请重新选择视频";
        current.clear();
    }else discover();
    if(atLogin){first=false;updatePause();}
    else if(!current.empty()&&registered){if(launch()&&player->hardware)notice(L"已恢复上次的壁纸。单击托盘图标可更换。");}
    else show();
    MSG m{};
    while(!quitting&&GetMessageW(&m,nullptr,0,0)>0){
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    release();
    still::queue.finish();
    posters::worker.finish();clearImages(true);
    online::finish();
    G::GdiplusShutdown(token);CoUninitialize();return 0;
}
