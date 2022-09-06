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
std::array<vram::affine::P, Sys::screenHeight + 1> affineP;
std::array<vram::affine::dx, Sys::screenHeight + 1> affinedx;
std::array<vram::win_horz, Sys::screenHeight + 1> win0Horzs;

IWRAM_CODE
void isr()
{
	auto irqsHandled = Sys::irqsRaised & Sys::irqsEnabled;
	Sys::biosIrqsRaised |= irqsHandled;

	if (irqsHandled.vblank) {
		vblankCount++;
	}

	if (irqsHandled.hblank) {
		auto vcount = Sys::vcount.Get();
		if (vcount < Sys::screenHeight) {
			Sys::bg2Pa = affineP[vcount][0];
			Sys::bg2Pb = affineP[vcount][1];
			Sys::bg2Pc = affineP[vcount][2];
			Sys::bg2Pd = affineP[vcount][4];
			Sys::bg2dxx = affinedx[vcount][0];
			Sys::bg2dxy = affinedx[vcount][1];
			Sys::win0Horz = win0Horzs[vcount];
		}
	}

	Sys::irqsRaised = irqsHandled;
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

#ifdef __sdl
static auto minimap = Minimap{400, 400};
#endif

IWRAM_CODE
void Game::Render()
{
#if 0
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
#ifdef __sdl
		minimap.renderReset(Map::sectors, Map::nodes, Map::linedefs,
			cam.x, cam.y, cam.z, cam.theta);
#endif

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
			dbgassert(linedef->front && !linedef->back);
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

				game->m_affineP[h][0] = int32_t(Pa * 256);
				game->m_affineP[h][1] = 0;
				game->m_affineP[h][2] = 0;
				game->m_affineP[h][3] = 0;

				game->m_affinedx[h][0] = dxx * 256;
				game->m_affinedx[h][1] = dxy * 256;

				game->m_win0Horzs[h].left  = x1;
				game->m_win0Horzs[h].right = x2;
			}

#ifdef __sdl
			minimap.highlight(*ds->linedef, h1, h2);
#endif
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

#ifdef __sdl
		// Copy minimap to screen
		for (int x = 0; x < 400; x++) {
			for (int y = 0; y < 400; y++) {
				auto const& pix = minimap.at(x, y);
				SDL::drawPx(Sys::screenWidth + x, 400 - y,
					pix[2] / 8, pix[1] / 8, pix[0] / 8);
			}
		}

		// Wait for keypress before advancing frame
		static int track = 0;
		if (++track > 3) {
			getchar();
		}
#endif
	}

#else
	for (int32_t h = 0; h < 160; h++) {
		auto scale = uint16_t(128 + (h << 7) / 160);
		m_affineP[h][0] = scale;
		m_affineP[h][1] = 0;
		m_affineP[h][2] = 0;
		m_affineP[h][3] = scale;

		m_affinedx[h][0] = 0;
		m_affinedx[h][1] = h << 8;

		m_win0Horzs[h].left  = 0;
		m_win0Horzs[h].right = h;
	}

#endif

#if 0
	volatile int x = 100000;
	while (x--);
#endif
}

IWRAM_CODE
void Game::FlipAffineBuffer() const
{
	Sys::VBlankIntrWait();

	irq::iwram::affineP = m_affineP;
	irq::iwram::affinedx = m_affinedx;
	irq::iwram::win0Horzs = m_win0Horzs;

	irq::iwram::affineP[Sys::screenHeight] = m_affineP[0];
	irq::iwram::affinedx[Sys::screenHeight] = m_affinedx[0];
	irq::iwram::win0Horzs[Sys::screenHeight] = m_win0Horzs[0];
}
