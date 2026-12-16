#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <vector>

namespace online {
namespace fs=std::filesystem;
using S=std::wstring;
struct Entry {
    const wchar_t* id;
    int category;
    const wchar_t *title,*english;
    uint64_t size, pngSize;
    const wchar_t *video,*image;
};
static constexpr Entry catalog[]={
#include "catalog.inc"
};
static constexpr int count=int(std::size(catalog));

// The numbered suffix disambiguates multiple clips of the same landmark.
// Older offline libraries use only the landmark name and a leading track number.
static int identify(const S& name,uint64_t bytes){
    for(int i=0;i<count;i++)if(bytes==catalog[i].size){
        auto title=S(catalog[i].title);
        if(name.find(catalog[i].id)!=S::npos||name.find(title)!=S::npos||
           (title.size()>3 && title[title.size()-3]==L' ' &&
            iswdigit(title[title.size()-2]) && iswdigit(title.back()) &&
            name.find(title.substr(0,title.size()-3))!=S::npos))return i;
    }
    return -1;
}
static S lower(S s){for(auto& c:s)c=std::towlower(c);return s;}
static std::vector<int> selectRows(int category,int sortBy,const S& search,
                                   const std::array<bool,count>& stars,
                                   const std::array<fs::path,count>& available){
    std::vector<int> rows;auto term=lower(search);
    for(int i=0;i<count;i++){
        auto& a=catalog[i];
        if(category==6&&!stars[i])continue;
        if(category==7&&available[i].empty())continue;
        if(category>=1&&category<=5&&a.category!=category)continue;
        if(term.empty()||lower(S(a.title)+L" "+a.english).find(term)!=S::npos)rows.push_back(i);
    }
    if(sortBy)std::stable_sort(rows.begin(),rows.end(),[sortBy](int a,int b){
        return sortBy==1?catalog[a].size<catalog[b].size:catalog[a].size>catalog[b].size;
    });
    return rows;
}
}
