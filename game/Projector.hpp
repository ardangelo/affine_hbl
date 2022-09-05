#pragma once

#include "math.hpp"

#include "system/System.hpp"

#include "BSP.hpp"

static inline constexpr int32_t angle_to_h(float D, Angle a)
{
	auto h = (H / 2) - int32_t(round(D * a.tan()));

	if (h > H) { return H; }
	if (h < 0) { return 0; }

	return h;
}

static inline constexpr Angle h_to_angle(float D, int32_t h)
{
	return safe_atan2((H / 2) - h, D);
}

static inline constexpr float distance_to_screen(float D, int32_t h)
{
	return safe_div_cos(D, h_to_angle(D, h));
}

static inline constexpr float point_distance_from_origin(float x, float y)
{
	return sqrt(x * x + y * y);
}

struct Drawseg
{
	bsp::Linedef const* linedef;
	bool visible;
	int32_t h1, h2; // Scanline start / end in [0, H - 1]

	Line h_by_scale; // Ratio of tex dist. to screen dist.
	Line h_by_invscale; // Ratio of screen dist. to tex dist.
	Line h_by_ty; // Texture y-coordinates
	Line h_by_dtx; // Texture x-coordinate offset

	constexpr Drawseg()
		: linedef{nullptr}
		, visible{false}
		, h1{}
		, h2{}
		, h_by_scale{}
		, h_by_invscale{}
		, h_by_ty{}
		, h_by_dtx{}
	{}

