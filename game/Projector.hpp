#pragma once

#include "math.hpp"
#include "vram.hpp"

#include "system/System.hpp"

#include "BSP.hpp"

static constexpr auto H = int32_t{160};
static constexpr auto W = int32_t{240};
static constexpr auto D = int32_t{120};

struct RenderParams {
	vram::win_horz win0Horz;
	vram::affine::P_elem Pa;
	vram::affine::dx dx;
	uint16_t blendFade : 5;
	uint32_t _ : 27;
} __attribute__((packed, aligned(4)));
static_assert(sizeof(RenderParams) == 16);

using RenderBuffer = std::array<RenderParams, Sys::screenHeight>;

static constexpr Angle h_to_angle(float D, int32_t h)
{
	return safe_atan2((H / 2) - h, D);
}

struct ProjectedLinedef
{
	bsp::Linedef const* linedef;
	bool visible;
	int32_t h1, h2; // Scanline start / end in [0, H - 1]

	Line h_by_invscale; // Ratio of screen dist. to tex dist.

	// For calculating the texture y-coordinate on each scanline
	Angle normal_angle;
	float normal_length;
	float ty_normal;

	constexpr ProjectedLinedef();

	ProjectedLinedef(bsp::Linedef const* linedef_,
		float D, float cx, float cy, float cz, Angle theta);
};
