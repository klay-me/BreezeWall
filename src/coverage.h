#pragma once
#include <windows.h>
#include <algorithm>
#include <vector>

// Work in physical pixels, clipped to the primary monitor's work area.
// Subtracting regions counts overlapping windows only once.
class DesktopCoverage {
    RECT work;
    HRGN visible,window;
    int state=SIMPLEREGION;
    static long long area(const RECT& r){
        return static_cast<long long>(r.right-r.left)*(r.bottom-r.top);
    }
public:
    explicit DesktopCoverage(RECT bounds):work(bounds),visible(CreateRectRgnIndirect(&work)),window(CreateRectRgn(0,0,0,0)){
        if(!visible||!window||IsRectEmpty(&work))state=ERROR;
    }
    DesktopCoverage(const DesktopCoverage&)=delete;
    ~DesktopCoverage(){if(window)DeleteObject(window);if(visible)DeleteObject(visible);}
    bool subtract(RECT r){
        if(state==ERROR||state==NULLREGION)return false;
        RECT clip;
        if(!IntersectRect(&clip,&r,&work))return true;
        // Tolerate the same outer frame inset as the original fullscreen check.
        if(clip.left<=work.left+3)clip.left=work.left;
        if(clip.top<=work.top+3)clip.top=work.top;
        if(clip.right>=work.right-3)clip.right=work.right;
        if(clip.bottom>=work.bottom-3)clip.bottom=work.bottom;
        if(!SetRectRgn(window,clip.left,clip.top,clip.right,clip.bottom))state=ERROR;
        else state=CombineRgn(visible,visible,window,RGN_DIFF);
        return state!=ERROR&&state!=NULLREGION;
    }
    int percent(bool partial) const {
        if(state==NULLREGION)return 100;
        if(!partial||state==ERROR)return 0;
        DWORD bytes=GetRegionData(visible,0,nullptr);
        if(!bytes)return 0;
        std::vector<BYTE> buf(bytes);
        auto data=reinterpret_cast<RGNDATA*>(buf.data());
        if(!GetRegionData(visible,bytes,data))return 0;
        auto rects=reinterpret_cast<const RECT*>(data->Buffer);
        long long pixels=0;
        for(DWORD i=0;i<data->rdh.nCount;i++)pixels+=area(rects[i]);
        return int((area(work)-pixels)*100/area(work));
    }
};

inline bool reduceRefresh(int percent,bool wasReduced){
    return percent>=(wasReduced?65:75);
}
