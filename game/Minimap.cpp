#include <algorithm>

#include "Minimap.hpp"

static constexpr auto bytes_per_pixel = size_t{3};

void Minimap::plotPoint(coord_fp xfp, coord_fp yfp,
	int r, int g, int b)
{
	auto T = m_height / 2;
	auto R = m_width / 2;

	auto x = xfp.to_float();
	auto y = yfp.to_float();

	if ((abs(y) > T) || (abs(x) > R)) { return; }
	auto const row = std::clamp(int(y) + T, 0, m_height);
	auto const col = std::clamp(int(x) + R, 0, m_width);
	at(col, row)[2] = r;
	at(col, row)[1] = g;
	at(col, row)[0] = b;
}

void Minimap::plotLine(coord_fp v1_xfp, coord_fp v1_yfp,
	coord_fp v2_xfp, coord_fp v2_yfp,
	int r, int g, int b)
{
	auto v1_x = v1_xfp.to_float();
	auto v1_y = v1_yfp.to_float();
	auto v2_x = v2_xfp.to_float();
	auto v2_y = v2_yfp.to_float();

	auto const dx = v2_x - v1_x;
	auto const dy = v2_y - v1_y;
	if (dx == 0) {
		if (dy > 0) {
			for (int i = 0; i < dy; i++) {
				plotPoint(v1_x, v1_y + i, r, g, b);
			}
		} else {
			for (int i = dy; i < 0; i++) {
				plotPoint(v1_x, v1_y + i, r, g, b);
			}
		}
	} else {
		auto const m = float(dy) / dx;
		if (dx > 0) {
			for (int i = 0; i < dx; i++) {
				plotPoint(v1_x + i, v1_y + m * i, r, g, b);
			}
		} else {
			for (int i = dx; i < 0; i++) {
				plotPoint(v1_x + i, v1_y + m * i, r, g, b);
			}
		}
	}
}

static auto rgb15(vram::rgb15 const rgb)
{
	return std::make_tuple
		( (rgb >> 10) & 0x1f
		, (rgb >>  5) & 0x1f
		, (rgb >>  0) & 0x1f
	);
}

Minimap::Minimap(int width, int height)
	: m_width{width + 1}
	, m_height{height + 1}
	, m_buf{std::make_unique<unsigned char[]>(m_width * m_height * bytes_per_pixel)}
{}

unsigned char* Minimap::at(int x, int y)
{
	return m_buf.get()
		+ (y * m_width * bytes_per_pixel)
		+ (x * bytes_per_pixel);
}

// Draw sectors, linedefs, and camera screen & field of view
void Minimap::renderReset(ArrayPtr<bsp::Sector const> const& sectors,
	ArrayPtr<bsp::Node const> const& nodes,
	ArrayPtr<bsp::Linedef const> const& linedefs,
	Fp<0> D, coord_fp cx, coord_fp cy, coord_fp cz, Angle theta)
{
	auto T = m_height / 2;
	auto R = m_width / 2;

	// Sector sort storage
	bsp::Sector const* _sorted_sectors[sectors.size()];
	auto sortedSectors = ArrayPtr<bsp::Sector const*>{_sorted_sectors,
		sectors.size()};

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
			plotPoint(x, y, r * bright, g * bright, b * bright);
		}
	}

	// Plot camera's origin
	plotPoint(cx, cy, 0xff, 0xff, 0xff);

	// Draw one-sided linedefs in yellow, two-sided in red
	for (auto&& sector : sectors) {

		for (auto&& linedefId : sector.linedefIds) {
			auto const& ld = linedefs[linedefId];

			auto const [r, g, b] = (ld.back != nullptr)
				? std::make_tuple(0x7f, 0x00, 0x00)
				: std::make_tuple(0x7f, 0x7f, 0x00);
			plotLine(ld.v1.x, ld.v1.y, ld.v2.x, ld.v2.y, r, g, b);
		}
	}

	// Draw x, y axes of screen plane
	auto const so_y = cy + sin(theta.to_float()) * D.to_float();
	auto const so_x = cx + cos(theta.to_float()) * D.to_float();
	auto const sx_y = so_y + sin((theta + pi2).to_float()) * 80;
	auto const sx_x = so_x + cos((theta + pi2).to_float()) * 80;
	plotLine(cx, cy, so_x, so_y, 0x7f, 0x7f, 0x7f);
	plotLine(so_x, so_y, sx_x, sx_y, 0x7f, 0x7f, 0x7f);
	plotLine(cx, cy, sx_x, sx_y, 0x3f, 0x3f, 0x3f);

	// Draw bottom of field of view
	auto const ray1 = theta + Angle::from_float(atan2(-80.0, D.to_float()));
	auto const cast1_y = cy + sin(ray1.to_float()) * 1000;
	auto const cast1_x = cx + cos(ray1.to_float()) * 1000;
	plotLine(cx, cy, cast1_x, cast1_y, 0x00, 0x7f, 0x00);

	// Draw top of field of view
	auto const ray2 = theta + Angle::from_float(atan2(80.0, D.to_float()));
	auto const cast2_y = cy + sin(ray2.to_float()) * 1000;
	auto const cast2_x = cx + cos(ray2.to_float()) * 1000;
	plotLine(cx, cy, cast2_x, cast2_y, 0x00, 0x7f, 0x00);
}

// Highlight this linedef on minimap in white
void Minimap::highlight(bsp::Linedef const& linedef)
{
	plotLine(linedef.v1.x, linedef.v1.y,
		linedef.v2.x, linedef.v2.y,
		0xff, 0xff, 0xff);
}
