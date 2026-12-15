#pragma once
#include <stdint.h>

namespace bench {
constexpr uint16_t Neutral = 1500;
constexpr uint16_t Steps[] = {50, 100, 150, 200};
constexpr uint8_t Count = sizeof(Steps) / sizeof(Steps[0]);
constexpr uint32_t FlashMs = 300;
constexpr uint32_t ConfirmMs = 1000;
constexpr uint32_t ExpireMs = 60000;
constexpr uint32_t duty(uint32_t us) { return (us * 16384U + 10000U) / 20000U; }

enum class Run : uint8_t { Probe, A, B };
enum class Phase : uint8_t { Idle, Armed, Countdown, Ramp, Settle, Measure, Return, Done, Stopped };
inline const char* name(Phase p) {
    constexpr const char* labels[] = {"IDLE","ARM","START","RAMP","WAIT","REC","DOWN","DONE","STOP"};
    return labels[static_cast<unsigned>(p)];
}
inline const char* label(Run r) { return r == Run::Probe ? "TEST" : r == Run::A ? "A" : "B"; }

struct View {
    Phase phase = Phase::Idle;
    Run run = Run::Probe;
    uint16_t us = Neutral;
    uint8_t step = 0;
    uint8_t seconds = 0;
    bool flash = false;
    bool busy() const { return phase >= Phase::Armed && phase <= Phase::Return; }
    uint8_t steps() const { return run == Run::Probe ? 1 : Count; }
};

struct Event {
    uint32_t ms;
    Phase phase;
    uint8_t step;
    uint16_t us;
};

struct Log {
    uint32_t id = 0;
    uint8_t size = 0;
    Event events[Count * 3 + 6] = {};
};

class Session {
    uint32_t started = 0, changed = 0, down = 0, serial = 0;
    uint16_t previous = Neutral;
    uint16_t neutral = Neutral;
    bool released = false, holding = false;

    void enter(Phase phase, uint32_t now, uint16_t us) {
        changed = now;
        v.phase = phase;
        v.us = us;
        v.seconds = 0;
        v.flash = phase == Phase::Measure;
        auto& log = logs[static_cast<unsigned>(v.run)];
        if (phase != Phase::Armed && log.size < sizeof(log.events)/sizeof(Event)) {
            log.events[log.size++] = {now-started,phase,v.step,us};
        }
    }

    void begin(uint32_t now) {
        started = now;
        auto& log = logs[static_cast<unsigned>(v.run)];
        log.id = ++serial;
        log.size = 0;
        v.step = 1;
        enter(Phase::Countdown, now, neutral);
        v.seconds = 5;
    }

    void ramp(uint32_t now) {
        previous = v.us;
        enter(Phase::Ramp, now, previous);
    }

public:
    bool enabled = false;

    bool enable(uint16_t us) {
        if (enabled || us<1450 || us>1550 || v.busy()) return false;
        enabled = true;
        v.us = neutral = us;
        return true;
    }

    View v;
    Log logs[3] = {};

    bool arm(Run mode, uint32_t now) {
        if (!enabled || v.busy() || static_cast<unsigned>(mode) > 2) return false;
        v.run = mode;
        v.step = 0;
        holding = released = false;
        enter(Phase::Armed, now, neutral);
        v.seconds = ExpireMs / 1000;
        return true;
    }

    void stop(uint32_t now) {
        if (!v.busy()) return;
        if (v.phase == Phase::Armed) {
            v.phase = Phase::Stopped;
            v.seconds = 0;
            v.us = neutral;
        } else {
            enter(Phase::Stopped, now, neutral);
        }
    }

    void tick(uint32_t now, bool pressed) {
        const uint32_t t = now - changed;
        if (!v.busy()) return;
        if (v.phase == Phase::Armed) {
            if (t >= ExpireMs) { stop(now); return; }
            v.seconds = (ExpireMs-t+999)/1000;
            if (!pressed) {
                if (holding && now-down >= ConfirmMs) begin(now);
                holding = false;
                released = true;
            } else if (released && !holding) {
                down = now;
                holding = true;
            }
            return;
        }
        if (pressed || now-started >= 115000U) { stop(now); return; }
        switch (v.phase) {
        case Phase::Countdown:
            if (t >= 5000) ramp(now);
            else v.seconds = (5000-t+999)/1000;
            break;
        case Phase::Ramp: {
            const uint16_t goal = neutral + Steps[v.step-1];
            if (t >= 1500) enter(Phase::Settle, now, goal);
            else v.us = previous + (goal-previous)*t/1500;
            break;
        }
        case Phase::Settle:
            if (t >= 2000) enter(Phase::Measure, now, v.us);
            break;
        case Phase::Measure:
            v.flash = t < FlashMs;
            if (t < (v.run == Run::Probe ? 3000U : 20000U)) {
                v.seconds = t/1000;
            } else if (v.step < v.steps()) {
                ++v.step;
                ramp(now);
            } else {
                previous = v.us;
                enter(Phase::Return, now, previous);
            }
            break;
        case Phase::Return:
            if (t >= 1500) enter(Phase::Done, now, neutral);
            else v.us = previous - (previous-neutral)*t/1500;
            break;
        default: break;
        }
    }
};
}
