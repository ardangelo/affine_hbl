#include "Game.hpp"

#include "Occluder.hpp"
#include "Projector.hpp"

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
	if (auto const vblankMask = sys::irqsRaised & vblankEnabledMask) {
		vblankCount++;

		sys::irqsRaised     = vblankMask;
		sys::biosIrqsRaised = vblankMask;

	} else if (auto const hblankMask = sys::irqsRaised & hblankEnabledMask) {
		sys::bg2aff = affineParams[sys::vcount];
		sys::win0Horz = win0Horzs[sys::vcount];

		sys::irqsRaised     = hblankMask;
		sys::biosIrqsRaised = hblankMask;
	}
}

IWRAM_CODE
void install()
{
	sys::irqServiceRoutine = isr;
	sys::irqsEnabled = vram::interrupt_mask
		{ .vblank = 1
		, .hblank = 1
	};
	sys::irqsEnabledFlag = interruptsEnabled;
}

} // namespace iwram
} // namespace irq

Game *game = nullptr;
static auto minimap = Minimap<bsp::ExampleMap, 400, 400, 3>{};

IWRAM_CODE
void Game::Render()
{
	auto& cam = m_world.m_camera;
	cam.theta += angle_fp{0.1};
	cam.x = coord_fp{0};
	cam.z = coord_fp{0};

	using Map = bsp::ExampleMap;
	static auto sortedSectors = bsp::sort_sectors_from<Map>(cam.x, cam.y);
	static auto occArray = Occluder::make_Array<H>();
	static auto occluder = Occluder{occArray.data(), H};

	static auto last_x = std::numeric_limits<coord_fp>::min();
	static auto last_y = std::numeric_limits<coord_fp>::min();
	static auto last_theta = std::numeric_limits<angle_fp>::min();

	auto const moved = (last_x != cam.x) || (last_y != cam.y);
	auto const rotated = (last_theta != cam.theta);
	if (moved) {
		sortedSectors = bsp::sort_sectors_from<Map>(cam.x, cam.y);
		last_x = cam.x;
		last_y = cam.y;
	}
	if (rotated) {
		last_theta = cam.theta;
	}
	if (true || moved || rotated) {

		occluder.reset();
		minimap.renderReset(cam.x, cam.y, cam.z, cam.theta);

		game = this;
		auto render = [](void* raw, int32_t h1, int32_t h2) {
			auto ds = (Drawseg*)raw;
			auto linedef = ds->linedef;

			auto v1 = linedef->v1;
			auto v2 = linedef->v2;

			auto cz = float{0};
			auto z1 = float(linedef->z1) - cz;
			auto z2 = float(linedef->z2) - cz;

			fprintf(stderr, "render (%.0f, %.0f) -> (%.0f, %.0f) from %d to %d\n",
				v1.x, v1.y, v2.x, v2.y, h1, h2);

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
				auto tx1 = float(linedef->tx1) + dtx;

				// Calculate affine parameters
				auto Pa = ((z2 - z1) - 1.0 - dtx) / float(x2 - x1);
				auto dxx = int32_t(tx1 - Pa * float(x1));
				auto dxy = int32_t(round(ty - h));

				// Clip x1, x2
				x1 = std::max(int32_t{0}, x1);
				x2 = std::min(W - 1, x2);

				auto tx1_calc = int32_t(dxx + Pa * x1);
				auto tx2_calc = int32_t(dxx + Pa * x2);

				game->m_affineParams[h].P[0] = int32_t(Pa * 256);
				game->m_affineParams[h].P[1] = 0;
				game->m_affineParams[h].P[2] = 0;
				game->m_affineParams[h].P[3] = 0;

				game->m_affineParams[h].dx[0] = dxx * 256;
				game->m_affineParams[h].dx[1] = dxy * 256;

				game->m_win0Horzs[h].left  = 0;
				game->m_win0Horzs[h].right = 240;
#if 0
				fprintf(stderr, "h %3d: ty %3d scale %.06f. x1 %3d x2 %3d, dxx %3d, "
		"tx1 %3d tx2 %3d dtx %.03f\n",
					h, (int)ty, scale, x1, x2, dxx, tx1_calc, tx2_calc, dtx);
#endif
			}

			minimap.render(*ds, h1, h2);
		};

		for (auto&& sector : sortedSectors) {
			for (auto&& segId : sector->segIds) {
				if (segId < 0) { fprintf(stderr, "sector segments ended\n"); }
				if (occluder.filled()) { fprintf(stderr, "occluder filled\n"); }
				if ((segId < 0) || occluder.filled()) { break; }
				auto linedef = &bsp::ExampleMap::linedefs[segId];
				if (linedef->front && linedef->back) {
					continue;
				}
				auto drawseg = Drawseg{linedef, D, cam.x,
					cam.y, cam.z, Angle{cam.theta}};
				if (drawseg.visible) {
					occluder.insert(render, (void*)&drawseg, drawseg.h1,
						drawseg.h2);
				}
			}
			if (occluder.filled()) { break; }
		}

		for (int rowPx = 0; rowPx < 400; rowPx++) {
			for (int colPx = 0; colPx < 400; colPx++) {
				auto const& pix = minimap.buf[rowPx][colPx];
				SDL::drawPx(sys::screenWidth + colPx, rowPx, pix[2] / 8, pix[1] / 8, pix[0] / 8);
			}
		}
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
