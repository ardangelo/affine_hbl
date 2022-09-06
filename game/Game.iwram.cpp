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

struct _interrupt_mask {
	uint16_t vblank : 1;
	uint16_t hblank : 1;
	uint16_t vcount : 1;
	uint16_t timer0 : 1;
	uint16_t timer1 : 1;
	uint16_t timer2 : 1;
	uint16_t timer3 : 1;
	uint16_t serialComm : 1;
	uint16_t dma0 : 1;
	uint16_t dma1 : 1;
	uint16_t dma2 : 1;
	uint16_t dma3 : 1;
	uint16_t keypad : 1;
	uint16_t gamePak : 1;
	uint16_t _ : 2;
} __attribute__((packed));

IWRAM_CODE
void isr()
{
	auto _irqsRaised = *reinterpret_cast<uint16_t volatile*>(0x04000202);
	auto irqsRaised = *(_interrupt_mask const*)&_irqsRaised;

	if (!(irqsRaised.vblank) && !(irqsRaised.vblank)) {

		*reinterpret_cast<uint16_t volatile*>(0x04000202) = _irqsRaised;
		*reinterpret_cast<uint16_t volatile*>(0x03fffff8) = _irqsRaised;

		return;
	}

	if (irqsRaised.vblank) {
		vblankCount++;

		Sys::irqsRaised = vblankEnabledMask;
		Sys::biosIrqsRaised |= vblankEnabledMask;
	}

	if (irqsRaised.hblank) {
		auto vcount = uint16_t{Sys::vcount};
#if 0
		Sys::bg2Pa = affineP[vcount][0];
		Sys::bg2Pb = affineP[vcount][1];
		Sys::bg2Pc = affineP[vcount][2];
		Sys::bg2Pd = affineP[vcount][3];
		Sys::bg2dxx = affinedx[vcount][0];
		Sys::bg2dxy = affinedx[vcount][1];
		Sys::win0Horz = win0Horzs[vcount];
#else
		if ((0 <= vcount) && (vcount < Sys::screenHeight)) {
			Sys::bg2Pa = 128;
			Sys::bg2Pb = 0;
			Sys::bg2Pc = 0;
			Sys::bg2Pd = 128;
			Sys::bg2dxx = vcount;
			Sys::bg2dxy = 0;

			Sys::win0Horz = { .right = Sys::screenWidth, .left = uint8_t(vcount) };
		}
#endif

		Sys::irqsRaised = hblankEnabledMask;
		Sys::biosIrqsRaised |= hblankEnabledMask;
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

#ifdef __sdl
static auto minimap = Minimap{400, 400};
#endif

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

#if 0
	volatile int x = 100000;
	while (x--);
#endif
}
