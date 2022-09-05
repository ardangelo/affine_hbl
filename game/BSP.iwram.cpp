#include "system/System.hpp"

#include "BSP.hpp"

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
	auto const cross_product_z = coord_fp{t_x * t_y} - coord_fp{d_x * d_y};

	return cross_product_z > 0;
}

static ssize_t
sort_sectors_from_cursor(coord_fp x, coord_fp y,
	ArrayPtr<bsp::Node const> const& nodes, ssize_t node_idx,
	bsp::Sector const** result, ssize_t result_cursor)
{
	if (node_idx < 0) {
		return result_cursor;
	}

	auto const& node = nodes[node_idx];
	auto const on_front_side = on_right_side(x, y,
		node.v1.x, node.v1.y, node.v2.x, node.v2.y);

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

	return result_cursor;
}

void
bsp::sort_sectors_from(bsp::Sector const** result,
	ArrayPtr<bsp::Node const> const& nodes,
	coord_fp x, coord_fp y)
{
	sort_sectors_from_cursor(x, y, nodes, 0, result, 0);
}
