#include "catalog.h"
#include <cassert>
#include <iostream>
#include <set>

int main(){
    using namespace online;
    static_assert(count==160);
    std::set<S> ids,videos;
    std::set<uint64_t> sizes;
    std::array<bool,count> stars{};
    std::array<fs::path,count> available{};
    for(int i=0;i<count;i++){
        auto& a=catalog[i];
        assert(ids.insert(a.id).second && S(a.id).size()==8);
        assert(sizes.insert(a.size).second && a.size>0 && a.pngSize>0);
        assert(a.category>=1 && a.category<=5 && *a.title);
        assert(S(a.title).find_first_of(L"<>:\"/\\|?*")==S::npos);
        assert(videos.insert(a.video).second);
        for(S url:{a.video,a.image}){
            assert(url.starts_with(L"/itunes-assets/") && url.find(L"..")==S::npos);
            assert(url.find_first_of(L" \r\n?#")==S::npos);
        }
        assert(identify(S(a.title)+L" - "+a.id,a.size)==i);
        assert(identify(a.id,0)<0 && identify(L"unrelated",a.size)<0);
        assert(identify(S(L"01 ")+a.title,a.size)==i);
        if(S(a.title)==L"大峡谷 05")assert(identify(L"21 大峡谷",a.size)==i);
    }
    auto filter=[&](int category=0,int order=0,S query=L""){
        return selectRows(category,order,query,stars,available);
    };
    assert(filter().size()==count && filter(6).empty() && filter(7).empty());
    stars[2]=true;available[1]="wall.mov";
    assert(filter(6)==std::vector<int>{2} && filter(7)==std::vector<int>{1});
    assert(filter(1,0,L"金门大桥").size()==4 && filter(2,0,L"金门大桥").empty());
    assert(!filter(0,0,L"GOLDEN GATE").empty());
    assert(filter(0,0,L"NOT-A-PLACE").empty());
    auto asc=filter(0,1),desc=filter(0,2);
    for(int i=1;i<count;i++)assert(catalog[asc[i-1]].size<catalog[asc[i]].size);
    assert(std::equal(asc.begin(),asc.end(),desc.rbegin()));
    std::cout<<count<<" entries, matching, filters and sort OK\n";
}
