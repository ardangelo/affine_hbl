#include "system/System.hpp"

#include "World.hpp"

#ifdef SYS_SDL
#include "Minimap.hpp"
#endif

#include "triglut/Triglut.hpp"

#include "ExampleMap.hpp"

using Map = ExampleMap;

static constexpr auto H = int32_t{Sys::screenHeight};
static constexpr auto W = int32_t{Sys::screenWidth};

#if 0

template <typename T, uint16_t Max>
struct LUT0
{
	static constexpr auto max = Max;

	std::array<T, Max + 1> vals;

	template <typename Func>
	constexpr LUT0(Func&& func)
		: vals{}
	{
		for (size_t i = 0; i <= Max; i++) {
			vals[i] = func(uint16_t(i));
		}
	}

	constexpr T at(uint16_t i) const { return vals[i]; }
};

static constexpr auto sin_lut = LUT0<trig_fp, 0x4000>{
	[](uint16_t x) {
		return trig_fp{sin(Angle::from_uint16_t(x).to_float())};
	}
};

constexpr trig_fp lu_sin(Angle a)
{
	if (a < pi2) {
		return sin_lut.at(a.as_uint16_t());
	} else if (a < pi) {
		return sin_lut.at(0x8000 - a.as_uint16_t());
	} else if (a < threepi2) {
		return -sin_lut.at(a.as_uint16_t() - 0x8000);
	} else {
		return -sin_lut.at(~a.as_uint16_t());
	}
}

constexpr trig_fp lu_cos(Angle a)
{
	return lu_sin(a + pi2);
}

static constexpr auto tan_lut = LUT0<trig_fp, 0x4000>{
	[](uint16_t x) {
		return (x == 0x4000)
			? trig_fp::max
			: trig_fp{tan(Angle::from_uint16_t(x).to_float())};
	}
};

constexpr trig_fp lu_tan(Angle a)
{
	if (a < pi2) {
		return tan_lut.at(a.as_uint16_t());
	} else if (a < pi) {
		return -tan_lut.at(0x8000 - a.as_uint16_t());
	} else if (a < threepi2) {
		return tan_lut.at(a.as_uint16_t() - 0x8000);
	} else {
		return -tan_lut.at(~a.as_uint16_t());
	}
}

static constexpr auto inv_cos_lut = LUT0<Fp<16>, 0x3fff>{
	[](uint16_t x) {
		return Fp<16>{1.0 / cos(Angle::from_uint16_t(x).to_float())};
	}
};

constexpr Fp<16> lu_inv_cos(Angle a)
{
	if (a < pi2) {
		return inv_cos_lut.at(a.as_uint16_t());
	} else if (a < pi) {
		return -inv_cos_lut.at(0x8000 - a.as_uint16_t());
	} else if (a < threepi2) {
		return -inv_cos_lut.at(a.as_uint16_t() - 0x8000);
	} else {
		return inv_cos_lut.at(~a.as_uint16_t());
	}
}

template <size_t CosAngleN, typename FixedPt>
constexpr auto safe_div_cos(FixedPt f, Angle a)
{
	constexpr auto ResultN = FixedPt::N + CosAngleN;

	if (a == pi2) {
		return Fp<ResultN>::max;
	} else if (a == threepi2) {
		return Fp<ResultN>::min;
	}

	return f * lu_inv_cos(a).shift_to<CosAngleN>();
}

static constexpr auto h_to_angle_lut = LUT0<Angle, Sys::screenHeight / 2>{
	[](uint16_t h) {
		return safe_atan2((H / 2) - h, 120);
	}
};

static constexpr Angle h_to_angle(D_fp D, h_fp h)
{
	if (h < Sys::screenHeight / 2) {
		return h_to_angle_lut.at(h.as<uint16_t>());
	} else {
		return -h_to_angle_lut.at(Sys::screenHeight - h.as<uint16_t>());
	}
}

