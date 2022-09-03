#pragma once

#include "math.hpp"

#include "BSP.hpp"

static inline constexpr int32_t angle_to_h(float D, Angle a)
{
	auto h = (H / 2) - int32_t(round(D * _tan(a)));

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
	return div_cos(D, h_to_angle(D, h));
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

		// Normal angle is stored oriented away from seg, orient here
		// away from camera and towards seg
		auto normal_angle = linedef->normal_angle - theta;
		normal_angle += pi;

		// If adjusted normal is pointing away from camera, seg back is showing
		if ((normal_angle > pi2) && (normal_angle < threepi2)) {
fprintf(stderr, "normal angle 0x%04x is not visible, culled\n", normal_angle);
			return;
		}

fprintf(stderr, "Relative to camera (%.02f, %.02f) angle 0x%04x, seg points are "
"(%.02f, %.02f) -> (%.02f, %.02f) and normal angle 0x%04x\n",
cx, cy, theta, v1x, v1y, v2x, v2y, normal_angle);

		// Angle from vertices to 0
		auto angle1 = safe_atan2(v1y, v1x) - theta;
		auto angle2 = safe_atan2(v2y, v2x) - theta;
fprintf(stderr, "a1 0x%04x a2 0x%04x\n", angle1, angle2);

		// Calculate length of normal from camera to seg
		// and texture y-intersection point of normal
		auto normal_length = float{};
		auto ty_normal = float{};
		{

			// Angle from v1 to reversed normal (from camera into seg)
			auto angle1_normal = angle1 - normal_angle;

			// Distance from camera to v1
			auto dist1 = point_distance_from_origin(v1x, v1y);

			// cos angle1_normal = normal_length / dist1
			normal_length = _cos(angle1_normal) * dist1;

			// Texture origin may be before v1
			auto ty_v1_to_normal = _tan(angle1_normal) * normal_length;
			ty_normal = float(linedef->ty1) + ty_v1_to_normal;
fprintf(stderr, "Angle v1->0 0x%04x, Angle v1->norm 0x%04x, dist cam->v1 %.02f, "
"norm len %.02f tex start %3d int %.02f\n",
angle1, angle1_normal, dist1, normal_length, linedef->ty1, ty_normal);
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
fprintf(stderr, "clipped a1 0x%04x a2 0x%04x\n", angle1, angle2);

		// Find scanline intersection of rays from camera to vertices
		// angle_to_h is inclusive of bottom scanline, exclude it
		h1 = angle_to_h(D, angle1);
		h2 = angle_to_h(D, angle2) - 1;

		if (h1 > h2) {
fprintf(stderr, "scanlines %d - %d have negative span, seg is not visible, culled\n",
h1, h2);
			return;
		}

		// Find skew angles from rays to normal
		auto skew1 = normal_angle - angle1;
		auto skew2 = normal_angle - angle2;

		// Find length of rays from camera to vertices
		// cos skew = normal_length / ray_length
		auto ray1_length = div_cos(normal_length, skew1);
		auto ray2_length = div_cos(normal_length, skew2);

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

fprintf(stderr, "Skew angles 0x%04x 0x%04x yielded ray lengths %.02f %.02f and "
"scale factors %.08f %.08f at %d %d, dscale_dh %.02f\n",
skew1, skew2, ray1_length, ray2_length, scale1, scale2, h1, h2, dscale_dh);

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

#if 0
#include <iostream>
#include <array>
#include <map>
#include <set>
#include <initializer_list>

auto D = float{240};
auto cx = float{0.0};
auto cy = float{0.0};
auto cz = float{0.0};
auto theta = Angle{0.0};

int main(int argc, char** argv)
{

auto render = [](void* raw, int32_t h1, int32_t h2) {
	auto ds = (Drawseg*)raw;
	auto seg = &segs[ds->seg];

	auto v1 = verts[seg->v1];
	auto v2 = verts[seg->v1];

	auto z1 = float(seg->z1) - cz;
	auto z2 = float(seg->z2) - cz;

	fprintf(stderr, "render (%d, %d) -> (%d, %d) from %d to %d\n",
		v1.x, v1.y, v2.x, v2.y, h1, h2);

	for (auto h = h1; h <= h2; h += 10) {

		auto dh = float(h - ds->h1);
		auto scale = ds->h_by_scale.at_dx(dh);
		auto invscale = ds->h_by_invscale.at_dx(dh);
		auto ty = ds->h_by_ty.at_dx(dh);
		auto dtx = ds->h_by_dtx.at_dx(dh);

		// Find screen column for z-span
		auto x1 = int32_t(ceil(W/2 + z1 * invscale));
		auto x2 = int32_t(floor(W/2 + z2 * invscale)) - 1;

		// Find adjusted texture x-coordinate
		auto tx1 = float(seg->tx1) + dtx;

		// Calculate affine parameters
		auto Pa = ((z2 - z1) - 1.0 - dtx) / float(x2 - x1);
		auto dxx = int32_t(tx1 - Pa * float(x1));
		auto dxy = int32_t(round(ty - h));

		// Clip x1, x2
		x1 = std::max(int32_t{0}, x1);
		x2 = std::min(W - 1, x2);

		auto tx1_calc = int32_t(dxx + Pa * x1);
		auto tx2_calc = int32_t(dxx + Pa * x2);

		fprintf(stderr, "h %3d: ty %3d scale %.06f. x1 %3d x2 %3d, dxx %3d, "
"tx1 %3d tx2 %3d dtx %.03f\n",
			h, (int)ty, scale, x1, x2, dxx, tx1_calc, tx2_calc, dtx);
	}
	fprintf(stderr, "\n");
};

{
auto occArray = Occluder::make_Array<H>();
auto occ = Occluder{occArray.data(), H};

for (auto i = 0; i < 1; i++) {
	auto ds = Drawseg{i, D, cx, cy, cz, theta};
	if (ds.visible) {
		occ.insert(render, (void*)&ds, ds.h1, ds.h2);
	}
	fprintf(stderr, "\n");
}
}
cz += float{10};

{
auto occArray = Occluder::make_Array<H>();
auto occ = Occluder{occArray.data(), H};

for (auto i = 0; i < 1; i++) {
	auto ds = Drawseg{i, D, cx, cy, cz, theta};
	if (ds.visible) {
		occ.insert(render, (void*)&ds, ds.h1, ds.h2);
	}
	fprintf(stderr, "\n");
}
}

return 0;

}
#endif
