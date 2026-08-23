#pragma once

#include <cstdint>

namespace event {
enum class EventType : uint8_t { KeyDown, KeyUp };
enum class Key : uint8_t { A, B, Select, Start, Right, Left, Up, Down, R, L, Count };
struct Event { EventType type; Key key; };
static_assert(sizeof(Event) == 2);

template<uint8_t Capacity>
class QueueStorage {
    Event values_[Capacity]{};
    uint8_t begin_{};
    uint8_t size_{};
public:
    constexpr bool empty() const { return size_ == 0; }
    constexpr bool full() const { return size_ == Capacity; }
    constexpr uint8_t size() const { return size_; }
    constexpr void reset() { begin_ = 0; size_ = 0; }
    constexpr bool push(const Event& event) {
        if (full()) return false;
        values_[(begin_ + size_) % Capacity] = event;
        ++size_;
        return true;
    }
    constexpr Event pop() {
        const Event result = values_[begin_];
        begin_ = uint8_t((begin_ + 1) % Capacity);
        --size_;
        return result;
    }
};
using Queue = QueueStorage<16>;
constexpr uint16_t mask(Key key) { return uint16_t(1u << uint8_t(key)); }
} // namespace event