static constexpr h_fp angle_to_h(D_fp D, Angle a)
{
	auto h = (Fp<8>{H / 2} - D * lu_tan(a)).round();

	if (h > H) { return H; }
	if (h < 0) { return 0; }

	return h;
}

// Distance to screen will be at maximum sqrt(H^2 + D^2)
static constexpr Fp<16> distance_to_screen(D_fp D, h_fp h)
{
	return safe_div_cos<16>(D, h_to_angle(D, h));
}

#else

// Lookup tables

struct GenHToAngle {
static constexpr auto run(uint16_t h) {
	return safe_atan2((H / 2) - h, 120);
}};
using HToAngleLut = LUT<GenHToAngle, Sys::screenHeight / 2>;
auto hToAngleLut = HToAngleLut{};

static constexpr Angle h_to_angle(D_fp D, h_fp h)
{
	if (h < Sys::screenHeight / 2) {
		return hToAngleLut.at(h.as<uint16_t>());
	} else {
		return -hToAngleLut.at(Sys::screenHeight - h.as<uint16_t>());
	}
}

static h_fp angle_to_h(uint8_t const* tan_values, D_fp D, Angle a)
{
	auto h = (Fp<8>{H / 2} - tan_mul(tan_values, a, D.shift_to<8>())).round();

	if (h > H) { return H; }
	if (h < 0) { return 0; }

	return h;
}

// Distance to screen will be at maximum sqrt(H^2 + D^2)
static Fp<16> distance_to_screen(int32_t const* inv_cos_values, D_fp D, h_fp h)
{
	return inv_cos(inv_cos_values, h_to_angle(D, h)) * D;
}
#endif

static constexpr coord_fp point_distance_from_origin(coord_fp x, coord_fp y)
{
	return sqrt(x.to_float() * x.to_float() + y.to_float() * y.to_float());
}

// struct Camera

void World::Camera::Tick(Cmd const& cmd)
{
	x += cmd.dcx;
	y += cmd.dcy;
	z += cmd.dcz;
	theta += cmd.dtheta;
}

// struct World

bool World::Respond(event::KeyState const& keyState)
{
	if (keyState.right) {
		m_incompleteCmd.dcx += coord_fp{1};
	}
	if (keyState.left) {
		m_incompleteCmd.dcx -= coord_fp{1};
	}
	if (keyState.up) {
		m_incompleteCmd.dtheta += Angle::from_uint16_t(0x68);
	}
	if (keyState.down) {
		m_incompleteCmd.dtheta -= Angle::from_uint16_t(0x68);
	}

	return true;
}

void World::Tick()
{
	auto cmd = Cmd{};
	std::swap(cmd, m_incompleteCmd);

	if (m_mode == Mode::InGame) {
		m_camera.Tick(cmd);
	}
}
class Occluder
{
public: // types
	struct IndexRange { uint8_t idx, next; };

private: // types
	struct EmptyRange { uint8_t end, next; };

#if 0
private: // members
#else
public:
#endif
	int32_t m_N;
	EmptyRange* m_empty_ranges;
	IndexRange* m_index_ranges;
	uint8_t m_first_empty_range;

public: // interface

	template <uint8_t N>
	static constexpr auto make_Storage()
	{
		return std::array<uint32_t, N / 4 + 1>{};
	}

	template <uint8_t N>
	static constexpr auto make_IndexRanges()
	{
		return std::array<IndexRange, N>{};
	}

	Occluder(int32_t N, void* storage, IndexRange* index_ranges);

	bool filled() const;
	bool insert(uint8_t index, int32_t L, int32_t R);
	void reset();
};

static constexpr auto NegOne = uint8_t{0xfe};
static constexpr auto Inf = uint8_t{0xff};

Occluder::Occluder(int32_t N, void* storage, Occluder::IndexRange* index_ranges)
	: m_N{N}
	, m_empty_ranges{(EmptyRange*)storage}
	, m_index_ranges{index_ranges}
	, m_first_empty_range{}
{
	reset();
}

