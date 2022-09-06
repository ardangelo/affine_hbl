#pragma once

#include "math.hpp"

#include "BSP.hpp"

static constexpr auto H = int32_t{160};
static constexpr auto W = int32_t{240};
static constexpr auto D = int32_t{120};

struct ProjectedLinedef
{
	bsp::Linedef const* linedef;
	bool visible;
	int32_t h1, h2; // Scanline start / end in [0, H - 1]

	Line h_by_scale; // Ratio of tex dist. to screen dist.
	Line h_by_invscale; // Ratio of screen dist. to tex dist.
	Line h_by_ty; // Texture y-coordinates
	Line h_by_dtx; // Texture x-coordinate offset

	constexpr ProjectedLinedef();

	ProjectedLinedef(bsp::Linedef const* linedef_,
		float D, float cx, float cy, float cz, Angle theta);
};
