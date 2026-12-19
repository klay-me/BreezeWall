#pragma once
#include <gdiplus.h>
#include "online.h"
#include "startup.h"
namespace G=Gdiplus;
static constexpr int WW=740,HH=558;
static float scale=1;
static int page=0,hover=-1;
static fs::path current,folder;
static std::vector<fs::path> list;
static int cap=rates::normal;
static constexpr int rateX=78,rateWidth=44;
static bool adaptive=false;
static bool manual=false,autoPause=true,locked=false,monitorOff=false,forcedSoft=false,covered=false;
static std::unique_ptr<Playback> player;
static S runtimeText(){
    if(current.empty())return L"选择一个视频，设为主屏幕壁纸";
    if(manual)return L"已暂停";
    if(locked||monitorOff||covered)return L"后台暂停";
    if(!player)return L"尚未播放";
    if(player->dimmed)return L"硬件解码  ·  遮挡节能 30 帧";
    return player->hardware?L"硬件解码  ·  D3D11":L"软件解码  ·  兼容模式 30 帧";
}
static void clearImages(bool releaseMemory=false);
static bool movie(const fs::path& p){
    auto e=p.extension().wstring();
    return !_wcsicmp(e.c_str(),L".mov")||!_wcsicmp(e.c_str(),L".mp4")||!_wcsicmp(e.c_str(),L".m4v");
}
static bool existsFile(const fs::path& p){std::error_code ec;return fs::is_regular_file(p,ec);}
static void scan(const fs::path& dir){
    folder=dir;list.clear();clearImages();page=0;
    std::error_code ec;
    for(fs::directory_iterator it(dir,ec),end; !ec&&it!=end;it.increment(ec)){
        auto p=it->path();
        if(movie(p)&&!p.filename().wstring().starts_with(L"._")&&existsFile(p))list.push_back(p);
    }
    if(dir!=online::downloads){
        ec.clear();
        for(fs::directory_iterator it(online::downloads,ec),end;!ec&&it!=end;it.increment(ec)){
            auto p=it->path();
            if(movie(p)&&!p.filename().wstring().starts_with(L"._")&&existsFile(p))list.push_back(p);
        }
    }
    std::sort(list.begin(),list.end());
    auto it=std::find(list.begin(),list.end(),current);
    if(it!=list.end())page=int(it-list.begin())/6;
}
static void discover(){
    auto remembered=fs::path(get(L"LocalFolder"));
    auto hasLocal=[](){
        return std::any_of(list.begin(),list.end(),[](auto& p){return p.parent_path()!=online::downloads;});
    };
    const bool valid=existsFile(current);
    if(valid&&current.parent_path()!=online::downloads){scan(current.parent_path());return;}
    if(!remembered.empty()){scan(remembered);if(hasLocal()){if(!valid)current.clear();return;}}
    if(!valid&&!current.empty()){
        scan(current.parent_path());current.clear();if(hasLocal())return;
    }
    for(auto dir:{appDir,appDir.parent_path(),appDir.root_path()}){
        for(auto rel:{L"Mac 4K 壁纸\\动态视频",L"动态视频",L"Videos",L""}){
            scan(rel[0]?dir/rel:dir);
            if(hasLocal()){save(L"LocalFolder",folder.wstring());return;}
        }
    }
    scan(online::downloads);
}
static int itemCount(){return int(online::browsing?online::rows.size():list.size());}
static fs::path posterFor(const fs::path& moviePath){
    if(moviePath.empty())return {};
    auto dir=moviePath.parent_path(),stem=moviePath.stem();
    for(const auto& parent:{dir.parent_path()/L"静态图片",dir}){
        for(auto ext:{L".jpg",L".jpeg",L".png"}){
            auto file=parent/stem;
            file+=ext;
            if(existsFile(file))return file;
        }
    }
    return {};
}
#include "posters.h"
// Draw at a stable origin, even for small damage rectangles. Reuse one
// top-down DIB while the panel is open and copy only dirty pixels to the DC.
class PanelBuffer {
    HDC memory=nullptr;
    HBITMAP dib=nullptr;
    HGDIOBJ previous=nullptr;
    int w=0,h=0;
    BYTE* pixels=nullptr;
public:
    ~PanelBuffer(){clear();}
    void clear(){
        if(memory&&previous)SelectObject(memory,previous);
        if(dib)DeleteObject(dib);
        if(memory)DeleteDC(memory);
        previous=nullptr;dib=nullptr;memory=nullptr;pixels=nullptr;
    }
    BYTE* acquire(HDC dc,int width,int height){
        if(pixels&&w==width&&h==height){GdiFlush();return pixels;}
        clear();w=width;h=height;
        BITMAPINFO info{};
        auto& bi=info.bmiHeader;
        bi.biSize=sizeof(bi);bi.biWidth=w;bi.biHeight=-h;bi.biPlanes=1;bi.biBitCount=32;
        memory=CreateCompatibleDC(dc);
        void* data=nullptr;
        dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
        if(memory&&dib)previous=SelectObject(memory,dib);
        if(!previous){clear();return nullptr;}
        return pixels=static_cast<BYTE*>(data);
    }
    void copy(HDC dc,RECT r){
        BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,memory,r.left,r.top,SRCCOPY);
    }
};
static PanelBuffer panelBuffer;
static void clearImages(bool releaseMemory){
    posters::worker.reset(releaseMemory);
    for(auto& slot:posters::slots)slot.set();
    if(releaseMemory)panelBuffer.clear();
}
static void requestPoster(int slot){
    const int row=page*6+slot;
    if(row>=itemCount())return;
    const int id=online::browsing?online::rows[row]:-1;
    try{posters::worker.schedule(slot,id,id>=0?online::available[id]:list[row]);}
    catch(const std::exception&){}
}
static void invalidateArea(int x,int y,int w,int h){
    RECT r{LONG(x*scale)-2,LONG(y*scale)-2,LONG((x+w)*scale)+2,LONG((y+h)*scale)+2};
    InvalidateRect(mainWin,&r,FALSE);
}
static void invalidateItem(int item){
    if(item<0)return;
    if(item>=50&&item<56)item-=50;
    if(item<6)invalidateArea(23+(item%3)*234,147+(item/3)*167,226,160);
    else if(item==10&&itemCount()==0)invalidateArea(0,0,WW,HH);
    else if(item==10||item==31)invalidateArea(424,15,294,49);
    else if(item==11||item==12||(item>=20&&item<=25))invalidateArea(18,493,700,50);
    else invalidateArea(18,73,700,72);
}
static int hit(int x,int y){
    using namespace online;
    if(y>=19&&y<59){
        if(x>=570&&x<714)return 10;
        if(x>=428&&x<558)return 31;
    }
    if(y>=77&&y<111){
        if(browsing){
            if(x>=26&&x<26+8*60)return 40+(x-26)/60;
            if(x>=643&&x<714)return 49;
        }else{
            if(x>=26&&x<142)return 30;
            if(x>=154&&x<302)return 32;
            if(x>=314&&x<562)return 36;
            if(x>=574&&x<714)return 33;
        }
    }
    if(!queue.empty()&&y>=113&&y<143&&x>=612&&x<714)return 34;
    for(int i=0;i<6&&page*6+i<itemCount();i++){
        int a=26+(i%3)*234,b=150+(i/3)*167;
        if(x>=a&&x<a+220&&y>=b&&y<b+154){
            if(browsing&&x>=a+176&&y<b+42)return 50+i;
            return i;
        }
    }
    if(y>=497&&y<538){
        if(x>=rateX&&x<rateX+rateWidth*int(std::size(rates::options)))return 20+(x-rateX)/rateWidth;
        if(x>=264&&x<380)return 24;
        if(x>=396&&x<504)return 25;
        if(x>=570&&x<608 &&page>0)return 11;
        if(x>=675&&x<714 &&(page+1)*6<itemCount())return 12;
    }
    if(!browsing&&list.empty() && x>=270&&x<470&&y>=304&&y<=354)return 10;
    return -1;
}
static int minutes=0;
static double nextChange=0;
static bool shuffle=false;
static S infoLine;
static std::array<online::Result,online::count> failedPreview{};
static S taskLabel(int id){
    if(auto job=online::queue.current(id)){
        if(job->cancel)return L"取消中…";
        return L"下载中  "+std::to_wstring(job->percent.load())+L"%";
    }
    return L"等待下载";
}
static void gallery(HDC dc,RECT dirty){
    RECT rc{};
    if(!GetClientRect(mainWin,&rc)||!IntersectRect(&dirty,&dirty,&rc))return;
    auto pixels=panelBuffer.acquire(dc,rc.right,rc.bottom);
    if(!pixels)return;
    G::Bitmap back(rc.right,rc.bottom,rc.right*4,PixelFormat32bppPARGB,pixels);
    {
    G::Graphics g(&back);
    G::Rect update(dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top);
    g.SetClip(update);
    G::SolidBrush bg(G::Color(0xff101a22));g.FillRectangle(&bg,update);
    g.SetSmoothingMode(G::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(G::TextRenderingHintAntiAliasGridFit);
    g.ScaleTransform(scale,scale);
    int offset=0;
    auto intersects=[&](int x,int y,int w,int h){
        return (x+w+2)*scale>=dirty.left&&(x-2)*scale<=dirty.right&&
               (y+offset+h+2)*scale>=dirty.top&&(y+offset-2)*scale<=dirty.bottom;
    };
    const auto ink=0xfff2f8fa,muted=0xff9cafbd,mint=0xff80e7cd,card=0xff1b2b37,hot=0xff2b414e;
    auto box=[&](int x,int y,int w,int h,int r,unsigned c){
        if(!intersects(x,y,w,h))return;
        G::GraphicsPath p;int d=r*2;
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90);p.AddArc(x,y+h-d,d,d,90,90);p.CloseFigure();
        G::SolidBrush b{G::Color(c)};g.FillPath(&b,&p);
    };
    auto label=[&](S s,int x,int y,int w,int h,int size,unsigned c,bool center=false,bool bold=false){
        if(!intersects(x,y,w,h))return;
        G::Font f(L"Microsoft YaHei UI",float(size),bold?G::FontStyleBold:G::FontStyleRegular,G::UnitPixel);
        G::SolidBrush b{G::Color(c)};G::StringFormat fmt;
        fmt.SetAlignment(center?G::StringAlignmentCenter:G::StringAlignmentNear);fmt.SetLineAlignment(G::StringAlignmentCenter);
        fmt.SetFormatFlags(G::StringFormatFlagsNoWrap);fmt.SetTrimming(G::StringTrimmingEllipsisCharacter);
        g.DrawString(s.c_str(),-1,&f,G::RectF(float(x),float(y),float(w),float(h)),&fmt,&b);
    };
    label(L"微澜",24,14,76,39,26,ink,false,true);
    label(L"BREEZEWALL",94,19,140,34,13,mint,false,true);
    label(runtimeText()+(current.empty()?L"":L"   /   "+current.stem().wstring()),25,49,385,23,13,muted);
    box(570,19,144,40,11,hover==10?0xffaeffdf:mint);label(L"＋  打开视频",570,19,144,40,15,0xff102a2d,true,true);
    using namespace online;
    box(428,19,130,40,11,hover==31?hot:0xff203b42);
    label(browsing?L"‹  本地壁纸":L"下载中心  ›",428,19,130,40,15,mint,true,true);
    if(browsing){
        const wchar_t* names[]={L"全部",L"风光",L"城市",L"水下",L"地球",L"Mac",L"收藏",L"已有"};
        for(int i=0;i<8;i++){
            int x=26+60*i;
            box(x,77,56,34,9,category==i?mint:hover==40+i?hot:card);
            label(names[i],x,77,56,34,13,category==i?0xff102a2d:ink,true);
        }
        box(512,77,123,34,8,card);
        box(643,77,71,34,8,hover==49?hot:card);
        label(sortBy==1?L"小到大":sortBy==2?L"大到小":L"排序",643,77,71,34,13,ink,true);
    }else{
        box(26,77,116,34,9,hover==30?hot:card);label(L"下一张  ›",26,77,116,34,14,ink,true);
        box(154,77,148,34,9,hover==32?hot:card);
        label(minutes?(shuffle?S(L"随机 "):S(L"顺序 "))+std::to_wstring(minutes)+L" 分钟":L"定时轮换  ·  关",154,77,148,34,13,minutes?mint:ink,true);
        box(314,77,248,34,9,hover==36?hot:card);
        label(login::caption(),314,77,248,34,13,login::state==login::State::On?mint:ink,true);
        box(574,77,140,34,9,hover==33?hot:card);label(L"打开下载文件夹",574,77,140,34,13,ink,true);
    }
    if(!queue.empty()){
        label(L"下载中  "+std::to_wstring(queue.running())+L"    ·    排队  "+std::to_wstring(queue.waiting()),
              25,113,159,30,13,mint);
        label(infoLine.empty()?L"点击任务可单独取消":infoLine,186,113,420,30,12,muted);
        box(612,115,102,26,8,hover==34?hot:card);
        label(L"查看任务  ▾",612,113,102,30,13,mint,true);
    }else{
        S msg=browsing?L"点击下载并应用   ·   星标收藏   ·   右侧可搜索":L"点击应用   ·   滚轮翻页   ·   右键托盘图标管理播放";
        label(infoLine.empty()?msg:infoLine,25,113,587,30,12,infoLine.empty()?muted:mint);
        label(std::to_wstring(itemCount())+L" 段",616,113,98,30,12,muted,true);
    }
    g.TranslateTransform(0,64);
    offset=64;
    if(itemCount()==0){
        box(26,86,688,320,18,card);
        label(browsing?L"没有找到匹配的壁纸":L"从本地视频开始",26,164,688,40,23,ink,true,true);
        label(browsing?L"切换分类或清空搜索框再试":L"拖入 MOV 或 MP4 文件，也可打开右上角的下载中心",26,204,688,32,14,muted,true);
        if(!browsing){box(270,240,200,50,12,hover==10?hot:0xff223e49);label(L"选择视频文件",270,240,200,50,15,mint,true);}
    }
    for(int i=0;i<6&&page*6+i<itemCount();i++){
        int x=26+(i%3)*234,y=86+(i/3)*167,row=page*6+i;
        if(!intersects(x-2,y-2,224,158))continue;
        int id=browsing?rows[row]:-1;
        auto p=browsing?available[id]:list[row];bool on=!p.empty()&&p==current;
        if(on||hover==i)box(x-2,y-2,224,158,13,on?mint:0xff557784);
        box(x,y,220,154,11,hover==i?hot:card);
        if(auto img=posters::slots[i].bitmap.get()){
            G::GraphicsPath clip;clip.AddArc(x,y,20,20,180,90);clip.AddArc(x+200,y,20,20,270,90);
            clip.AddLine(x+220,y+12,x+220,y+119);clip.AddLine(x+220,y+119,x,y+119);clip.CloseFigure();
            auto state=g.Save();
            g.SetClip(&clip,G::CombineModeIntersect);g.DrawImage(img,x,y-2,220,124);g.Restore(state);
        }else if(browsing){
            label(failedPreview[id]==Certificate?L"证书验证失败":
                failedPreview[id]!=Ok?L"预览暂不可用":L"加载预览中…",x,y,220,118,13,muted,true);
        }else label(L"▶",x,y,220,118,28,mint,true);
        label(browsing?S(catalog[id].title):p.stem().wstring(),x+9,y+119,browsing?133:198,34,14,on?mint:ink);
        if(browsing){
            label(std::to_wstring((catalog[id].size+500000)/1000000)+L" MB",x+140,y+119,77,34,12,muted,true);
            box(x+179,y+7,34,30,9,hover==50+i?hot:0xdd0c212b);
            label(stars[id]?L"★":L"☆",x+179,y+6,34,30,19,stars[id]?0xffffcf77:ink,true);
        }
        if(on||hover==i||browsing){
            S tag=on?L"已选择":L"应用";
            const bool busy=browsing&&queue.contains(id);
            if(busy)tag=taskLabel(id);
            else if(browsing&&!on)tag=p.empty()?L"↓ 下载":L"本地可用";
            int width=busy?108:72;
            box(x+8,y+8,width,26,8,0xdf10212a);label(tag,x+8,y+8,width,26,12,mint,true);
            if(busy&&hover==i){
                box(x+8,y+81,86,28,8,0xee10212a);
                label(L"取消任务",x+8,y+81,86,28,12,0xffffcb98,true);
            }
        }
    }
    box(rateX,433,rateWidth*int(std::size(rates::options)),40,11,card);
    for(int i=0;i<int(std::size(rates::options));i++){
        int n=rates::options[i],x=rateX+i*rateWidth;
        if(cap==n||hover==20+i)box(x+2,436,rateWidth-4,34,8,cap==n?mint:hot);
        label(std::to_wstring(n),x,433,rateWidth,40,14,cap==n?0xff112b36:ink,true,true);
    }
    box(264,433,116,40,10,hover==24?hot:card);
    label(autoPause?L"自动暂停  开":L"自动暂停  关",264,433,116,40,13,autoPause?mint:muted,true);
    box(396,433,108,40,10,hover==25?hot:card);label(manual?L"继续播放":L"暂停播放",396,433,108,40,13,ink,true);
    label(L"帧 / 秒",21,433,51,40,12,muted,true);
    box(570,433,38,40,10,hover==11?hot:card);box(675,433,39,40,10,hover==12?hot:card);
    label(L"‹",570,431,38,40,22,page?ink:muted,true);label(L"›",675,431,39,40,22,(page+1)*6<itemCount()?ink:muted,true);
    label(std::to_wstring(page+1)+L" / "+std::to_wstring(std::max(1,int(itemCount()+5)/6)),608,433,67,40,13,muted,true);
    }
    panelBuffer.copy(dc,dirty);
}
