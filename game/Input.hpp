#pragma once

#include "event.hpp"

// One deterministic game tic. Axes are signed unit directions.
struct TicCommand {
    int8_t forward{}, strafe{}, vertical{}, pitch{};
    bool reset{}, cycleFov{};
};

class Input {
    uint16_t held_{}, pressed_{};

public:
    bool shadows = true;

    void Respond(event::Event event) {
        const auto bit = event::mask(event.key);
        if (event.type == event::EventType::KeyDown) {
            pressed_ |= bit & ~held_;
            held_ |= bit;
        } else {
            held_ &= ~bit;
        }
    }

    uint16_t held() const { return held_; }
    bool startPressed() const { return pressed_ & event::mask(event::Key::Start); }
    uint16_t takePressed() {
        const auto edges = pressed_;
        pressed_ = 0;
        return edges;
    }

    TicCommand command() {
        using event::Key;
        auto axis = [&](Key positive, Key negative) {
            return int8_t(bool(held_ & event::mask(positive)) - bool(held_ & event::mask(negative)));
        };
        constexpr auto shoulders = event::mask(Key::L) | event::mask(Key::R);
        const bool reset = pressed_ & event::mask(Key::Start);
        if (!reset && (held_ & shoulders) == shoulders && (pressed_ & shoulders))
            shadows = !shadows;
        TicCommand cmd{axis(Key::Up, Key::Down), axis(Key::Right, Key::Left),
                       axis(Key::R, Key::L), axis(Key::B, Key::A), reset,
                       bool(pressed_ & event::mask(Key::Select))};
        pressed_ = 0;
        return cmd;
    }
};

// Round elapsed time to the nearest tic. A pair of three-refresh frames consumes three tics.
class TicClock {
    uint32_t pending_{1};
public:
    void advance(uint32_t refreshes) { pending_ += refreshes; }
    bool consume() {
        if (pending_ < 2) return false;
        pending_ -= 2;
        return true;
    }
};