void Occluder::reset()
{
	m_empty_ranges[m_N / 2] = {Inf, NegOne};
	m_index_ranges[0] = {Inf, 0};
	m_first_empty_range = m_N;
}

bool Occluder::filled() const
{
	return (m_first_empty_range == 0) && (m_empty_ranges[0].end == Inf);
}

bool Occluder::insert(uint8_t index, int32_t L, int32_t R)
{
	// Subsume ranges until first range with start after R
	auto subsume = [this](uint8_t index, int32_t L, int32_t R) {
		auto cursor = L;

		auto inserted = false;

		// Find first range that starts after R
		// Store gaps between ranges
		while (!((R + 1) < m_empty_ranges[cursor / 2].next)) {
			m_index_ranges[m_empty_ranges[cursor / 2].end + 1] = IndexRange
				{ .idx = index
				, .next = m_empty_ranges[cursor / 2].next
			};
			cursor = m_empty_ranges[cursor / 2].next;

			inserted = true;
		}

		// Ends past last range, right-extend last range
		if (m_empty_ranges[cursor / 2].end < R) {
			m_index_ranges[m_empty_ranges[cursor / 2].end + 1] = IndexRange
				{ .idx = index
				, .next = uint8_t(R + 1)
			};

			inserted = true;
		}

		// Update end and next of range
#if 0
		m_empty_ranges[first / 2].end = std::max(R, m_empty_ranges[cursor / 2].end);
		m_empty_ranges[first / 2].next = m_empty_ranges[cursor / 2].next;
#else
		// Saves an indirect load
		static_assert(sizeof(uint16_t) == sizeof(m_empty_ranges[0]));
		((uint16_t*)m_empty_ranges)[L / 2]
			= ((uint16_t const*)m_empty_ranges)[cursor / 2];
		if (m_empty_ranges[L / 2].end < R) {
			m_empty_ranges[L / 2].end = R;
		}
#endif

		return inserted;
	};

	// Find first range overlapping with LR
	// Or first gap containing LR
	auto prev_next = &m_first_empty_range;
	auto cursor = m_first_empty_range;
	while (!((L - 1) <= m_empty_ranges[cursor / 2].end)) {
		prev_next = &m_empty_ranges[cursor / 2].next;
		cursor = m_empty_ranges[cursor / 2].next;
	}

	// LR disjoint in gap before cursor
	if ((R + 1) < cursor) {

		// Store new range and update previous cell
		m_index_ranges[L] = IndexRange
			{ .idx = index
			, .next = uint8_t(R + 1)
		};
		m_empty_ranges[L / 2] = {(uint8_t)R, cursor};
		*prev_next = L;

		return true;

	// L left-extends cursor
	} else if (L < cursor) {

		// Store new range and update previous cell
		m_index_ranges[L] = IndexRange
			{ .idx = index
			, .next = cursor
		};
#if 0
		m_empty_ranges[L / 2].end = m_empty_ranges[cursor / 2].end;
		m_empty_ranges[L / 2].next = m_empty_ranges[cursor / 2].next;
#else
		// Saves a bl memcpy
		static_assert(sizeof(uint16_t) == sizeof(m_empty_ranges[0]));
		((uint16_t*)m_empty_ranges)[L / 2]
			= ((uint16_t const*)m_empty_ranges)[cursor / 2];
#endif
		*prev_next = L;

		// Subsume ranges until first range with start after R
		subsume(index, L, R);

		return true;

	// L begins at or inside cursor
	} else {

		// Completely occluded
		if (R <= m_empty_ranges[cursor / 2].end) {
			return false;

		// Subsume ranges until first range with start after R
		} else {
			return subsume(index, cursor, R);
		}
	}
}

struct Drawseg
{
	bsp::Linedef const* linedef;

	// Calculated in project
	Angle angle1, angle2; // Angles of v1, v2
	h_fp h1, h2; // Scanline start / end in [0, H - 1]

