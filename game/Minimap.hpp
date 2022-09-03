#pragma once

#include <cmath>

#include <array>
#include <limits>
#include <tuple>
#include <algorithm>

#include "Projector.hpp"

#include "math.hpp"
#include "vram.hpp"

static constexpr auto D = float{120};

template <typename Map, int height, int width, size_t bytes_per_pixel>
struct Minimap
{
private: // types
	using co = coord_fp;
	using ag = angle_fp;

public: // members
	static constexpr auto R = int{width / 2};
	static constexpr auto T = int{height / 2};
	unsigned char buf[height + 1][width + 1][bytes_per_pixel];

private: // internal interface
	void plotPt(co x, co y, int r, int g, int b)
	{
		if ((abs(y) > T) || (abs(x) > R)) { return; }
		auto const row = std::clamp(int(y) + T, 0, height);
		auto const col = std::clamp(int(x) + R, 0, width);
		buf[height - row][col][2] = r;
		buf[height - row][col][1] = g;
		buf[height - row][col][0] = b;
	};

	void plotLine(co v1_x, co v1_y, co v2_x, co v2_y, int r, int g, int b)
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

	void plotPolar(co v_x, co v_y, co mag, ag angle, int r, int g, int b)
	{
		auto const d_y = (co)(::sin(angle) * mag);
		auto const d_x = (co)(::cos(angle) * mag);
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
	template <int RenderHeight>
	void render(coord_fp const cx, coord_fp const cy,
		coord_fp const cz, Angle const theta)
	{
		auto const& cam_sector = bsp::sector_for<Map>(cx, cy);

		for (int y = -T; y <= T; y++) {
			for (int x = -R; x <= R; x++) {
				auto const& sector = bsp::sector_for<Map>(x, y);
				auto const bright = (sector.color == cam_sector.color)
					? 4 : 1;
				auto const [r, g, b] = rgb15(sector.color);
				plotPt(x, y, r * bright, g * bright, b * bright);
			}
		}

		plotPt(cx, cy, 0xff, 0xff, 0xff);

		for (auto&& ld : Map::linedefs) {
			auto const [r, g, b] = (ld.back != nullptr)
				? std::make_tuple(0x7f, 0x00, 0x00)
				: std::make_tuple(0x7f, 0x7f, 0x00);
			plotLine(ld.v1.x, ld.v1.y, ld.v2.x, ld.v2.y, r, g, b);
		}
		for (auto&& v : Map::vertices) {
			plotPt(v.x, v.y, 0xff, 0, 0xff);
		}

		auto const so_y = cy + _sin(theta) * D;
		auto const so_x = cx + _cos(theta) * D;
		auto const sx_y = so_y + _sin(theta + pi2) * 80;
		auto const sx_x = so_x + _cos(theta + pi2) * 80;
		plotLine(cx, cy, so_x, so_y, 0x7f, 0x7f, 0x7f);
		plotLine(so_x, so_y, sx_x, sx_y, 0x7f, 0x7f, 0x7f);
		plotLine(cx, cy, sx_x, sx_y, 0x3f, 0x3f, 0x3f);

		auto const ray1 = theta + h_to_angle(D, 160);
		auto const cast1_y = cy + _sin(ray1) * 1000;
		auto const cast1_x = cx + _cos(ray1) * 1000;
		plotLine(cx, cy, cast1_x, cast1_y, 0x00, 0x7f, 0x00);

		auto const ray2 = theta + h_to_angle(D, 0);
		auto const cast2_y = cy + _sin(ray2) * 1000;
		auto const cast2_x = cx + _cos(ray2) * 1000;
		plotLine(cx, cy, cast2_x, cast2_y, 0x00, 0x7f, 0x00);
#if 0
		fprintf(stderr, "rendering drawranges:\n");
		for (auto&& drawrange : renderer) {
			assert(drawrange.drawseg != nullptr);
			fprintf(stderr, "(%d, %d)\n", drawrange.range.top, drawrange.range.bottom);

			auto const [h_1, h_2] = drawrange.range;
			auto const drawsegPtr = drawrange.drawseg;
			auto const linedefPtr = drawsegPtr->linedef;

			plotLine(linedefPtr->v1.y, linedefPtr->v1.x, linedefPtr->v2.y, linedefPtr->v2.x, 0xff, 0xff, 0xff);

			auto const [bg_r, bg_b, bg_g] = std::make_tuple(0x3f, 0x3f, 0x3f);

			for (auto i = h_1; i <= h_2; i++) {
				auto const scale = drawsegPtr->dscale_dh * (i - h_1) + drawsegPtr->scale_1;
				auto const line_width = (int)(bsp::m7::D * scale);

				auto const [r, g, b] = rgb15(linedefPtr->front->color);

				auto const x_1 = 100 - (line_width / 2);
				auto const x_2 = 100 + (line_width / 2) + 1;

				auto const row = 160 - (i + 1);
				plotLine(row, x_1, row, x_2,
					std::min(0xff, (int)(8 * r * scale)),
					std::min(0xff, (int)(8 * g * scale)),
					std::min(0xff, (int)(8 * b * scale)));

				plotLine(row, 0, row, x_1 - 1, bg_r, bg_b, bg_g);
				plotLine(row, x_2 + 1, row, 200, bg_r, bg_b, bg_g);
			}
		}
#endif
	}
};
