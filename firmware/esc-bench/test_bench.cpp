#include "bench.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace bench;

void confirm(Session& s, Run r, uint32_t now) {
    assert(s.arm(r,now-1100));
    s.tick(now-1080,false);
    s.tick(now-1050,true);
    s.tick(now,false);
    assert(s.v.phase == Phase::Countdown && s.v.us == s.logs[static_cast<int>(r)].events[0].us);
}

void cycle(Session& s, Run r, uint32_t start) {
    confirm(s,r,start);
    unsigned markers=0;
    for (uint32_t t=0;t<=100500;t+=5) {
        s.tick(start+t,false);
        assert(s.v.us>=Neutral && s.v.us<=1700);
        if(t<5000) assert(s.v.us==Neutral);
        if(s.v.flash) {
            ++markers;
            assert(s.v.phase==Phase::Measure);
        }
        if(s.v.phase==Phase::Measure) assert(s.v.us==Neutral+Steps[s.v.step-1]);
    }
    assert(markers==(r==Run::Probe?1:4)*60);
    assert(s.v.phase==Phase::Done && s.v.us==Neutral);
    auto& l=s.logs[static_cast<int>(r)];
    assert(l.events[l.size-1].ms==(r==Run::Probe?13000U:100500U));
    for(unsigned i=0;i<l.size;i++) {
        if(l.events[i].phase==Phase::Measure)
            assert(l.events[i+1].ms-l.events[i].ms==(r==Run::Probe?3000U:20000U));
    }
}

int main() {
    Session s;
    assert(!s.v.busy() && s.v.us==Neutral);
    assert(!s.arm(Run::Probe,0));
    assert(!s.enable(1449) && !s.enable(1551) && s.enable(1500));
    assert(!s.enable(1501));
    assert(!s.arm(static_cast<Run>(3),0));
    assert(s.arm(Run::A,0) && !s.arm(Run::B,100));
    s.tick(200,true);
    s.tick(2100,false);
    assert(s.v.phase==Phase::Armed);
    s.tick(2200,true);
    s.tick(2300,false);
    assert(s.v.phase==Phase::Armed);
    s.tick(60001,false);
    assert(!s.v.busy() && s.v.us==Neutral);
    cycle(s,Run::Probe,80000);
    cycle(s,Run::A,110000);
    cycle(s,Run::B,0xffff6000U);
    assert(s.logs[1].size==15 && s.logs[2].size==15);
    for(unsigned i=0;i<s.logs[1].size;++i) {
        Event a=s.logs[1].events[i], b=s.logs[2].events[i];
        assert(a.ms==b.ms && a.us==b.us && a.phase==b.phase);
    }
    for (unsigned ms: {1000U,6000U,7000U,9000U,33000U,100000U}) {
        confirm(s,Run::A,2000);
        for(unsigned i=0;i<ms;i+=5) s.tick(2000+i,false);
        assert(!s.arm(Run::B,2000+ms));
        s.tick(2000+ms,true);
        assert(s.v.phase==Phase::Stopped && !s.v.flash && s.v.us==Neutral);
        s.tick(2030+ms,false);
        assert(!s.v.busy());
    }
    confirm(s,Run::A,5000);
    s.stop(6000);
    assert(!s.v.busy() && s.v.us==Neutral);
    for (int us=1500;us<=1700;++us) {
        double err=duty(us)*20000.0/16384-us;
        assert(err>-.611 && err<.611);
    }
    Session shifted;
    assert(shifted.enable(1487));
    confirm(shifted,Run::Probe,2000);
    for(unsigned t=0;t<9000;t+=5) shifted.tick(2000+t,false);
    assert(shifted.v.us==1537);
    shifted.stop(11000);
    assert(shifted.v.us==1487);
    puts("PASS: arming, timeout, stop, timer wrap, LEDC quantization, paired logs, sync, holds");
}