	// Calculated in calculateYscale
	Fp<16> invscale1, dinvscale_dh; // Ratio of screen dist. to tex dist.
	Angle normal_angle; // Normal angle originating at camera
	coord_fp normal_length; // Length of normal to linedef
	coord_fp ty_normal; // Normal texture y-intersection

	bool project(uint8_t const* cos_values, uint8_t const* tan_values,
		D_fp D, coord_fp cx, coord_fp cy, Angle theta);
	void calculateYScale(int32_t const* inv_cos_values, D_fp D);
	RenderParams calculateXScale(uint8_t const* tan_values,
		D_fp D, coord_fp cz, h_fp h);
};

bool Drawseg::project(uint8_t const* cos_values, uint8_t const* tan_values,
	D_fp D, coord_fp cx, coord_fp cy, Angle theta)
{
	// Adjust points and angles so that (cx, cy, cz) is at origin and
	// theta is at zero angle
	auto v1x = linedef->v1.x - cx;
	auto v1y = linedef->v1.y - cy;
	auto v2x = linedef->v2.x - cx;
	auto v2y = linedef->v2.y - cy;

	// Normal angle is stored oriented away from linedef, orient here
	// away from camera and towards linedef.
	// After this point, "normal" will refer to this adjusted normal
	// from camera to linedef
	normal_angle = linedef->normal_angle - theta + pi;

	dbgprintf(stdout,
		"Relative to camera at (%.02f, %.02f) angle 0x%04x, linedef\n"
		"  vertices are (%.02f, %.02f) -> (%.02f, %.02f) normal angle 0x%04x\n",
		cx.to_float(), cy.to_float(), theta.as_uint16_t(),
		v1x.to_float(), v1y.to_float(), v2x.to_float(), v2y.to_float(),
		normal_angle.as_uint16_t());

	// If normal is pointing towards from camera, linedef back is showing
	if ((normal_angle > pi2) && (normal_angle < threepi2)) {
		dbgprintf(stdout,
			"Linedef's normal angle faces camera (back is showing), "
			"culled\n");

		return false;
	}

	// Angle from vertices to 0
	angle1 = safe_atan2(v1y.to_float(), v1x.to_float()) - theta;
	angle2 = safe_atan2(v2y.to_float(), v2x.to_float()) - theta;

	dbgprintf(stdout,
		"Vertex 1 angle: 0x%04x. Vertex 2 angle: 0x%04x\n",
		angle1.as_uint16_t(), angle2.as_uint16_t());

	// Calculate length of normal from camera to seg
	// and texture y-intersection point of normal
	{
		// Only supporting rendering single-sided linedefs for now
		dbgassert(linedef->front && !linedef->back);
		auto sidedef = linedef->front;

		// Angle from v1 to normal
		auto angle1_normal = angle1 - normal_angle;

		// Distance from camera to v1
		auto dist1 = point_distance_from_origin(v1x, v1y);

		// cos angle1_normal = normal_length / dist1
#if 1
		normal_length = cos_mul(cos_values, angle1_normal, dist1).shift_to<8>();
#else
		normal_length = (lu_cos(angle1_normal) * dist1).shift_to<8>();
#endif

		// Find y-intersection of normal with texture
#if 1
		auto ty_v1_to_normal = tan_mul(tan_values, angle1_normal,
			normal_length.shift_to<8>());
#else
		auto ty_v1_to_normal = lu_tan(angle1_normal) * normal_length.shift_to<8>();
#endif
		ty_normal = Fp<8>{sidedef->ty1} + ty_v1_to_normal.shift_to<8>();

		dbgprintf(stdout,
			"Angle v1->norm 0x%04x, distance cam->v1 %.02f, normal length\n"
			"  (distance cam->linedef) %.02f, v1 at texture %3d\n"
			"  normal->texture y-int %.02f\n",
			angle1.as_uint16_t(), dist1.to_float(), normal_length.to_float(),
			sidedef->ty1, ty_normal.to_float());
	}

	// Calculate FOV from D and H
	auto fov_top = safe_atan2((H / 2), D.to_float());
	auto fov_bottom = safe_atan2(-(H / 2), D.to_float());

	// Clip angles to FOV
	auto clip_fov = [](Angle fov_top, Angle fov_bottom, Angle a) {
		return (a > pi) ? std::max(a, fov_bottom) : std::min(a, fov_top);
	};
	angle1 = clip_fov(fov_top, fov_bottom, angle1);
	angle2 = clip_fov(fov_top, fov_bottom, angle2);

	dbgprintf(stdout,
		"Clipped to FOV, vertex 1 angle: 0x%04x vertex 2 angle 0x%04x\n",
		angle1.as_uint16_t(), angle2.as_uint16_t());

	// Find scanline intersection of rays from camera to vertices
	// angle_to_h is inclusive of bottom scanline, exclude it
#if 1
	h1 = angle_to_h(tan_values, D, angle1);
	h2 = angle_to_h(tan_values, D, angle2) - 1;
#else
	h1 = angle_to_h(D, angle1);
	h2 = angle_to_h(D, angle2) - 1;
#endif

	if (h1 > h2) {
		dbgprintf(stdout,
			"Scanlines %d - %d have negative span, culled\n",
			h1.as<int32_t>(), h2.as<int32_t>());

		return false;
	}

	return true;
}

