#define NOMINMAX
#include "coverage.h"
#include <cassert>
#include <cstdio>

int main(){
    RECT bounds{0,0,3840,2064};
    DesktopCoverage split(bounds);
    assert(split.percent(true)==0);
    assert(split.subtract({-2000,0,0,2160})); // another display
    assert(split.percent(true)==0);
    assert(split.subtract({0,0,1920,2064}));
    assert(split.subtract({700,0,1920,2064})); // overlap
    assert(split.percent(true)==50 && split.percent(false)==0);
    assert(!split.subtract({1920,0,3840,2064}));
    assert(split.percent(false)==100);
    DesktopCoverage gap(bounds);
    gap.subtract({0,0,1919,2064});
    gap.subtract({1920,0,3840,2064});
    assert(gap.percent(true)==99 && gap.percent(false)==0);
    DesktopCoverage full(bounds);
    full.subtract({3,2,3837,2063});
    assert(full.percent(false)==100);
    DesktopCoverage dialog(bounds);
    dialog.subtract({300,400,800,800});
    dialog.subtract({0,0,3840,2160});
    assert(dialog.percent(false)==100);
    DesktopCoverage partial(bounds);
    partial.subtract({0,0,2880,2064});
    assert(partial.percent(true)==75);
    assert(reduceRefresh(75,false) && !reduceRefresh(74,false));
    assert(reduceRefresh(65,true) && !reduceRefresh(64,true));
    puts("Desktop coverage, overlap, gap and hysteresis OK");
}
