#pragma once

#include <variant>

template <typename T, size_t N>
struct circular_buffer {
	T buf[N];
	size_t end;

	constexpr circular_buffer()
		: buf{}
		, end{0}
	{}

	constexpr void push_back(T val) {
		buf[end] = val;
		end = (end + 1) % N;
	}

	constexpr T& at(size_t idx) {
		return buf[idx % N];
	}
};

template <typename T, size_t N>
struct circular_queue {
	T buf[N];
	size_t begin, end;

	constexpr circular_queue() : begin{0}, end{0} {}

	constexpr void reset() { begin = 0; end = 0; }
	constexpr bool empty() const { return end == begin; }
	constexpr bool full()  const { return (end - begin) == N; }

	constexpr void push_back(T val) {
		buf[end % N] = val;
		end++;
	}

	constexpr T pop_front() {
		auto const result = buf[begin % N];
		begin++;
		return result;
	}
};

namespace event {

struct KeyState {
	uint32_t pause : 1;
	uint32_t right : 1;
	uint32_t left : 1;
	uint32_t up : 1;
	uint32_t down : 1;
	uint32_t _ : 27;
} __attribute__((packed));
static_assert(sizeof(KeyState) == 4);

using All = std::variant<event::KeyState>;
using Queue = circular_queue<All, 16>;

} // namespace event
