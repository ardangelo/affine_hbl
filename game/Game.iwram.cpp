#include "Game.hpp"

#include "Occluder.hpp"
#include "Projector.hpp"
#include "Minimap.hpp"

#include "ExampleMap.hpp"

using Map = ExampleMap;

static constexpr auto vblankEnabledMask = vram::interrupt_mask
	{ .vblank = 1
};
static constexpr auto hblankEnabledMask = vram::interrupt_mask
	{ .hblank = 1
};
static constexpr auto interruptsEnabled = vram::interrupt_master
	{ .enabled = 1
};

namespace irq
{
namespace iwram
{

volatile uint32_t vblankCount = 0;
vram::affine::param affineParams[161];
vram::win_horz win0Horzs[161];

IWRAM_CODE
void isr()
{
	if (auto const vblankMask = Sys::irqsRaised & vblankEnabledMask) {
		vblankCount++;

		Sys::irqsRaised     = vblankMask;
		Sys::biosIrqsRaised = vblankMask;

	} else if (auto const hblankMask = Sys::irqsRaised & hblankEnabledMask) {
		Sys::bg2aff = affineParams[Sys::vcount];
		Sys::win0Horz = win0Horzs[Sys::vcount];

		Sys::irqsRaised     = hblankMask;
		Sys::biosIrqsRaised = hblankMask;
	}
}

IWRAM_CODE
void install()
{
	Sys::irqServiceRoutine = isr;
	Sys::irqsEnabled = vram::interrupt_mask
		{ .vblank = 1
		, .hblank = 1
	};
	Sys::irqsEnabledFlag = interruptsEnabled;
}

} // namespace iwram
} // namespace irq

Game *game = nullptr;
static auto minimap = Minimap<400, 400>{};

IWRAM_CODE
void Game::Render()
{
	auto& cam = m_world.m_camera;
	cam.theta += Angle{0.1};
	cam.x = coord_fp{0};
	cam.z = coord_fp{0};

	static bsp::Sector const* _sorted_sectors[Map::sectors.size()];
	static auto sortedSectors = ArrayPtr<bsp::Sector const*>{_sorted_sectors,
		Map::sectors.size()};

	static auto occArray = Occluder::make_Array<H>();
	static auto occluder = Occluder{occArray.data(), H};

	static auto last_x = std::numeric_limits<coord_fp>::min();
	static auto last_y = std::numeric_limits<coord_fp>::min();
	static auto last_theta = Angle{};

	auto const moved = (last_x != cam.x) || (last_y != cam.y);
	auto const rotated = (last_theta != cam.theta);
	if (moved) {
		bsp::sort_sectors_from(sortedSectors.begin(), Map::nodes, cam.x, cam.y);
		last_x = cam.x;
		last_y = cam.y;
	}
	if (rotated) {
		last_theta = cam.theta;
	}
	if (moved || rotated) {

		occluder.reset();
		minimap.renderReset(Map::sectors.size(), Map::nodes, Map::linedefs,
			cam.x, cam.y, cam.z, cam.theta);

		game = this;
		auto render = [](void* raw, int32_t h1, int32_t h2) {
			auto ds = (ProjectedLinedef*)raw;
			auto linedef = ds->linedef;

			auto v1 = linedef->v1;
			auto v2 = linedef->v2;

			auto cz = float{0};
			auto z1 = float(linedef->z1) - cz;
			auto z2 = float(linedef->z2) - cz;

			dbgprintf(stdout,
				"Render linedef (%.0f, %.0f) -> (%.0f, %.0f) from %d to %d\n\n",
				v1.x, v1.y, v2.x, v2.y, h1, h2);

			// Only supporting rendering single-sided linedefs for now
			assert(linedef->front && !linedef->back);
			auto sidedef = linedef->front;

			for (auto h = h1; h <= h2; h++) {

				auto dh = float(h - ds->h1);
				auto scale = ds->h_by_scale.at_dx(dh);
				auto invscale = ds->h_by_invscale.at_dx(dh);
				auto ty = ds->h_by_ty.at_dx(dh);
				auto dtx = ds->h_by_dtx.at_dx(dh);

				// Find screen column for z-span
				auto x1 = int32_t(ceil(W/2 + z1 * invscale));
				auto x2 = int32_t(floor(W/2 + z2 * invscale)) - 1;

				// Find adjusted texture x-coordinate
				auto tx1 = float(sidedef->tx1) + dtx;

				// Calculate affine parameters
				auto Pa = ((z2 - z1) - 1.0 - dtx) / float(x2 - x1);
				auto dxx = int32_t(tx1 - Pa * float(x1));
				auto dxy = int32_t(round(ty - h));

				// Clip x1, x2
				x1 = std::max(int32_t{0}, x1);
				x2 = std::min(W - 1, x2);

				game->m_affineParams[h].P[0] = int32_t(Pa * 256);
				game->m_affineParams[h].P[1] = 0;
				game->m_affineParams[h].P[2] = 0;
				game->m_affineParams[h].P[3] = 0;

				game->m_affineParams[h].dx[0] = dxx * 256;
				game->m_affineParams[h].dx[1] = dxy * 256;

				game->m_win0Horzs[h].left  = x1;
				game->m_win0Horzs[h].right = x2;
			}

			minimap.highlight(*ds->linedef, h1, h2);
		};

		// Draw sectors by order of distance to camera
		for (auto&& sector : sortedSectors) {

			// Attempt to render each linedef in sector
			for (auto&& linedefId : sector->linedefIds) {
				auto const& linedef = Map::linedefs[linedefId];

				// Don't render double-sided linedefs
				if (linedef.front && linedef.back) {
					continue;
				}

				// Calculate render information for this linedef
				auto drawseg = ProjectedLinedef{&linedef, D, cam.x,
					cam.y, cam.z, Angle{cam.theta}};

				// If it's visible, draw its rows based on occlusion information
				if (drawseg.visible) {
					occluder.insert(render, (void*)&drawseg, drawseg.h1,
						drawseg.h2);
				}

				// If all rows on screen have been filled, exit sector draw
				if (occluder.filled()) { break; }
			}

			// If all rows on screen have been filled, exit map draw
			if (occluder.filled()) { break; }
		}

		// Copy minimap to screen
		for (int rowPx = 0; rowPx < 400; rowPx++) {
			for (int colPx = 0; colPx < 400; colPx++) {
				auto const& pix = minimap.buf[rowPx][colPx];
				SDL::drawPx(Sys::screenWidth + colPx, rowPx, pix[2] / 8, pix[1] / 8, pix[0] / 8);
			}
		}

		// Wait for keypress before advancing frame
		static int track = 0;
		if (++track > 3) {
			getchar();
		}
	}

#if 0
	volatile int x = 100000;
	while (x--);
#endif
}
