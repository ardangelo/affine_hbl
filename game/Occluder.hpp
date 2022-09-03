#pragma once

#include <cstdio>

#include <limits>
#include <cstdint>
#include <array>

class Occluder
{

public: // types
using Callback = void(*)(void*, int32_t, int32_t);

private: // types
struct Cell
{
	uint8_t end, next;
};

private: // static data
static constexpr auto NegOne = uint8_t{0xfe};
static constexpr auto Inf = uint8_t{0xff};

private: // members
int32_t m_N;
Cell* m_buf;
uint8_t m_first;

public: // interface

template <uint8_t N>
static constexpr auto make_Array() {
	return std::array<uint32_t, N / 4 + 1>{};
}

Occluder(void* buf, int32_t N);

bool filled() const;
void insert(Callback callback, void* elem, int32_t L, int32_t R);
void reset();

void print() const
{
	auto i = m_first;
	auto count = 0;
	while (true) {
		fprintf(stderr, "[%d, %d] ", i, m_buf[i / 2].end);
		i = m_buf[i / 2].next;
		if (i == NegOne) { break; }
	if (count++ > 200) { break; }
	}
	fprintf(stderr, "\n");
}

};

void Occluder::reset()
{
	m_first = m_N;
	m_buf[m_N / 2] = {Inf, NegOne};
}

Occluder::Occluder(void* buf, int32_t N)
	: m_N{N}
	, m_buf{(Cell*)buf}
	, m_first{}
{
	reset();
}

bool Occluder::filled() const
{
#if 0
	return (m_first == 0) && (m_buf[0].next == Inf);
#else
	// Saves a potential branch
	constexpr auto InfFirstByteLittleEndian = 0x000000ff;
	return (m_first == 0) && (((uint32_t const*)m_buf)[0]
		& (InfFirstByteLittleEndian == InfFirstByteLittleEndian));
#endif
}

void Occluder::insert(Callback callback, void* elem, int32_t L, int32_t R)
{
	// Subsume ranges until first range with start after R
	auto subsume = [this](Cell* buf, Callback callback, void* elem,
		uint8_t idx, int32_t R) {

		// Track first range
		auto first = idx;

		// Find first range that starts after R
		// Store gaps between ranges
		while (!((R + 1) < buf[idx / 2].next)) {
			callback(elem, buf[idx / 2].end + 1,
				buf[idx / 2].next - 1);

			idx = buf[idx / 2].next;
		}

		// Ends past last range, right-extend last range
		if (m_buf[idx / 2].end < R) {
			callback(elem, m_buf[idx / 2].end + 1, R);
		}

		// Update end and next of range
#if 0
		m_buf[first / 2].end = std::max(R, m_buf[idx / 2].end);
		m_buf[first / 2].next = m_buf[idx / 2].next;
#else
		// Saves an indirect load
		static_assert(sizeof(uint16_t) == sizeof(m_buf[0]));
		((uint16_t*)m_buf)[first / 2] = ((uint16_t const*)m_buf)[idx / 2];
		if (m_buf[first / 2].end < R) {
				m_buf[first / 2].end = R;
		}
#endif
	};

	// Find first range overlapping with LR
	// Or first gap containing LR
	auto prev_next = &m_first;
	auto idx = m_first;
	while (!((L - 1) <= m_buf[idx / 2].end)) {
		prev_next = &m_buf[idx / 2].next;
		idx = m_buf[idx / 2].next;
	}

	// LR disjoint in gap before idx
	if ((R + 1) < idx) {

		// Store new range and update previous cell
		callback(elem, L, R);
		m_buf[L / 2] = {(uint8_t)R, idx};
		*prev_next = L;

	// L left-extends idx
	} else if ((L + 1) < idx) {

		// Store new range and update previous cell
		callback(elem, L, idx - 1);
#if 0
		m_buf[L / 2].end = m_buf[idx / 2].end;
		m_buf[L / 2].next = m_buf[idx / 2].next;
#else
		// Saves a bl memcpy
		static_assert(sizeof(uint16_t) == sizeof(m_buf[0]));
		((uint16_t*)m_buf)[L / 2] = ((uint16_t const*)m_buf)[idx / 2];
#endif
		*prev_next = L;

		// Subsume ranges until first range with start after R
		subsume(m_buf, callback, elem, L, R);

	// L begins at or inside idx
	} else {

		if (R <= m_buf[idx / 2].end) {
	    // Completely occluded

		// Subsume ranges until first range with start after R
		} else {
			subsume(m_buf, callback, elem, idx, R);
		}
	}
}