	constexpr Drawseg(bsp::Linedef const* linedef_,
		float D, float cx, float cy, float cz, Angle theta)
		: linedef{linedef_}
		, visible{false}
		, h1{}
		, h2{}
		, h_by_scale{}
		, h_by_invscale{}
		, h_by_ty{}
		, h_by_dtx{}
	{
		// Adjust points and angles so that (cx, cy, cz) is at origin and
		// theta is at zero angle
		auto v1x = float(linedef->v1.x) - cx;
		auto v1y = float(linedef->v1.y) - cy;
		auto v2x = float(linedef->v2.x) - cx;
		auto v2y = float(linedef->v2.y) - cy;
		auto z1 = float(linedef->z1) - cz;
		auto z2 = float(linedef->z2) - cz;

		// Normal angle is stored oriented away from linedef, orient here
		// away from camera and towards linedef.
		// After this point, "normal" will refer to this adjusted normal
		// from camera to linedef
		auto normal_angle = linedef->normal_angle - theta;
		normal_angle += pi;

		dbgprintf(stdout,
			"Relative to camera at (%.02f, %.02f) angle 0x%04x, linedef\n"
			"  vertices are (%.02f, %.02f) -> (%.02f, %.02f) normal angle 0x%04x\n",
			cx, cy, theta.to_uint16_t(),
			v1x, v1y, v2x, v2y,
			normal_angle.to_uint16_t());

		// If normal is pointing towards from camera, linedef back is showing
		if ((normal_angle > pi2) && (normal_angle < threepi2)) {

			dbgprintf(stdout,
				"Linedef's normal angle faces camera (back is showing), "
				"culled\n");

			return;
		}

		// Angle from vertices to 0
		auto angle1 = safe_atan2(v1y, v1x) - theta;
		auto angle2 = safe_atan2(v2y, v2x) - theta;

		dbgprintf(stdout,
			"Vertex 1 angle: 0x%04x. Vertex 2 angle: 0x%04x\n",
			angle1.to_uint16_t(), angle2.to_uint16_t());

		// Calculate length of normal from camera to seg
		// and texture y-intersection point of normal
		auto normal_length = float{};
		auto ty_normal = float{};
		{
			// Angle from v1 to normal
			auto angle1_normal = angle1 - normal_angle;

			// Distance from camera to v1
			auto dist1 = point_distance_from_origin(v1x, v1y);

			// cos angle1_normal = normal_length / dist1
			normal_length = angle1_normal.cos() * dist1;

			// Find y-intersection of normal with texture
			auto ty_v1_to_normal = angle1_normal.tan() * normal_length;
			ty_normal = float(linedef->ty1) + ty_v1_to_normal;

			dbgprintf(stdout,
				"Angle v1->norm 0x%04x, distance cam->v1 %.02f, normal length\n"
				"  (distance cam->linedef) %.02f, v1 at texture %3d\n"
				"  normal->texture y-int %.02f\n",
				angle1.to_uint16_t(), dist1, normal_length,
				linedef->ty1, ty_normal);
		}

		// Calculate FOV from D and H
		auto fov_top = safe_atan2((H / 2), D);
		auto fov_bottom = safe_atan2(-(H / 2), D);

		// Clip angles to FOV
		auto clip_fov = [](Angle fov_top, Angle fov_bottom, Angle a) {
			return (a > pi) ? std::max(a, fov_bottom) : std::min(a, fov_top);
		};
		angle1 = clip_fov(fov_top, fov_bottom, angle1);
		angle2 = clip_fov(fov_top, fov_bottom, angle2);

		dbgprintf(stdout,
			"Clipped to FOV, vertex 1 angle: 0x%04x vertex 2 angle 0x%04x\n",
			angle1.to_uint16_t(), angle2.to_uint16_t());

		// Find scanline intersection of rays from camera to vertices
		// angle_to_h is inclusive of bottom scanline, exclude it
		h1 = angle_to_h(D, angle1);
		h2 = angle_to_h(D, angle2) - 1;

		if (h1 > h2) {

			dbgprintf(stdout,
				"Scanlines %d - %d have negative span, culled\n",
				h1, h2);

			return;
		}

		// Find skew angles from rays to normal
		auto skew1 = normal_angle - angle1;
		auto skew2 = normal_angle - angle2;

		// Find length of rays from camera to vertices
		// cos skew = normal_length / ray_length
		auto ray1_length = safe_div_cos(normal_length, skew1);
		auto ray2_length = safe_div_cos(normal_length, skew2);

		// Find scale factors
		auto scale1 = ray1_length / distance_to_screen(D, h1);

		// Distance to screen is relative to top of scanline
		// (exclusive of the height of scanline h)
		// scale at end of seg must calculate to the bottom of scanline h2
		// (top of scanline h2 + 1)
		auto scale2 = ray2_length / distance_to_screen(D, h2 + 1);

		// Calculate scale line
		auto dscale_dh = (scale2 - scale1) / (h2 - h1);
		h_by_scale = Line{scale1, dscale_dh};

		// Calculate inverse scale line
		auto invscale1 = float(1) / scale1;
		auto invscale2 = float(1) / scale2;
		auto dinvscale_dh = (invscale2 - invscale1) / (h2 - h1);;
		h_by_invscale = Line{invscale1, dinvscale_dh};

		dbgprintf(stdout,
			"Scanline 1: %3d had skew angle 0x%04x, ray length %.02f,"
			"and scale factor %.06f\n"
			"Scanline 2: %3d had skew angle 0x%04x, ray length %.02f,"
			"and scale factor %.06f\n",
			h1, skew1.to_uint16_t(), ray1_length, scale1,
			h2, skew2.to_uint16_t(), ray2_length, scale2);

		// Subpixel screen columns at scanlines
		auto x1f_h1 = float(W/2) + z1 / scale1;
		auto x1f_h2 = float(W/2) + z1 / scale2;

		// Calculate texture x-coordinate offset at scanlines
		auto dtx1 = scale1 * float(ceil(x1f_h1) - x1f_h1);
		auto dtx2 = scale2 * float(ceil(x1f_h2) - x1f_h2);
		auto ddtx_dh = (dtx2 - dtx1) / (h2 - h1);
		h_by_dtx = Line{dtx1, ddtx_dh};

		visible = true;
	}
};
