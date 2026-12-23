#pragma once
#include <stdint.h>

// Edge callbacks and the reader must share an interrupt lock.
class MowerPWM {
    struct Channel {
        uint32_t rise;
        uint32_t last;
        uint16_t width;
        uint8_t good;
        bool high;
        bool fresh;
    } channels[4] {};

public:
    void edge(uint8_t i, bool high, uint32_t us) {
        Channel &c = channels[i];
        if (high) {
            const uint32_t period = us - c.rise;
            if (c.high || period < 10000U || period > 30000U) {
                c.good = 0;
                c.fresh = false;
            }
            c.rise = us;
            c.high = true;
            return;
        }
        const uint32_t pulse = us - c.rise;
        if (!c.high || pulse < 920U || pulse > 2100U) {
            c = {};
            return;
        }
        c.high = false;
        c.width = uint16_t(pulse);
        c.last = us;
        if (c.good < 3) {
            c.good++;
        }
        c.fresh = true;
    }

    bool take(uint32_t us, uint16_t (&out)[4]) {
        bool ready = true;
        for (auto &c : channels) {
            if ((c.high && us - c.rise > 2200U) || (c.good && us - c.last > 32000U)) {
                c = {};
            }
            if (c.good != 3 || !c.fresh || us - c.last > 20000U) {
                ready = false;
            }
        }
        if (!ready) {
            return false;
        }
        for (uint8_t i = 0; i < 4; i++) {
            out[i] = channels[i].width;
            channels[i].fresh = false;
        }
        return true;
    }
};

// Keep an observed link loss until a main-loop poll has reported it.
class MowerLink {
    uint32_t _last_ms = 0;
    bool _pending = false;
    bool _live = false;
    bool _gap = false;
public:
    void publish(uint32_t now) {
        _gap |= _live && now - _last_ms >= 100U;
        _last_ms = now;
        _pending = true;
    }

    bool poll(uint32_t now, uint8_t &channels) {
        const uint32_t age = now - _last_ms;
        if (_gap || age >= 100U) {
            _gap = false;
            _live = false;
            _pending = false;
            channels = 0;
            return false;
        }
        if (!_pending || age >= 40U) {
            _pending = false;
            return false;
        }
        _pending = false;
        _live = true;
        channels = 4;
        return true;
    }
};
