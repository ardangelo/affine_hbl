#pragma once

#include "math.hpp"
#include "vram.hpp"

static constexpr auto H = int32_t{160};
static constexpr auto W = int32_t{240};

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
	int32_t screenblock; // Screenblock storing this seg's tilemap
	uint16_t tx1; // Offset from left of screenblock to z1
	uint16_t ty1; // Offset from top of screenblock to v1
	Angle normal_angle;

	Sidedef const* front;
	Sidedef const* back;

	constexpr Linedef(Vertex const& v1_, Vertex const& v2_,
		coord_fp z1_, coord_fp z2_,
		uint16_t tx1_, uint16_t ty1_,
		Sidedef const* front_, Sidedef const* back_)
		: v1{v1_}
		, v2{v2_}
		, z1{z1_}
		, z2{z2_}
		, screenblock{}
		, tx1{tx1_}
		, ty1{ty1_}
		, normal_angle{}
		, front{front_}
		, back{back_}
	{
		auto const dx = v2.x - v1.x;
		auto const dy = v2.y - v1.y;

		// Angle from 0 to seg
		auto seg_angle = safe_atan2(dy, dx);

		normal_angle = seg_angle - pi2;
	}
};

struct Sector
{
	using id = ssize_t;

	Color color;
	std::array<Linedef::id, 16> segIds;
};

struct Sidedef
{
	Sector const& sector;
	Color color;

	constexpr Sidedef(Sector const& sector_)
		: sector{sector_}
		, color{sector.color}
	{}
};

struct Node
{
	Vertex v1, v2;
	Sector const* frontSector;
	Sector const* backSector;
	int frontNodeIdx;
	int backNodeIdx;
};

struct ExampleMap
{

static constexpr auto sectors = std::array<Sector, 3>
	{ Sector{0x001F // Blue / right of triangle
		, 0, 1, 2, 3, 4, 5, 6, -1}
	, Sector{0x7C00 // Red / left above triangle
		, 7, 8, 9, 10, -1}
	, Sector{0x03E0 // Green / left below triangle
		, 11, 12, -1}
};

static constexpr auto vertices = std::array<Vertex, 10>
	// surrounding box
	{ Vertex{ 200,0}, Vertex{  0,  200}, Vertex{-200,0}, Vertex{0, -200}
	, Vertex{  40, -140}, Vertex{-40, -140}, Vertex{   0, -180} // isoceles triangle
	, Vertex{  60, -140}, Vertex{-60, -140} // split on straight triangle base
	, Vertex{  10, -190} // split on lower triangle leg
};

static constexpr auto sidedefs = std::array<Sidedef, 16>
	{ Sidedef{sectors[0]}
	, Sidedef{sectors[0]}
	, Sidedef{sectors[0]}
	, Sidedef{sectors[0]}
	, Sidedef{sectors[0]}
	, Sidedef{sectors[0]}
	, Sidedef{sectors[0]}

	, Sidedef{sectors[1]}
	, Sidedef{sectors[1]}
	, Sidedef{sectors[1]}
	, Sidedef{sectors[1]}
	, Sidedef{sectors[1]}

	, Sidedef{sectors[2]}
	, Sidedef{sectors[2]}
	, Sidedef{sectors[2]}
	, Sidedef{sectors[2]}
};

static constexpr auto linedefs = std::array<Linedef, 13>
	{ Linedef{vertices[0], vertices[1], -100,100, 0,0, &sidedefs[0], nullptr} // 0
	, Linedef{vertices[1], vertices[2], -100,100, 0,0, &sidedefs[1], nullptr}
	, Linedef{vertices[2], vertices[8], -100,100, 0,0, &sidedefs[2], nullptr}
	, Linedef{vertices[8], vertices[5], -100,100, 0,0, &sidedefs[3], &sidedefs[7]}
	, Linedef{vertices[5], vertices[4], -100,100, 0,0, &sidedefs[4], nullptr}
	, Linedef{vertices[4], vertices[7], -100,100, 0,0, &sidedefs[5], &sidedefs[14]}
	, Linedef{vertices[7], vertices[0], -100,100, 0,0, &sidedefs[6], nullptr}

	// Sec 0 -> Sec 1 via 5 -> 8
	, Linedef{vertices[8], vertices[3], -100,100, 0,0, &sidedefs[ 8], nullptr} // 7
	, Linedef{vertices[3], vertices[9], -100,100, 0,0, &sidedefs[ 9], nullptr}
	, Linedef{vertices[9], vertices[6], -100,100, 0,0, &sidedefs[10], &sidedefs[12]}
	, Linedef{vertices[6], vertices[5], -100,100, 0,0, &sidedefs[11], nullptr}

	// Sec 1 -> Sec 2 via 6 -> 9
	, Linedef{vertices[9], vertices[7], -100,100, 0,0, &sidedefs[13], nullptr} // 11
	, Linedef{vertices[4], vertices[6], -100,100, 0,0, &sidedefs[15], nullptr}
};

static constexpr auto nodes = std::array<Node, 2>
	{ Node{vertices[5], vertices[4], &sectors[0], nullptr, -1,  1}
	, Node{vertices[6], vertices[5], &sectors[1], &sectors[2], -1, -1}
};

};