void Drawseg::calculateYScale(int32_t const* inv_cos_values, D_fp D)
{
	// Find skew angles from rays to normal
	auto skew1 = normal_angle - angle1;
	auto skew2 = normal_angle - angle2;

	// Find length of rays from camera to vertices
	// cos skew = normal_length / ray_length
#if 1
	auto ray1_length = (normal_length * inv_cos(inv_cos_values, skew1)
		.shift_to<8>()).shift_to<7>();
	auto ray2_length = (normal_length * inv_cos(inv_cos_values, skew2)
		.shift_to<8>()).shift_to<7>();
#else
	auto ray1_length = safe_div_cos<8>(normal_length, skew1).shift_to<7>();
	auto ray2_length = safe_div_cos<8>(normal_length, skew2).shift_to<7>();
#endif

	// Find inverse scale factors
	// .23 leaves 8 whole bits for distance to screen
	// distance_to_screen(D, 0) <= 2^8 - 1 => D < ~242
	invscale1 = (ray1_length != 0)
#if 1
		? distance_to_screen(inv_cos_values, D, h1).shift_to<23>() / ray1_length
#else
		? distance_to_screen(D, h1).shift_to<23>() / ray1_length
#endif
		: Fp<16>::max;

	// Distance to screen is relative to top of scanline
	// (exclusive of the height of scanline h)
	// Scale at end of seg must calculate to the bottom of scanline h2
	// (top of scanline h2 + 1)
	// .23 leaves 8 bits for distance to screen
	// distance_to_screen(D, 160) <= 2^8 - 1 => D < ~242
	auto invscale2 = (ray2_length != 0)
#if 1
		? distance_to_screen(inv_cos_values, D, h2 + 1).shift_to<23>() / ray2_length
#else
		? distance_to_screen(D, h2 + 1).shift_to<23>() / ray2_length
#endif
		: Fp<16>::max;

	// Calculate inverse scale line
	dinvscale_dh = (invscale2 - invscale1) / Fp<0>{h2 - h1};

	dbgprintf(stdout,
		"Scanline 1: %3d had skew angle 0x%04x, ray length %.02f,"
		"inv. scale factor %.06f\n"
		"Scanline 2: %3d had skew angle 0x%04x, ray length %.02f,"
		"inv. scale factor %.06f\n",
		h1.as<int32_t>(), skew1.as_uint16_t(), ray1_length.to_float(),
			invscale1.to_float(),
		h2.as<int32_t>(), skew2.as_uint16_t(), ray2_length.to_float(),
			invscale2.to_float());
}

