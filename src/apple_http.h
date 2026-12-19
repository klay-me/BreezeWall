#pragma once
#define CURL_STATICLIB
#include <curl/curl.h>
#include <winhttp.h>
#include <shlwapi.h>
#include <string_view>

namespace apple {
inline constexpr wchar_t origin[]=L"https://sylvan.apple.com";

static bool validPath(std::wstring_view path){
    if(!path.starts_with(L"/itunes-assets/")||path.find(L"..")!=path.npos)return false;
    return path.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/.-_@()+~")==path.npos;
}

// Apple Inc. Root from Apple's security_certificates repository. Resource 102
// lives in the executable; no path lookup, root import or system store writes.
static curl_blob root(){
    auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(102),RT_RCDATA);
    if(!resource)return {};
    auto data=LoadResource(nullptr,resource);
    if(!data)return {};
    return {LockResource(data),SizeofResource(nullptr,resource),CURL_BLOB_NOCOPY};
}
struct Runtime {
    bool ok=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
    ~Runtime(){if(ok)curl_global_cleanup();}
};
static bool ready(){
    static Runtime runtime;
    return runtime.ok;
}

// Preserve Windows proxy settings without giving the proxy control of TLS
// trust, redirects, cookies or credentials. Only one origin is ever used.
struct Proxy {
    std::string address;
    static std::wstring select(std::wstring_view spec){
        std::wstring fallback;
        while(!spec.empty()){
            auto end=spec.find_first_of(L"; \t");
            auto part=spec.substr(0,end);
            if(part.size()>6&&!_wcsnicmp(part.data(),L"https=",6))return std::wstring(part.substr(6));
            if(!part.empty()&&part.find(L'=')==part.npos&&fallback.empty())fallback=part;
            if(end==spec.npos)break;
            spec.remove_prefix(end+1);
        }
        return fallback;
    }
    bool resolve(){
        WINHTTP_CURRENT_USER_IE_PROXY_CONFIG cfg{};
        if(!WinHttpGetIEProxyConfigForCurrentUser(&cfg))return GetLastError()==ERROR_FILE_NOT_FOUND;
        WINHTTP_PROXY_INFO info{};
        struct Cleanup {
            WINHTTP_CURRENT_USER_IE_PROXY_CONFIG& cfg;WINHTTP_PROXY_INFO& info;
            ~Cleanup(){
                GlobalFree(cfg.lpszAutoConfigUrl);GlobalFree(cfg.lpszProxy);GlobalFree(cfg.lpszProxyBypass);
                GlobalFree(info.lpszProxy);GlobalFree(info.lpszProxyBypass);
            }
        } cleanup{cfg,info};
        LPCWSTR proxy=cfg.lpszProxy,bypass=cfg.lpszProxyBypass;
        if(cfg.lpszAutoConfigUrl||(cfg.fAutoDetect&&!proxy)){
            auto session=WinHttpOpen(L"BreezeWall",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0);
            if(!session)return false;
            WINHTTP_AUTOPROXY_OPTIONS options{};
            if(cfg.lpszAutoConfigUrl){
                options.dwFlags=WINHTTP_AUTOPROXY_CONFIG_URL;
                options.lpszAutoConfigUrl=cfg.lpszAutoConfigUrl;
            }else{
                options.dwFlags=WINHTTP_AUTOPROXY_AUTO_DETECT;
                options.dwAutoDetectFlags=WINHTTP_AUTO_DETECT_TYPE_DHCP|WINHTTP_AUTO_DETECT_TYPE_DNS_A;
            }
            BOOL resolved=WinHttpGetProxyForUrl(session,origin,&options,&info);
            WinHttpCloseHandle(session);
            if(resolved){proxy=info.lpszProxy;bypass=info.lpszProxyBypass;}
            else if(cfg.lpszAutoConfigUrl&&!proxy)return false;
        }
        if(proxy&&!(bypass&&PathMatchSpecW(L"sylvan.apple.com",bypass)))
            address=utf(select(proxy));
        return true;
    }
};

// One easy handle per worker. A batch of previews shares connections; the
// download thread has a separate handle, and no network work runs on playback.
class Session {
    CURL* easy=nullptr;
    Proxy proxy;
public:
    Session()=default;
    Session(const Session&)=delete;
    ~Session(){close();}
    void close(){if(easy)curl_easy_cleanup(easy);easy=nullptr;proxy.address.clear();}
    template<class Sink>
    CURLcode get(const wchar_t* path,Sink& sink,long& status
#ifdef BREEZE_NETWORK_TEST
                 ,const char* range=nullptr,curl_blob* testRoot=nullptr
#endif
    ){
        if(!path||!validPath(path))return CURLE_URL_MALFORMAT;
        if(!ready())return CURLE_FAILED_INIT;
        if(!easy){
            if(!proxy.resolve())return CURLE_COULDNT_RESOLVE_PROXY;
            easy=curl_easy_init();
            if(!easy)return CURLE_FAILED_INIT;
        }
        auto ca=root();
#ifdef BREEZE_NETWORK_TEST
        if(testRoot)ca=*testRoot;
#endif
        if(!ca.data||!ca.len)return CURLE_SSL_CACERT_BADFILE;
        auto url=utf(S(origin)+path);
        CURLcode result=CURLE_OK;
        auto option=[&](CURLoption name,auto value){
            if(result==CURLE_OK)result=curl_easy_setopt(easy,name,value);
        };
        option(CURLOPT_URL,url.c_str());
        option(CURLOPT_PROTOCOLS_STR,"https");
        option(CURLOPT_FOLLOWLOCATION,0L);
        option(CURLOPT_FAILONERROR,1L);
        option(CURLOPT_PROXY,proxy.address.c_str());
        option(CURLOPT_NOPROXY,""); // Proxy::resolve already evaluated the Windows bypass list.
        option(CURLOPT_SSL_VERIFYPEER,1L);
        option(CURLOPT_SSL_VERIFYHOST,2L);
        option(CURLOPT_SSL_OPTIONS,long(CURLSSLOPT_NO_PARTIALCHAIN));
        option(CURLOPT_CAINFO_BLOB,&ca);
        option(CURLOPT_USERAGENT,"BreezeWall/1.2.5");
        option(CURLOPT_CONNECTTIMEOUT_MS,12000L);
        option(CURLOPT_LOW_SPEED_TIME,15L);
        option(CURLOPT_LOW_SPEED_LIMIT,1L);
        option(CURLOPT_NOSIGNAL,1L);
        option(CURLOPT_MAXFILESIZE_LARGE,curl_off_t(sink.expected));
        option(CURLOPT_BUFFERSIZE,128L*1024);
        option(CURLOPT_WRITEDATA,&sink);
        option(CURLOPT_WRITEFUNCTION,+[](char* p,size_t size,size_t count,void* user)->size_t{
            return static_cast<Sink*>(user)->write(p,size*count);
        });
        option(CURLOPT_NOPROGRESS,0L);
        option(CURLOPT_XFERINFODATA,&sink);
        option(CURLOPT_XFERINFOFUNCTION,+[](void* user,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{
            return static_cast<Sink*>(user)->cancelled()?1:0;
        });
#ifdef BREEZE_NETWORK_TEST
        if(range)option(CURLOPT_RANGE,range);
#endif
        if(result!=CURLE_OK){close();return result;}
        result=curl_easy_perform(easy);
        curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);
        curl_easy_reset(easy); // Drop callbacks and their temporary context, keep connections.
        return result;
    }
};
}
