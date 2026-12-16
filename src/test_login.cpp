#include "login.h"
#include <cassert>
#include <iostream>
int main(){
    using namespace login;
    assert(classify(argument,description,true)==State::On);
    assert(classify(argument,description,false)==State::Moved);
    assert(classify(L"",description,true)==State::Conflict);
    assert(classify(argument,L"another shortcut",false)==State::Conflict);
    Restore manual;
    assert(!manual.waitForShell(0));
    Restore startup{true};
    double now=0;
    for(int delay:{1,2,4,8,16}){
        assert(startup.waitForShell(now));
        now+=delay;
        assert(startup.next==now);
    }
    assert(!startup.waitForShell(now));
    Restore clicked{true};
    assert(clicked.waitForShell(0));
    clicked.interact();
    assert(!clicked.quiet && clicked.next==0 && !clicked.waitForShell(0));
    std::cout<<"Shortcut ownership and login retry checks passed\n";
}