RenderParams Drawseg::calculateXScale(uint8_t const* tan_values,
	D_fp D, coord_fp cz, h_fp h)
{
	auto z1 = linedef->z1 - cz;
	auto z2 = linedef->z2 - cz;

	// Only supporting rendering single-sided linedefs for now
	dbgassert(linedef->front && !linedef->back);
	auto sidedef = linedef->front;

	// Calculate texture x-span (inclusive)
	auto tx1 = Fp<0>{sidedef->tx1};
	auto tx2 = Fp<0>{sidedef->tx1} + (z2 - z1).floor() - 1;

	// Get inverse scale for this scanline
	auto invscale = invscale1 + dinvscale_dh * (h - h1);

	// Find screen column for z-span
	// .24 leaves 7 whole bits for W/2 + z1 * invscale => sc1 <= 2^7 - 1
	auto sc1 = (Fp<24>{W/2}
		+ z1 * invscale).ceil();
	// .23 leaves 8 whole bits for W/2 + z2 * invscale => sc2 <= 2^8 - 1
	auto sc2 = (Fp<23>{W/2}
		+ z2 * invscale.shift_to<15>()).floor()
		- Fp<0>{1};

	// Find dxx and Pa such that
	// tx1 = dxx + Pa * sc1
	// tx2 = dxx + Pa * sc2
	auto dsc = sc2 - sc1;
	auto Pa = (tx2 - tx1).shift_to<8>() / dsc;
	auto dxx = (tx1 * sc2 - tx2 * sc1).shift_to<8>() / dsc;

	// Adjust dxx so that rounding down in final affine calculation
	// is equivalent to rounding here
	dxx += dx_fp{0.5};

	// Calculate texture y-coordinate
	// Right triange with base normal_length and height skew_ty
	// Hyp. is ray through h intersecting texture at ty
	// Texture y-offset dxy is equal to ty
	auto skew = normal_angle - h_to_angle(D, h);
#if 1
	auto skew_ty = tan_mul(tan_values, skew, normal_length);
#else
	auto skew_ty = lu_tan(skew) * normal_length;
#endif
	auto dxy = ty_normal + skew_ty.shift_to<8>();

	// Adjust dxy so that rounding down in final affine calculation
	// is equivalent to rounding here
	dxy += dx_fp{0.5};

	// Clip x1, x2 to screen edges
	sc1 = std::max(Fp<0>{0}, sc1);
	sc2 = std::min(Fp<0>{W - 1}, sc2);

	// Calculate diminished lighting
	auto blendFade = (invscale < Fp<16>(1))
		? Fp<0>(17) - (invscale * Fp<0>(17)).ceil()
		: Fp<0>(0);

#if 0
	dbgprintf(stdout,
		"Scanline %3d mapped to texture y-coordinate %3d\n",
		h, int32_t(ty.to_float()));
#endif

	return RenderParams
		{ .win0Horz =
			{ sc2.shift_to<0>().as<uint8_t>()
			, sc1.shift_to<0>().as<uint8_t>()}
		, .Pa = Pa.shift_to<8>().as<int16_t>()
		, .dx =
			{ dxx.shift_to<8>().as<int32_t>()
			, dxy.shift_to<8>().as<int32_t>()}
		, .blendFade = blendFade.shift_to<0>().as<uint16_t>()
	};
}

#ifdef SYS_SDL
static auto minimap = Minimap{400, 400};
#endif

