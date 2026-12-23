#include "MowerPWM.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

struct Receiver {
    MowerPWM pwm {};
    uint32_t now = 0;
    uint16_t out[4] {};
    uint16_t widths[4] = {1010, 1496, 1970, 1520};

    bool emit(int skip = -1, uint32_t period = 20000, uint32_t offset = 2500) {
        for (int i = 0; i < 4; i++) {
            if (i != skip) {
                const uint32_t t = now + i * offset;
                pwm.edge(i, true, t);
                pwm.edge(i, false, t + widths[i]);
            }
        }
        const bool ok = pwm.take(now + 3 * offset + 2200, out);
        now += period;
        return ok;
    }

    void start() {
        assert(!emit());
        assert(!emit());
        assert(emit());
        for (int i = 0; i < 4; i++) {
            assert(widths[i] == out[i]);
        }
        assert(!pwm.take(now - 1000, out));
    }
};

int main() {
    MowerLink link;
    uint8_t count = 0;
    assert(!link.poll(0, count) && count == 0);
    link.publish(5);
    assert(link.poll(5, count) && count == 4);
    assert(!link.poll(104, count) && count == 4);
    assert(!link.poll(105, count) && count == 0);
    link.publish(110);
    assert(!link.poll(150, count) && count == 0);
    link.publish(165);
    assert(link.poll(170, count) && count == 4);
    link.publish(265);
    link.publish(285);
    assert(!link.poll(286, count) && count == 0);
    link.publish(305);
    assert(link.poll(310, count) && count == 4);
    assert(!link.poll(405, count) && count == 0);
    link.publish(0xfffffff0U);
    assert(link.poll(8, count) && count == 4);
    assert(!link.poll(84, count) && count == 0);
    Receiver r;
    assert(!r.pwm.take(0, r.out));
    r.start();
    for (unsigned i = 0; i < 1000; i++) {
        r.widths[i%4] = uint16_t(980U + (i*37U)%1050U);
        assert(r.emit(-1, 18000U + i % 2000U));
        for (unsigned j = 0; j < 4; j++) {
            assert(r.widths[j] == r.out[j]);
        }
    }
    for (int i = 0; i < 4; i++) {
        Receiver rx;
        rx.start();
        for (int n = 0; n < 20; n++) {
            assert(!rx.emit(i));
        }
        rx.start();
        rx.pwm.edge(i, false, rx.now - 100);
        rx.start();
        rx.pwm.edge(i, true, rx.now - 5000);
        assert(!rx.pwm.take(rx.now - 100, rx.out));
        rx.start();
        for (int bad : {0, 800, 919, 2101, 3500}) {
            rx.widths[i] = bad;
            assert(!rx.emit());
            rx.widths[i] = 1500;
            rx.start();
        }
    }
    Receiver wrap;
    wrap.now = 0xffffffffU - 40600;
    wrap.start();
    assert(wrap.emit());
    assert(!wrap.pwm.take(wrap.now + 900000U, wrap.out));
    Receiver noise;
    for (int n = 0; n < 500; n++) {
        assert(!noise.emit(-1, 5000, 0));
    }
    Receiver parallel;
    assert(!parallel.emit(-1, 20000, 0));
    assert(!parallel.emit(-1, 20000, 0));
    assert(parallel.emit(-1, 20000, 0));
    std::puts("PWM4 OK: independent loss/recovery, period, width, jitter, duplicate, stuck, overflow, simultaneous");
}
