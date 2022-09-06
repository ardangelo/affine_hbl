#pragma once

#include <memory>

#include "math.hpp"

#include "BSP.hpp"

class Minimap
{
private: // members
	int m_width;
	int m_height;
	std::unique_ptr<unsigned char[]> m_buf;

public: // interface

	Minimap(int width, int height);

	// Pixels starting at this row an column
	unsigned char* at(int x, int y);

	// Draw sectors, linedefs, and camera screen & field of view
	void renderReset(ArrayPtr<bsp::Sector const> const& sectors,
		ArrayPtr<bsp::Node const> const& nodes,
		ArrayPtr<bsp::Linedef const> const& linedefs,
		coord_fp cx, coord_fp cy,
		coord_fp cz, Angle theta);

	// Highlight this linedef on minimap in white
	void highlight(bsp::Linedef const& linedef, int32_t h1, int32_t h2);

private: // helper functions
	void plotPoint(coord_fp x, coord_fp y,
		int r, int g, int b);

	void plotLine(coord_fp v1_x, coord_fp v1_y,
		coord_fp v2_x, coord_fp v2_y,
		int r, int g, int b);
};