static constexpr auto
on_right_side(coord_fp x, coord_fp y,
	coord_fp v1_x, coord_fp v1_y,
	coord_fp v2_x, coord_fp v2_y)
{
	auto const d_x = x - v2_x;
	auto const d_y = y - v2_y;
	auto const t_x = x - v1_x;
	auto const t_y = y - v1_y;

	// <v1_x, v1_y, 0> x <v2_x, v2_y, 0> = <0, 0, z>
	// z-component of this cross-product
	auto const cross_product_z = coord_fp{d_x * d_y} - coord_fp{t_x * t_y};

	return cross_product_z > 0;
}

template <size_t NumNodes, size_t NumSectors>
static constexpr size_t
sort_sectors_from_cursor(coord_fp x, coord_fp y,
	std::array<Node, NumNodes> const& nodes, size_t node_cursor,
	std::array<Sector const*, NumSectors>& result, size_t result_cursor)
{
	while (result_cursor < NumSectors) {
		auto const& node = nodes[node_cursor];
		auto const on_front_side = bsp::on_right_side(x, y, node.v1.x, node.v1.y, node.v2.x, node.v2.y);

		if (on_front_side) {
			if (node.frontSector != nullptr) {
				result[result_cursor++] = node.frontSector;
			} else {
				result_cursor = sort_sectors_from_cursor(x, y,
					nodes, node.frontNodeIdx, result, result_cursor);
			}
			if (node.backSector != nullptr) {
				result[result_cursor++] = node.backSector;
			} else {
				result_cursor = sort_sectors_from_cursor(x, y,
					nodes, node.backNodeIdx, result, result_cursor);
			}
		} else {
			if (node.backSector != nullptr) {
				result[result_cursor++] = node.backSector;
			} else {
				result_cursor = sort_sectors_from_cursor(x, y,
					nodes, node.backNodeIdx, result, result_cursor);
			}
			if (node.frontSector != nullptr) {
				result[result_cursor++] = node.frontSector;
			} else {
				result_cursor = sort_sectors_from_cursor(x, y,
					nodes, node.frontNodeIdx, result, result_cursor);
			}
		}
	}
	return result_cursor;
}

template <typename Map>
static constexpr auto
sort_sectors_from(coord_fp x, coord_fp y)
{
	std::array<Sector const*, Map::sectors.size()> result = {};
	sort_sectors_from_cursor(x, y, Map::nodes, 0, result, 0);
	return result;
}

template <typename Map>
static constexpr auto
sector_for(coord_fp x, coord_fp y)
{
	return *sort_sectors_from<Map>(x, y)[0];
}

