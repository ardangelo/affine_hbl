#pragma once

#include <cstdint>
#include <array>

class Occluder
{

public: // types
	using Callback = void(*)(void*, int32_t, int32_t);

private: // types
	struct Cell { uint8_t end, next; };

private: // members
	int32_t m_N;
	Cell* m_buf;
	uint8_t m_first;

public: // interface

	template <uint8_t N>
	static constexpr auto make_Array()
	{
		return std::array<uint32_t, N / 4 + 1>{};
	}

	Occluder(void* buf, int32_t N);

	bool filled() const;
	void insert(Callback callback, void* elem, int32_t L, int32_t R);
	void reset();

};
