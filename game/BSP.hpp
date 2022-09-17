#pragma once

#include <array>

#include "math/math.hpp"
#include "vram.hpp"

template <typename T>
struct ArrayPtr
{
private: // members
	T* m_begin;
	size_t m_size;

public: // interface
	constexpr ArrayPtr(T* begin, size_t size)
		: m_begin{begin}
		, m_size{size}
	{}

	inline constexpr auto size() const { return m_size; }

	inline constexpr T* begin() { return m_begin; }
	inline constexpr T* end()   { return m_begin + m_size; }
	inline constexpr const T* begin() const { return m_begin; }
	inline constexpr const T* end() const   { return m_begin + m_size; }

	inline constexpr T& operator[] (size_t idx) { return m_begin[idx]; }
	inline constexpr const T& operator[] (size_t idx) const { return m_begin[idx]; }
};

namespace bsp
{

struct Vertex
{
	coord_fp x, y;
};

struct Sidedef;

struct Linedef
{
	using id = ssize_t;

	Vertex const& v1; // Start vertex
	Vertex const& v2; // End vertex
	coord_fp z1, z2; // Start, end z-coordinates
	Sidedef const* front; // Sidedef for front / right of line
	Sidedef const* back; // Sidedef for back / left of line

	Angle normal_angle; // Normal angle for v1->v2

	constexpr Linedef(Vertex const& v1_, Vertex const& v2_,
		coord_fp z1_, coord_fp z2_,
		Sidedef const* front_, Sidedef const* back_)
		: v1{v1_}
		, v2{v2_}
		, z1{z1_}
		, z2{z2_}
		, front{front_}
		, back{back_}

		, normal_angle{}
	{
		auto const dx = v2.x - v1.x;
		auto const dy = v2.y - v1.y;

		// Angle from 0 to seg
		auto seg_angle = Angle::from_float(atan2(dy.to_float(), dx.to_float()));

		normal_angle = seg_angle - pi2;
	}
};

struct Sector
{
	using id = ssize_t;

	vram::rgb15 color;
	ArrayPtr<Linedef::id const> linedefIds;
};

struct Sidedef
{
	Sector const& sector;
	int32_t screenblock; // Screenblock storing this sidedef's texture
	uint16_t tx1; // Offset from left of screenblock to left of texture
	uint16_t ty1; // Offset from top of screenblock to top of texture
};

struct Node
{
	Vertex const& v1;
	Vertex const& v2;
	Sector const* frontSector;
	Sector const* backSector;
	int frontNodeIdx;
	int backNodeIdx;
};

void
sort_sectors_from(bsp::Sector const** result,
	ArrayPtr<bsp::Node const> const& nodes,
	coord_fp x, coord_fp y);

} // namespace bsp
