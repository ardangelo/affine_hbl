#include "Game.hpp"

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

namespace
{
	using fp0      = math::fixed_point< 0, uint32_t>;
	using scale_fp = math::fixed_point<12, uint32_t>;
	
	using trig_fp  = math::fixed_point< 8, uint32_t>;
	using P_fp     = math::fixed_point< 8, uint16_t>;
	using dx_fp    = math::fixed_point< 8, uint32_t>;
}

IWRAM_CODE
void Game::Render()
{
	auto& cam = m_world.m_camera;
	cam.theta += bsp::angle_fp{0.1};
	cam.a_y = bsp::coord_fp{30};
	cam.a_z = bsp::coord_fp{-20};

	using Map = bsp::ExampleMap;
	static auto sortedSectors = bsp::sort_sectors_from<Map>(cam.a_y, cam.a_z);
	static auto renderer = bsp::Renderer<sys::screenHeight>{};
	static auto last_a_y = std::numeric_limits<bsp::coord_fp>::min();
	static auto last_a_z = std::numeric_limits<bsp::coord_fp>::min();
	static auto last_theta = std::numeric_limits<bsp::angle_fp>::min();

	auto const moved = (last_a_y != cam.a_y) || (last_a_z != cam.a_z);
	auto const rotated = (last_theta != cam.theta);
	if (moved) {
		sortedSectors = bsp::sort_sectors_from<Map>(cam.a_y, cam.a_z);
		last_a_y = cam.a_y;
		last_a_z = cam.a_z;
	}
	if (rotated) {
		renderer = bsp::Renderer<sys::screenHeight>{};
		last_theta = cam.theta;
	}
	if (moved || rotated) {
		renderer.calculateDrawranges<Map>(cam.a_y, cam.a_z, cam.theta, sortedSectors
			);
	}

	for (auto&& drawrange : renderer) {
		auto const [h_1, h_2] = drawrange.range;
		auto const drawsegPtr = drawrange.drawseg;

		for (auto i = h_1; i <= h_2; i++) {
			auto const scale = drawsegPtr->dscale_dh * (i - h_1) + drawsegPtr->scale_1;
			auto const line_width = (int)(bsp::m7::D * scale);

			fprintf(stderr, "h %3d scale %.04f width %d\n", i, scale, line_width);

			m_affineParams[i].P[0] = 1 << 7;
			m_affineParams[i].P[1] = 0;
			m_affineParams[i].P[2] = 0;
			m_affineParams[i].P[3] = 1 << 7;

			m_affineParams[i].dx[0] = 0;
			m_affineParams[i].dx[1] = i << 7;

			m_win0Horzs[i].left  = 100 - (line_width / 2);
			m_win0Horzs[i].right = 100 + (line_width / 2) + 1;
		}
	}

	{ using DrawImpl = SDL;
		auto minimap = Minimap<Map, 400, 400, 3>{};
		minimap.render(cam.a_x, cam.a_y, cam.a_z, cam.theta, renderer);

		for (int rowPx = 0; rowPx < 400; rowPx++) {
			for (int colPx = 0; colPx < 400; colPx++) {
				auto const& pix = minimap.buf[rowPx][colPx];
				DrawImpl::drawPx(sys::screenWidth + colPx, rowPx, pix[2] / 8, pix[1] / 8, pix[0] / 8);
			}
		}
		getchar();
	}

#if 0
	volatile int x = 100000;
	while (x--);
#endif
}
