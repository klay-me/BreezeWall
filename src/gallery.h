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
static std::unique_ptr<G::Bitmap> thumbs[6];
static bool built[6]={};
static int cap=30;
static bool manual=false,autoPause=true,locked=false,monitorOff=false,forcedSoft=false,covered=false;
static std::unique_ptr<Player> player;
static S runtimeText(){
    if(current.empty())return L"选择一个视频，设为主屏幕壁纸";
    if(manual)return L"已暂停";
    if(locked||monitorOff||covered)return L"后台暂停";
    if(!player)return L"尚未播放";
    return player->d?L"硬件解码  ·  D3D11":L"软件解码  ·  兼容模式";
}
static void clearImages(){
    for(int i=0;i<6;i++){thumbs[i].reset();built[i]=false;}
}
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
    auto fn=moviePath.stem().wstring()+L".jpg";
    auto dir=moviePath.parent_path();
    auto file=dir.parent_path()/L"静态图片"/fn;
    if(!existsFile(file))file=dir/fn;
    return file;
}
static G::Bitmap* preview(int slot){
    if(!built[slot]){
        built[slot]=true;
        int row=page*6+slot;
        int id=online::browsing?online::rows[row]:-1;
        auto path=id>=0?online::available[id]:list[row];
        auto file=posterFor(path);
        if(!existsFile(file)){
            if(id<0)id=online::matchLocal(path);
            if(id>=0)file=online::thumb(id);
        }
        if(existsFile(file)){
            G::Bitmap jpg(file.c_str());
            if(jpg.GetLastStatus()==G::Ok && jpg.GetWidth() && jpg.GetHeight()){
                auto small=std::make_unique<G::Bitmap>(448,252,PixelFormat32bppPARGB);
                G::Graphics g(small.get());g.SetInterpolationMode(G::InterpolationModeHighQualityBilinear);
                g.DrawImage(&jpg,0,0,448,252);
                thumbs[slot]=std::move(small);
            }
        }
    }
    return thumbs[slot].get();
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
    if(active>=0&&y>=113&&y<143&&x>=636&&x<714)return 34;
    for(int i=0;i<6&&page*6+i<itemCount();i++){
        int a=26+(i%3)*234,b=150+(i/3)*167;
        if(x>=a&&x<a+220&&y>=b&&y<b+154){
            if(browsing&&x>=a+176&&y<b+42)return 50+i;
            return i;
        }
    }
    if(y>=497&&y<538){
        if(x>=86&&x<248)return 20+(x-86)/54;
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
static std::array<bool,online::count> failedPreview{};
static void gallery(HDC dc,int width,int height){
    G::Bitmap back(width,height,PixelFormat32bppPARGB);
    {
    G::Graphics g(&back);g.SetSmoothingMode(G::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(G::TextRenderingHintAntiAliasGridFit);
    g.Clear(G::Color(0xff101a22));g.ScaleTransform(scale,scale);
    const auto ink=0xfff2f8fa,muted=0xff9cafbd,mint=0xff80e7cd,card=0xff1b2b37,hot=0xff2b414e;
    auto box=[&](int x,int y,int w,int h,int r,unsigned c){
        G::GraphicsPath p;int d=r*2;
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90);p.AddArc(x,y+h-d,d,d,90,90);p.CloseFigure();
        G::SolidBrush b{G::Color(c)};g.FillPath(&b,&p);
    };
    auto label=[&](S s,int x,int y,int w,int h,int size,unsigned c,bool center=false,bool bold=false){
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
    if(active>=0){
        int pct=progress;
        label(S(catalog[active].title)+L"   ·   "+std::to_wstring(pct)+L"%",25,113,270,30,13,mint);
        box(306,126,320,5,2,hot);if(pct>0)box(306,126,std::max(5,pct*320/100),5,2,mint);
        label(cancel?L"取消中":L"取消下载",637,113,77,30,13,0xffffcb98,true);
    }else{
        S msg=browsing?L"点击下载并应用   ·   星标收藏   ·   右侧可搜索":L"点击应用   ·   滚轮翻页   ·   右键托盘图标管理播放";
        label(infoLine.empty()?msg:infoLine,25,113,587,30,12,infoLine.empty()?muted:mint);
        label(std::to_wstring(itemCount())+L" 段",616,113,98,30,12,muted,true);
    }
    g.TranslateTransform(0,64);
    if(itemCount()==0){
        box(26,86,688,320,18,card);
        label(browsing?L"没有找到匹配的壁纸":L"从本地视频开始",26,164,688,40,23,ink,true,true);
        label(browsing?L"切换分类或清空搜索框再试":L"拖入 MOV 或 MP4 文件，也可打开右上角的下载中心",26,204,688,32,14,muted,true);
        if(!browsing){box(270,240,200,50,12,hover==10?hot:0xff223e49);label(L"选择视频文件",270,240,200,50,15,mint,true);}
    }
    for(int i=0;i<6&&page*6+i<itemCount();i++){
        int x=26+(i%3)*234,y=86+(i/3)*167,row=page*6+i;
        int id=browsing?rows[row]:-1;
        auto p=browsing?available[id]:list[row];bool on=!p.empty()&&p==current;
        if(on||hover==i)box(x-2,y-2,224,158,13,on?mint:0xff557784);
        box(x,y,220,154,11,hover==i?hot:card);
        if(auto img=preview(i)){
            G::GraphicsPath clip;clip.AddArc(x,y,20,20,180,90);clip.AddArc(x+200,y,20,20,270,90);
            clip.AddLine(x+220,y+12,x+220,y+119);clip.AddLine(x+220,y+119,x,y+119);clip.CloseFigure();
            g.SetClip(&clip);g.DrawImage(img,x,y-2,220,124);g.ResetClip();
        }else if(browsing){
            label(failedPreview[id]?L"预览暂不可用":L"加载预览中…",x,y,220,118,13,muted,true);
        }else label(L"▶",x,y,220,118,28,mint,true);
        label(browsing?S(catalog[id].title):p.stem().wstring(),x+9,y+119,browsing?133:198,34,14,on?mint:ink);
        if(browsing){
            label(std::to_wstring((catalog[id].size+500000)/1000000)+L" MB",x+140,y+119,77,34,12,muted,true);
            box(x+179,y+7,34,30,9,hover==50+i?hot:0xdd0c212b);
            label(stars[id]?L"★":L"☆",x+179,y+6,34,30,19,stars[id]?0xffffcf77:ink,true);
        }
        if(on||hover==i||browsing){
            S tag=on?L"已选择":L"应用";
            if(browsing&&!on)tag=id==active?L"下载中":p.empty()?L"↓ 下载":L"本地可用";
            box(x+8,y+8,72,26,8,0xdf10212a);label(tag,x+8,y+8,72,26,12,mint,true);
        }
    }
    box(86,433,162,40,11,card);
    for(int i=0;i<3;i++){
        int n=15<<i,x=86+i*54;
        if(cap==n||hover==20+i)box(x+3,436,48,34,8,cap==n?mint:hot);
        label(std::to_wstring(n),x,433,54,40,14,cap==n?0xff112b36:ink,true,true);
    }
    box(264,433,116,40,10,hover==24?hot:card);
    label(autoPause?L"自动暂停  开":L"自动暂停  关",264,433,116,40,13,autoPause?mint:muted,true);
    box(396,433,108,40,10,hover==25?hot:card);label(manual?L"继续播放":L"暂停播放",396,433,108,40,13,ink,true);
    label(L"帧 / 秒",22,433,57,40,12,muted,true);
    box(570,433,38,40,10,hover==11?hot:card);box(675,433,39,40,10,hover==12?hot:card);
    label(L"‹",570,431,38,40,22,page?ink:muted,true);label(L"›",675,431,39,40,22,(page+1)*6<itemCount()?ink:muted,true);
    label(std::to_wstring(page+1)+L" / "+std::to_wstring(std::max(1,int(itemCount()+5)/6)),608,433,67,40,13,muted,true);
    }
    G::Graphics screen(dc);screen.DrawImage(&back,0,0,width,height);
}