#if 0
	constexpr auto calculateDrawseg(coord_fp a_y, coord_fp a_z, angle_fp theta, screen_fp h_1, screen_fp h_2, Linedef const* linedef) const
	{
		auto const [normal_angle, normal_dist] = [](coord_fp a_y, coord_fp a_z, Linedef const* linedef) {

			auto const normal_angle = recenter(linedef->slope + pi / 2);

			auto const v1_cam_world_angle = recenter(safe_atan2(linedef->v1.y - a_y, linedef->v1.z - a_z));

			auto const linedef_v1_world_angle = v1_cam_world_angle - linedef->slope;

			auto const v1_cam_dist = point_distance(linedef->v1.y - a_y, linedef->v1.z - a_z);

			auto const normal_dist = abs(coord_fp{bsp::sin(linedef_v1_world_angle) * v1_cam_dist});

			return std::make_tuple(normal_angle, normal_dist);
		}(a_y, a_z, linedef);

		auto const scale_h = [](angle_fp normal_angle, coord_fp normal_dist, angle_fp theta, int h) {
			auto const y = (screen_fp)(h - 80);
			auto const skew = normal_angle - (theta + ytoviewangle(y));
			auto const dist = abs(normal_dist * safe_div_cos(skew));

			return (dist > 0)
				? ytodistance(y) / dist
				: std::numeric_limits<scale_fp>::max();
		};

		auto const scale_1 = scale_h(normal_angle, normal_dist, theta, h_1);
		auto const scale_2 = scale_h(normal_angle, normal_dist, theta, h_2);

		return Drawseg
			{ .scale_1   = scale_1
			, .dscale_dh = (scale_2 - scale_1) / (h_2 - h_1)
			, .tex_1 = 16
			, .linedef = linedef
		};
	}

	template <typename T, size_t N>
	static void array_insert(std::array<T, N>& arr, size_t& cursor, size_t idx, T const& elem)
	{
		cursor++;
		for (auto i = cursor; i > idx; i--) {
			arr[i] = arr[i - 1];
		}
		arr[idx] = elem;
	}

	template <typename T, size_t N>
	static auto array_pop(std::array<T, N>& arr, size_t& cursor, size_t idx)
	{
		auto const result = arr[idx];
		cursor--;
		for (auto i = idx; i < cursor; i++) {
			arr[i] = arr[i + 1];
		}
		return result;
	}

	template <typename T, size_t N>
	static void array_append(std::array<T, N>& arr, size_t& cursor, T const& elem)
	{
		arr[cursor++] = elem;
	}

	template <typename T, size_t N>
	static auto& array_last(std::array<T, N>& arr, size_t const& cursor)
	{
		return arr[cursor - 1];
	}

	constexpr void occludeDrawseg(h_fp h1, h_fp h2, Drawseg const* drawseg)
	{
		auto printOD = [this]() {
			fprintf(stderr, "drawranges: ");
			for (size_t i = 0; i < m_next_drawrange; i++) {
				fprintf(stderr, "(%d, %d, %p) ", m_drawranges[i].range.top, m_drawranges[i].range.bottom, m_drawranges[i].drawseg);
			}
			fprintf(stderr, "\n");
			fprintf(stderr, "occlusions: ");
			for (size_t i = 0; i < m_next_occlusion; i++) {
				auto const [h1, h2] = m_occlusions[i];
				fprintf(stderr, "(%d, %d) ", h1, h2);
			}
			fprintf(stderr, "\n");
		};

		printOD();
		fprintf(stderr, "occlude %d, %d\n", h1, h2);
		// 0 [T1 h1<=B1+ T2<=h2 B2] 160
		// 0 [T1 B1+]__[<h1 h2<]__[T2 B2] 160
		// 0 [T1 h1<=B1+ h2<]__[T2 B2] 160
		// 0 [T1 B1+]__[<h1 T2<=h2 B2] 160
		for (size_t i = 0; i < m_next_occlusion - 1; ) {
			auto const b1 = m_occlusions[i].bottom;
			auto const t2 = m_occlusions[i + 1].top;

			auto const h1_past_b1 = h1 <= b1 + 1;
			auto const h2_past_t2 = t2 <= h2;
			auto const h1_in_gap  = (b1 + 1 < h1) && (h1 < t2);
			auto const h2_in_gap  = (b1 + 1 < h2) && (h2 < t2);

			fprintf(stderr, "b1: %d, t2: %d: ", b1, t2);

			// Big. Remove gap
			if (h1_past_b1 && h2_past_t2) {
				fprintf(stderr, "big\n");
				m_occlusions[i].bottom = m_occlusions[i + 1].bottom;
				array_pop(m_occlusions, m_next_occlusion, i + 1);
				array_append(m_drawranges, m_next_drawrange, Drawrange
					{ .range = Range{b1 + 1, t2}
					, .drawseg = drawseg
				});
				continue;

			// Small. Insert new
			} else if (h1_in_gap && h2_in_gap) {
				fprintf(stderr, "small\n");
				array_insert(m_occlusions, m_next_occlusion, i + 1, {h1, h2});
				array_append(m_drawranges, m_next_drawrange, Drawrange
					{ .range = Range{h1 + 1, h2}
					, .drawseg = drawseg
				});
				break;

			// h2 in gap, h1 over b1. Extend b1 down to h2
			} else if (h1_past_b1 && h2_in_gap) {
				fprintf(stderr, "h2 in gap\n");
				m_occlusions[i].bottom = h2;
				array_append(m_drawranges, m_next_drawrange, Drawrange
					{ .range = Range{b1 + 1, h2}
					, .drawseg = drawseg
				});
				break;

			// h1 in gap, h2 over t2. Extend t2 up to h1
			} else if (h1_in_gap && h2_past_t2) {
				fprintf(stderr, "h1 in gap\n");
				m_occlusions[i + 1].top = h1;
				array_append(m_drawranges, m_next_drawrange, Drawrange
					{ .range = Range{h1 + 1, t2}
					, .drawseg = drawseg
				});
				break;
			} else {
				fprintf(stderr, "none\n");
			}

			i++;
		}

		fprintf(stderr, "completed\n");
		printOD();
		fprintf(stderr, "\n");
	}

	template <typename Map, size_t NumSectors>
	constexpr void
	calculateDrawranges(coord_fp a_y, coord_fp a_z, angle_fp theta,
		std::array<Sector const*, NumSectors> const& sortedSectors)
	{
		for (auto&& sectorPtr : sortedSectors) {
			for (auto const segId : sectorPtr->segIds) {
				if (segId < 0) { break; }
				auto const segPtr = &Map::linedefs[segId];

				if (segPtr->front && segPtr->back) { continue; }
				auto const angle_1 = bsp::viewangle_for(a_y, a_z, theta,
					segPtr->v1.y, segPtr->v1.z);
				auto const angle_2 = bsp::viewangle_for(a_y, a_z, theta,
					segPtr->v2.y, segPtr->v2.z);
				if (angle_2 > angle_1) { continue; }
				if ((abs(angle_1) >= bsp::pi / 2)
				 && (abs(angle_2) >= bsp::pi / 2)) { continue; }

				auto const y_1 = bsp::viewangletoy(angle_1);
				auto const y_2 = bsp::viewangletoy(angle_2);

				auto const h_1 = int(y_2 + 80);
				auto const h_2 = int(y_1 + 80);

				if (rangeVisible(h_1, h_2)) {
					auto drawseg = calculateDrawseg(a_y, a_z, theta, h_1, h_2, segPtr);
					array_append(m_drawsegs, m_next_drawseg, drawseg);
					auto const drawsegPtr = &array_last(m_drawsegs, m_next_drawseg);
					occludeDrawseg(h_1, h_2, drawsegPtr);
				}

				if (fullyOccluded()) {
					return;
				}
			}
		}

		assert(false);
	}

	constexpr auto begin() const { return m_drawranges.begin(); }
	constexpr auto end()   const { return m_drawranges.begin() + m_next_drawrange; }
};
#endif

} // namespace bsp
