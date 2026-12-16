#pragma once
#include <gdiplus.h>
namespace G=Gdiplus;
static constexpr int WW=740,HH=494;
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
    std::sort(list.begin(),list.end());
    auto it=std::find(list.begin(),list.end(),current);
    if(it!=list.end())page=int(it-list.begin())/6;
}
static void discover(){
    if(existsFile(current)){scan(current.parent_path());return;}
    if(!current.empty()){scan(current.parent_path());current.clear();if(!list.empty())return;}
    for(auto dir:{appDir,appDir.parent_path(),appDir.root_path()}){
        for(auto rel:{L"Mac 4K 壁纸\\动态视频",L"动态视频",L"Videos",L""}){
            scan(rel[0]?dir/rel:dir);if(!list.empty())return;
        }
    }
}
static G::Bitmap* preview(int slot){
    if(!built[slot]){
        built[slot]=true;
        auto fn=list[page*6+slot].stem().wstring()+L".jpg";
        auto file=folder.parent_path()/L"静态图片"/fn;
        if(!existsFile(file))file=folder/fn;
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
    if(y>=22&&y<62&&x>=570&&x<714)return 10;
    for(int i=0;i<6&&page*6+i<(int)list.size();i++){
        int a=26+(i%3)*234,b=86+(i/3)*167;
        if(x>=a&&x<a+220&&y>=b&&y<b+154)return i;
    }
    if(y>=433&&y<474){
        if(x>=86&&x<248)return 20+(x-86)/54;
        if(x>=264&&x<380)return 24;
        if(x>=396&&x<504)return 25;
        if(x>=570&&x<608 &&page>0)return 11;
        if(x>=675&&x<714 &&(page+1)*6<(int)list.size())return 12;
    }
    if(list.empty() && x>=270&&x<470&&y>=240&&y<=290)return 10;
    return -1;
}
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
    label(runtimeText()+(current.empty()?L"":L"   /   "+current.stem().wstring()),25,49,528,25,13,muted);
    box(570,22,144,40,11,hover==10?0xffaeffdf:mint);label(L"＋  打开视频",570,22,144,40,15,0xff102a2d,true,true);
    if(list.empty()){
        box(26,86,688,320,18,card);label(L"从本地视频开始",26,164,688,40,23,ink,true,true);
        label(L"可拖入 MOV 或 MP4 文件，支持 H.265 和 H.264",26,204,688,32,14,muted,true);
        box(270,240,200,50,12,hover==10?hot:0xff223e49);label(L"选择视频文件",270,240,200,50,15,mint,true);
    }
    for(int i=0;i<6&&page*6+i<(int)list.size();i++){
        int x=26+(i%3)*234,y=86+(i/3)*167;
        auto p=list[page*6+i];bool on=p==current;
        if(on||hover==i)box(x-2,y-2,224,158,13,on?mint:0xff557784);
        box(x,y,220,154,11,hover==i?hot:card);
        if(auto img=preview(i)){
            G::GraphicsPath clip;clip.AddArc(x,y,20,20,180,90);clip.AddArc(x+200,y,20,20,270,90);
            clip.AddLine(x+220,y+12,x+220,y+119);clip.AddLine(x+220,y+119,x,y+119);clip.CloseFigure();
            g.SetClip(&clip);g.DrawImage(img,x,y-2,220,124);g.ResetClip();
        }else{
            label(L"▶",x,y,220,118,28,mint,true);
        }
        label(p.stem().wstring(),x+9,y+119,198,34,14,on?mint:ink);
        if(on||hover==i){
            box(x+10,y+10,66,25,8,0xe810212a);
            label(on?L"已选择":L"应用",x+10,y+10,66,25,12,mint,true);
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
    label(L"‹",570,431,38,40,22,page?ink:muted,true);label(L"›",675,431,39,40,22,(page+1)*6<(int)list.size()?ink:muted,true);
    label(std::to_wstring(page+1)+L" / "+std::to_wstring(std::max(1,int(list.size()+5)/6)),608,433,67,40,13,muted,true);
    }
    G::Graphics screen(dc);screen.DrawImage(&back,0,0,width,height);
}
