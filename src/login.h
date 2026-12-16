#pragma once
#include <string_view>

namespace login {
inline constexpr wchar_t argument[]=L"--startup";
inline constexpr wchar_t description[]=L"微澜 BreezeWall · 登录后播放上次的壁纸";
enum class State { Off, On, Moved, Conflict };

inline State classify(std::wstring_view args,std::wstring_view label,bool samePath){
    if(args!=argument || label!=description)return State::Conflict;
    return samePath?State::On:State::Moved;
}

// Do not block the UI while waiting for Explorer to create the desktop.
struct Restore {
    bool quiet=false;
    unsigned attempts=0;
    double next=0;
    void interact(){quiet=false;next=0;}
    bool waitForShell(double now){
        if(!quiet || attempts>=5)return false;
        next=now+(1u<<attempts++);
        return true;
    }
};
}
