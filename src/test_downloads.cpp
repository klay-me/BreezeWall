// Deterministic, offline exercise of the same two workers as the application.
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <cassert>
#include <condition_variable>
#include <deque>
#include <mutex>
#include "desktop.h"
#include "apple_http.h"
#include "catalog.h"
#include "downloads.h"

namespace {
using namespace online;
std::array<std::atomic<int>,count> calls{};
std::array<std::atomic<bool>,count> allowed{};
std::atomic<int> active{},peak{};
std::mutex gate;
std::condition_variable wake;
std::deque<std::pair<int,Result>> done;

Result simulate(apple::Session&,Transfer& task){
    int id=task.id,n=++active;
    assert(n<=2);
    if(n==2)peak=2;
    task.percent=id%100;
    ++calls[id];
    while(!allowed[id]&&!task.cancel)Sleep(1);
    --active;
    if(task.cancel)return Cancelled;
    return id==3?Network:Ok;
}
void notify(int id,Result result){
    std::lock_guard lock(gate);
    done.emplace_back(id,result);wake.notify_one();
}
void started(int id,int times=1){
    for(int i=0;i<3000&&calls[id]<times;i++)Sleep(1);
    assert(calls[id]==times);
}
int next(DownloadQueue& q,Result expectedResult){
    std::unique_lock lock(gate);
    assert(wake.wait_for(lock,std::chrono::seconds(5),[]{return !done.empty();}));
    auto [id,result]=done.front();done.pop_front();
    lock.unlock();
    assert(result==expectedResult&&q.complete(id,result));
    return id;
}
}
int main(){
    DownloadQueue q(simulate,notify);
    for(int i=0;i<6;++i)assert(q.add(i));
    started(0);started(1);
    assert(q.running()==2&&q.waiting()==4&&peak==2&&!calls[2]);
    assert(!q.add(1)&&!q.add(2)&&!q.add(-1)&&!q.add(count));
    assert(q.cancel(4)&&!q.cancel(4)&&!calls[4]&&q.waiting()==3);
    allowed[1]=true;assert(next(q,Ok)==1);started(2);
    assert(!calls[3]&&q.current(0)&&q.current(2)->percent==2&&q.takeChoice()<0);
    assert(q.cancel(0)&&!q.cancel(0)&&!q.add(0));
    assert(next(q,Cancelled)==0);started(3);
    allowed[3]=true;assert(next(q,Network)==3);started(5);
    assert(q.waiting()==0&&q.running()==2&&q.takeChoice()<0&&!calls[4]);
    allowed[5]=true;assert(next(q,Ok)==5&&q.takeChoice()==5&&q.takeChoice()<0);
    allowed[2]=true;assert(next(q,Ok)==2&&q.takeChoice()<0&&q.empty());
    assert(q.add(0)&&q.add(4)&&q.add(5)&&q.cancel(5));
    allowed[0]=true;allowed[4]=true;
    next(q,Ok);next(q,Ok);assert(q.takeChoice()<0);
    assert(q.add(1));q.forgetChoice();next(q,Ok);assert(q.takeChoice()<0);
    assert(q.add(2));next(q,Ok);assert(q.add(3)&&q.takeChoice()<0);
    next(q,Network);assert(q.takeChoice()<0);
    // Reuse workers through a full catalog without creating one thread per movie.
    for(int i=0;i<count;i++){allowed[i]=true;assert(q.add(i));}
    int applied=0;
    while(!q.empty()){
        std::unique_lock lock(gate);
        assert(wake.wait_for(lock,std::chrono::seconds(5),[]{return !done.empty();}));
        auto [id,result]=done.front();done.pop_front();lock.unlock();
        assert(q.complete(id,result));
        if(int chosen=q.takeChoice();chosen>=0){assert(chosen==count-1);++applied;}
    }
    assert(applied==1&&active==0&&peak==2);
    allowed[10]=false;allowed[11]=false;
    assert(q.add(10)&&q.add(11)&&q.add(12));started(10,2);started(11,2);
    q.finish();
    assert(!active&&q.empty()&&!q.add(13)&&calls[12]==1);
    puts("Two workers, FIFO, duplicate rejection, cancellation, errors, newest choice, full catalog and quit OK");
}
