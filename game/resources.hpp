#pragma once

#include <array>
#include <tuple>

#include "vram.hpp"

namespace res {

static constexpr auto tiles = std::array<vram::char_entry, 5> {
{
	{ 0x01010101, 0x01010101
	, 0x01010101, 0x00010101
	, 0x01010101, 0x00010101
	, 0x01010101, 0x00010101
	, 0x01010101, 0x00010101
	, 0x01010101, 0x00010101
	, 0x01010101, 0x00010101
	, 0x00000001, 0x00000000
	}
,
	{ 0x02020202, 0x02020202
	, 0x02020202, 0x00020202
	, 0x02020202, 0x00020202
	, 0x02020202, 0x00020202
	, 0x02020202, 0x00020202
	, 0x02020202, 0x00020202
	, 0x02020202, 0x00020202
	, 0x00000002, 0x00000000
	}
,
	{ 0x03030303, 0x03030303
	, 0x03030303, 0x00030303
	, 0x03030303, 0x00030303
	, 0x03030303, 0x00030303
	, 0x03030303, 0x00030303
	, 0x03030303, 0x00030303
	, 0x03030303, 0x00030303
	, 0x00000003, 0x00000000
	}
,
	{ 0x04040404, 0x04040404
	, 0x00000004, 0x04000000
	, 0x00000004, 0x04000000
	, 0x00000004, 0x04000000
	, 0x00000004, 0x04000000
	, 0x00000004, 0x04000000
	, 0x00000004, 0x04000000
	, 0x04040404, 0x04040404
	}
,
	{ 0x00000000, 0x00000000
	, 0x00010100, 0x00010100
	, 0x00000001, 0x01000000
	, 0x00000100, 0x00010000
	, 0x00000000, 0x00000000
	, 0x00010100, 0x00010100
	, 0x00000001, 0x01000000
	, 0x00000100, 0x00010000
	}
} };

namespace
{

using RGB = std::tuple<uint8_t, uint8_t, uint8_t>;
static inline constexpr auto palette = std::array<RGB, 4>
	// Zeroth color mapped to transparent
	{ RGB{31,  0,  0} // Red
	, RGB{ 0, 31,  0} // Green
	, RGB{ 0,  0, 31} // Blue
	, RGB{31, 31, 31} // White
};

// Diminished palette for background lighting doesn't work via bank switching,
// affine backgrounds are enforced 8bpp colors.
// Palette data could be updated in Hblank, may have to be to get layered
// lighting. Windowing only works for one light level
static inline constexpr auto generate_diminished_palette()
{
	auto result = std::array<uint16_t, 256>{};

	for (size_t distance = 0; distance < 8; distance++) {
		auto palbank_idx = distance * 16;
		auto diminish = uint8_t(distance * 4);

		for (size_t color_idx = 0; color_idx < palette.size(); color_idx++) {
			auto [r, g, b] = palette[color_idx];

			result[palbank_idx + color_idx]
				= vram::make_rgb15(
					r - std::min(r, diminish),
					g - std::min(g, diminish),
					b - std::min(b, diminish));
		}
	}

	return result;
}

}

static constexpr auto diminished_palette = generate_diminished_palette();

}
