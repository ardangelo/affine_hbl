#pragma once

#include "BSP.hpp"

class ExampleMap
{

private: // storage

static constexpr bsp::Vertex _vertices[] = 
	{ {200,  0}, {  0, 200}, {-200, 0}, {0, -200} // surrounding box
	, {140, 40}, {140, -40}, { 180, 0} // isoceles triangle
	, {140, 60}, {140, -60} // split on straight triangle base
	, {190, 10} // split on lower triangle leg
};

static constexpr bsp::Linedef::id _sector_0_linedefs[] =
	{0, 1, 2, 3, 4, 5, 6};
static constexpr bsp::Linedef::id _sector_1_linedefs[] =
	{7, 8, 9, 10};
static constexpr bsp::Linedef::id _sector_2_linedefs[] =
	{11, 12};

static constexpr bsp::Sector _sectors[] = 
	{ {0x001F // Blue / left of triangle
		, {_sector_0_linedefs,
			sizeof(_sector_0_linedefs) / sizeof(_sector_0_linedefs[0])} }
	, {0x7C00 // Red / right below triangle
		, {_sector_1_linedefs,
			sizeof(_sector_1_linedefs) / sizeof(_sector_1_linedefs[0])} }
	, {0x03E0 // Green / right above triangle
		, {_sector_2_linedefs,
			sizeof(_sector_2_linedefs) / sizeof(_sector_2_linedefs[0])} }
};

static constexpr bsp::Sidedef _sidedefs[] =
	// Sidedefs for sector 0. idx 0
	{ {_sectors[0], 8, 0,0} // 2 1
	, {_sectors[0], 8, 0,0} // 1 7
	, {_sectors[0], 8, 0,0} // 7 4
	, {_sectors[0], 8, 0,0} // 4 5
	, {_sectors[0], 8, 0,0} // 5 8
	, {_sectors[0], 8, 0,0} // 8 3
	, {_sectors[0], 8, 0,0} // 3 2

	// Sidedefs for sector 0. idx 7
	, {_sectors[1], 8, 0,0} // 5 6
	, {_sectors[1], 8, 0,0} // 6 9
	, {_sectors[1], 8, 0,0} // 9 0
	, {_sectors[1], 8, 0,0} // 0 8
	, {_sectors[1], 8, 0,0} // 8 5

	// Sidedefs for sector 0. idx 12
	, {_sectors[2], 8, 0,0} // 4 7
	, {_sectors[2], 8, 0,0} // 7 9
	, {_sectors[2], 8, 0,0} // 9 6
	, {_sectors[2], 8, 0,0} // 6 4
};

static constexpr bsp::Linedef _linedefs[] =
	// Linedef idx 0
	{ {_vertices[2], _vertices[1], -100,100, &_sidedefs[0], nullptr}
	, {_vertices[1], _vertices[7], -100,100, &_sidedefs[1], nullptr}
	, {_vertices[7], _vertices[4], -100,100, &_sidedefs[2], &_sidedefs[12]}
	, {_vertices[4], _vertices[5], -100,100, &_sidedefs[3], nullptr}
	, {_vertices[5], _vertices[8], -100,100, &_sidedefs[4], &_sidedefs[11]}
	, {_vertices[8], _vertices[3], -100,100, &_sidedefs[5], nullptr}
	, {_vertices[3], _vertices[2], -100,100, &_sidedefs[6], nullptr}

	// Linedef idx 7
	, {_vertices[5], _vertices[6], -100,100, &_sidedefs[7], nullptr}
	, {_vertices[6], _vertices[9], -100,100, &_sidedefs[8], &_sidedefs[14]}
	, {_vertices[9], _vertices[0], -100,100, &_sidedefs[9], nullptr}
	, {_vertices[0], _vertices[8], -100,100, &_sidedefs[10], nullptr}
	// Sec 0 -> Sec 1 via _vertices 5 -> 8

	// Linedef idx 11
	// Sec 0 -> Sec 2 via _vertices 4 -> 7
	, {_vertices[7], _vertices[9], -100,100, &_sidedefs[13], nullptr}
	// Sec 1 -> Sec 2 via _vertices 6 -> 9
	, {_vertices[6], _vertices[4], -100,100, &_sidedefs[15], nullptr}
};

static constexpr bsp::Node _nodes[] =
	{ {_vertices[7], _vertices[8], &_sectors[0], nullptr, -1,  1}
	, {_vertices[6], _vertices[9], &_sectors[1], &_sectors[2], -1, -1}
};

public: // map elements

static constexpr auto vertices = ArrayPtr{_vertices,
	sizeof(_vertices) / sizeof(_vertices[0])};
static constexpr auto sectors = ArrayPtr{_sectors,
	sizeof(_sectors) / sizeof(_sectors[0])};
static constexpr auto sidedefs = ArrayPtr{_sidedefs,
	sizeof(_sidedefs) / sizeof(_sidedefs[0])};
static constexpr auto linedefs = ArrayPtr{_linedefs,
	sizeof(_linedefs) / sizeof(_linedefs[0])};
static constexpr auto nodes = ArrayPtr{_nodes,
	sizeof(_nodes) / sizeof(_nodes[0])};

};
