#pragma once

#include <algorithm>

#include "math.hpp"
#include "vram.hpp"

#include "BSP.hpp"

static constexpr auto D = float{120};

static constexpr auto bytes_per_pixel = size_t{3};

template <int height, int width>
struct Minimap
{
public: // members
	static constexpr auto R = int{width / 2};
	static constexpr auto T = int{height / 2};
	std::array<std::array<std::array<unsigned char, bytes_per_pixel>, width + 1>, height + 1> buf;

private: // internal interface
	void plotPt(coord_fp x, coord_fp y, int r, int g, int b)
	{
		if ((abs(y) > T) || (abs(x) > R)) { return; }
		auto const row = std::clamp(int(y) + T, 0, height);
		auto const col = std::clamp(int(x) + R, 0, width);
		buf[height - row][col][2] = r;
		buf[height - row][col][1] = g;
		buf[height - row][col][0] = b;
	};

	void plotLine(coord_fp v1_x, coord_fp v1_y,
		coord_fp v2_x, coord_fp v2_y,
		int r, int g, int b)
	{
		auto const dx = v2_x - v1_x;
		auto const dy = v2_y - v1_y;
		if (dx == 0) {
			if (dy > 0) {
				for (int i = 0; i < dy; i++) {
					plotPt(v1_x, v1_y + i, r, g, b);
				}
			} else {
				for (int i = dy; i < 0; i++) {
					plotPt(v1_x, v1_y + i, r, g, b);
				}
			}
		} else {
			auto const m = float(dy) / dx;
			if (dx > 0) {
				for (int i = 0; i < dx; i++) {
					plotPt(v1_x + i, v1_y + m * i, r, g, b);
				}
			} else {
				for (int i = dx; i < 0; i++) {
					plotPt(v1_x + i, v1_y + m * i, r, g, b);
				}
			}
		}
	};

	void plotPolar(coord_fp v_x, coord_fp v_y, coord_fp mag,
		Angle a, int r, int g, int b)
	{
		auto const d_y = coord_fp(a.sin() * mag);
		auto const d_x = coord_fp(a.cos() * mag);
		plotLine(v_x, v_y, v_x + d_x, v_y + d_y, r, g, b);
	}

	static inline auto rgb15(Color const rgb)
	{
		return std::make_tuple
			( (rgb >> 10) & 0x1f
			, (rgb >>  5) & 0x1f
			, (rgb >>  0) & 0x1f
		);
	};

public: // interface

	// Draw sectors, linedefs, and camera screen & field of view
	void renderReset(size_t num_sectors,
		ArrayPtr<bsp::Node const> const& nodes,
		ArrayPtr<bsp::Linedef const> const& linedefs,
		coord_fp cx, coord_fp cy,
		coord_fp cz, Angle theta)
	{
		buf = {};

		// Sector sort storage
		bsp::Sector const* _sorted_sectors[num_sectors];
		auto sortedSectors = ArrayPtr<bsp::Sector const*>{_sorted_sectors,
			num_sectors};

		// Sort sectors from camera
		bsp::sort_sectors_from(sortedSectors.begin(), nodes, cx, cy);
		auto camSector = sortedSectors[0];

		// Draw sectors by their color
		for (int y = -T; y <= T; y++) {
			for (int x = -R; x <= R; x++) {

				// Find sector for this coordinate
				bsp::sort_sectors_from(sortedSectors.begin(), nodes, x, y);
				auto sector = sortedSectors[0];

				// Color camera's sector brighter
				auto const bright = (sector->color == camSector->color)
					? 4 : 1;
				auto const [r, g, b] = rgb15(sector->color);

				// Plot coordinate
				plotPt(x, y, r * bright, g * bright, b * bright);
			}
		}

		// Plot camera's origin
		plotPt(cx, cy, 0xff, 0xff, 0xff);

		// Draw one-sided linedefs in yellow, two-sided in red
		for (auto&& sector : sortedSectors) {

			for (auto&& linedefId : sector->linedefIds) {
				auto const& ld = linedefs[linedefId];

				auto const [r, g, b] = (ld.back != nullptr)
					? std::make_tuple(0x7f, 0x00, 0x00)
					: std::make_tuple(0x7f, 0x7f, 0x00);
				plotLine(ld.v1.x, ld.v1.y, ld.v2.x, ld.v2.y, r, g, b);
			}
		}

		// Draw x, y axes of screen plane
		auto const so_y = cy + theta.sin() * D;
		auto const so_x = cx + theta.cos() * D;
		auto const sx_y = so_y + (theta + pi2).sin() * 80;
		auto const sx_x = so_x + (theta + pi2).cos() * 80;
		plotLine(cx, cy, so_x, so_y, 0x7f, 0x7f, 0x7f);
		plotLine(so_x, so_y, sx_x, sx_y, 0x7f, 0x7f, 0x7f);
		plotLine(cx, cy, sx_x, sx_y, 0x3f, 0x3f, 0x3f);

		// Draw bottom of field of view
		auto const ray1 = theta + safe_atan2(-80.0, D);
		auto const cast1_y = cy + ray1.sin() * 1000;
		auto const cast1_x = cx + ray1.cos() * 1000;
		plotLine(cx, cy, cast1_x, cast1_y, 0x00, 0x7f, 0x00);

		// Draw top of field of view
		auto const ray2 = theta + safe_atan2(80.0, D);
		auto const cast2_y = cy + ray2.sin() * 1000;
		auto const cast2_x = cx + ray2.cos() * 1000;
		plotLine(cx, cy, cast2_x, cast2_y, 0x00, 0x7f, 0x00);
	}

	// Highlight this linedef on minimap in white
	void highlight(bsp::Linedef const& linedef, int32_t h1, int32_t h2)
	{
		plotLine(linedef.v1.x, linedef.v1.y,
			linedef.v2.x, linedef.v2.y,
			0xff, 0xff, 0xff);
	}
};