IWRAM_CODE
bool World::Render(std::array<RenderParams, Sys::screenHeight>& renderParams)
{
	// Sorted sector storage
	static bsp::Sector const* _sorted_sectors[Map::sectors.size()];
	static auto sortedSectors = ArrayPtr<bsp::Sector const*>{_sorted_sectors,
		Map::sectors.size()};

	// Drawseg storage
	static Drawseg drawsegs[Sys::screenHeight];
	static auto next_drawseg_index = size_t{};

	// Occluder storage
	static auto occluderStorage = Occluder::make_Storage<Sys::screenHeight>();
	static auto drawsegIndexRanges
		= Occluder::make_IndexRanges<Sys::screenHeight>();
	static auto occluder = Occluder{Sys::screenHeight, occluderStorage.begin(),
		drawsegIndexRanges.begin()};

	// Tracking last camera state
	static auto lastCamera = World::Camera{};

	auto const moved_xy = (lastCamera.x != m_camera.x) 
		|| (lastCamera.y != m_camera.y);
	auto const moved_z = (lastCamera.z != m_camera.z);
	auto const rotated = (lastCamera.D != m_camera.D)
		|| (lastCamera.theta != m_camera.theta);

	// If camera did not change, no re-rendering is required
	if (!moved_xy && !moved_z && !rotated) {
		return false;
	}

	// Only X/Y-position change can result in new sector ordering
	if (moved_xy) {
		bsp::sort_sectors_from(sortedSectors.begin(), Map::nodes,
			m_camera.x, m_camera.y);
	}

	// Occlude, project, and y-scale linedefs
	// Only x-scaling sidedefs is needed if only z-position changed
	if (moved_xy || rotated) {

		// Reset occlusion state and saved drawseg index
		occluder.reset();
		next_drawseg_index = 0;

#ifdef SYS_SDL
		minimap.renderReset(Map::sectors, Map::nodes, Map::linedefs,
			m_camera.D, m_camera.x, m_camera.y, m_camera.z, m_camera.theta);
#endif

		// Draw sectors by order of distance to camera
		for (auto&& sector : sortedSectors) {

			// Attempt to render each linedef in sector
			for (auto&& linedefId : sector->linedefIds) {
				auto const& linedef = Map::linedefs[linedefId];

				// Don't render double-sided linedefs
				if (linedef.front && linedef.back) {
					continue;
				}

				// Create drawseg for linedef
				auto& drawseg = drawsegs[next_drawseg_index];
				drawseg.linedef = &linedef;

				// Project linedef onto screen
				if (!drawseg.project(m_cosValues, m_tanValues,
					m_camera.D, m_camera.x, m_camera.y, m_camera.theta)) {
					continue;
				}

				// Occlude projected linedef
				if (!occluder.insert(next_drawseg_index,
					drawseg.h1.as<int32_t>(), drawseg.h2.as<int32_t>())) {
					continue;
				}

				drawseg.calculateYScale(m_invCosValues, m_camera.D);

				// Preserve generated drawseg
				next_drawseg_index++;

				// If all rows on screen have been filled, exit sector draw
				if (occluder.filled()) { break; }
			}

			// If all rows on screen have been filled, exit map draw
			if (occluder.filled()) { break; }
		}
	}

	// X-scale sidedefs to calculate new affine parameters
	for (size_t h1 = 0; h1 < Sys::screenHeight; /* updated in loop */) {
		auto& drawseg = drawsegs[drawsegIndexRanges[h1].idx];
		auto next_h1 = drawsegIndexRanges[h1].next;

		for (uint32_t h = h1; h < next_h1; h++) {
			renderParams[h] = drawseg.calculateXScale(m_tanValues,
				m_camera.D, m_camera.z, h);
		}

#ifdef SYS_SDL
		minimap.highlight(*drawseg.linedef);
#endif
		h1 = next_h1;
	}

	// Update last camera state
	lastCamera = m_camera;

#ifdef SYS_SDL
	// Copy minimap to screen
	for (int x = 0; x < 400; x++) {
		for (int y = 0; y < 400; y++) {
			auto const& pix = minimap.at(x, y);
			sys.DrawPx(sys.screenWidth + x, 400 - y,
			pix[2] / 8, pix[1] / 8, pix[0] / 8);
		}
	}
#endif


	return true;
}
