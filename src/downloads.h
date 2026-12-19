#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <thread>
#include <vector>

namespace online {
enum Result{Ok,Cancelled,NoSpace,Network,Invalid,Disk,Busy,Certificate};

struct Transfer {
    int id=-1;
    std::atomic<bool> cancel{false};
    std::atomic<int> percent{0};
};

// Only the window thread owns the list and the wallpaper selection. The first
// two entries have workers. Remaining entries only cost one catalog ID each.
class DownloadQueue {
public:
    static constexpr int limit=2;
    using Fetch=Result(*)(apple::Session&,Transfer&);
    using Notify=void(*)(int,Result);
private:
    struct Worker {
        static constexpr int wait=-1,release=-2,quit=-3;
        Transfer task;
        std::thread thread;
        std::atomic<int> command{wait};

        void send(int value){
            command.store(value);
            command.notify_one();
        }
        void run(Fetch fetch,Notify notify){
            // Background mode also lowers I/O priority for the video writes.
            if(!SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN))
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            apple::Session session;
            for(;;){
                command.wait(wait);
                int id=command.exchange(wait);
                if(id==quit)return;
                if(id==release){session.close();continue;}
                Result result=Network;
                try{result=task.cancel?Cancelled:fetch(session,task);}catch(...){}
                // The UI can reuse this slot as soon as it receives completion.
                notify(id,result);
            }
        }
        void assign(int id){
            task.id=id;task.percent=0;task.cancel=false;
            send(id<0?release:id);
        }
    };
    std::array<Worker,limit> workers;
    std::vector<int> order;
    int latest=-1;
    bool ready=false,closed=false;
    Fetch fetch;
    Notify notify;
public:
    DownloadQueue(Fetch f,Notify n):fetch(f),notify(n){}
    ~DownloadQueue(){finish();}
#ifdef BREEZE_NETWORK_TEST
    void setTestFetch(Fetch f){fetch=f;} // Only before the first worker starts.
#endif
    const auto& items()const{return order;}
    bool empty()const{return order.empty();}
    int running()const{return std::min(limit,int(order.size()));}
    int waiting()const{return int(order.size())-running();}
    bool contains(int id)const{return std::find(order.begin(),order.end(),id)!=order.end();}
    const Transfer* current(int id)const{
        for(auto& w:workers)if(w.task.id==id&&id>=0)return &w.task;
        return nullptr;
    }
    void forgetChoice(){latest=-1;ready=false;}
    int takeChoice(){
        if(!ready)return -1;
        int id=latest;forgetChoice();return id;
    }
    bool add(int id){
        if(closed||id<0||id>=count||contains(id))return false;
        order.push_back(id);
        if(int(order.size())<=limit){
            for(auto& w:workers)if(w.task.id<0){
                try{
                    if(!w.thread.joinable())w.thread=std::thread(&Worker::run,&w,fetch,notify);
                }catch(...){order.pop_back();throw;}
                w.assign(id);break;
            }
        }
        latest=id;ready=false;
        return true;
    }
    bool cancel(int id){
        if(!contains(id))return false;
        if(latest==id)forgetChoice();
        for(auto& w:workers)if(w.task.id==id){
            // Keep the slot occupied until the partial file has been closed.
            return !w.task.cancel.exchange(true);
        }
        std::erase(order,id);
        return true;
    }
    bool complete(int id,Result result){
        if(closed||id<0)return false;
        for(auto& w:workers)if(w.task.id==id){
            if(latest==id){
                if(result==Ok&&!w.task.cancel)ready=true;
                else forgetChoice();
            }
            std::erase(order,id);
            w.assign(int(order.size())>=limit?order[limit-1]:-1);
            return true;
        }
        return false;
    }
    void finish(){
        if(closed)return;
        closed=true;forgetChoice();order.clear();
        for(auto& w:workers){
            w.task.cancel=true;
            w.send(Worker::quit);
        }
        for(auto& w:workers)if(w.thread.joinable()){
            w.thread.join();w.task.id=-1;
        }
    }
};
}
