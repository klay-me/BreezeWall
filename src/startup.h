#pragma once
#include "login.h"

namespace login {
static Restore restore;
static State state=State::Off;
static fs::path executable;
static fs::path shortcut(){
    wchar_t dir[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,SHGFP_TYPE_CURRENT,dir))||!*dir)return {};
    return fs::path(dir)/L"BreezeWall.lnk";
}
struct Link {
    IShellLinkW* shell=nullptr;
    IPersistFile* disk=nullptr;
    Link(){
        if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell))))
            shell->QueryInterface(IID_PPV_ARGS(&disk));
    }
    Link(const Link&)=delete;
    ~Link(){if(disk)disk->Release();if(shell)shell->Release();}
};
static State inspect(const fs::path& path){
    if(path.empty())return State::Conflict;
    auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES)
        return GetLastError()==ERROR_FILE_NOT_FOUND?State::Off:State::Conflict;
    if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return State::Conflict;
    Link link;
    wchar_t target[MAX_PATH]{},args[MAX_PATH]{},label[MAX_PATH]{};
    if(!link.disk || FAILED(link.disk->Load(path.c_str(),STGM_READ)) ||
       FAILED(link.shell->GetArguments(args,MAX_PATH)) ||
       FAILED(link.shell->GetDescription(label,MAX_PATH)) ||
       link.shell->GetPath(target,MAX_PATH,nullptr,SLGP_RAWPATH)!=S_OK)return State::Conflict;
    return classify(args,label,!_wcsicmp(target,executable.c_str()));
}
static void readState(){state=inspect(shortcut());}
static const wchar_t* caption(){
    switch(state){
        case State::On:return L"开机自启动  ·  开";
        case State::Off:return L"开机自启动  ·  关";
        case State::Moved:return L"更新自启动路径";
        default:return L"检查启动快捷方式";
    }
}
static bool toggle(){
    const auto path=shortcut();
    const State before=inspect(path);
    // Avoid acting on a changed menu or an unrelated shortcut with the same name.
    if(before!=state || before==State::Conflict){state=before;return false;}
    bool enable=before!=State::On;
    if(!enable){
        if(!DeleteFileW(path.c_str()))return false;
    }else{
        Link link;
        if(!link.disk || FAILED(link.shell->SetPath(executable.c_str())) ||
           FAILED(link.shell->SetArguments(argument)) ||
           FAILED(link.shell->SetWorkingDirectory(appDir.c_str())) ||
           FAILED(link.shell->SetDescription(description)) ||
           FAILED(link.disk->Save(path.c_str(),TRUE)))return false;
    }
    state=inspect(path);
    return state==(enable?State::On:State::Off);
}
}
