#include <algorithm>

#include "system/System.hpp"

#include "World.hpp"

// struct Camera

void World::Camera::Tick(Cmd const& cmd)
{
	x += cmd.dcx;
	y += cmd.dcy;
	z += cmd.dcz;
}

// struct World

bool World::Respond(event::InputEvent const& event)
{
	if (event.action == event::InputAction::KeyDown) {
		*(uint16_t*)&m_inputState.pressedKeys |= event.data;
	} else if (event.action == event::InputAction::KeyUp) {
		*(uint16_t*)&m_inputState.pressedKeys &= ~(event.data);
	}

	return true;
}

void World::Tick()
{
	auto cmd = World::Cmd{};

	if (m_inputState.pressedKeys.right) {
		cmd.dcz += coord_fp{1};
	}
	if (m_inputState.pressedKeys.left) {
		cmd.dcz -= coord_fp{1};
	}
	if (m_inputState.pressedKeys.up) {
		cmd.dcx += coord_fp{1};
	}
	if (m_inputState.pressedKeys.down) {
		cmd.dcx -= coord_fp{1};
	}

	m_camera.Tick(cmd);
}

class Occluder
{
public: // types
	struct IndexRange { uint8_t idx, next; };

private: // types
	struct EmptyRange { uint8_t end, next; };

private: // members
	int32_t m_N;
	EmptyRange* m_empty_ranges;
	IndexRange* m_index_ranges;
	uint8_t m_first_empty_range;

public: // interface

	template <uint8_t N>
	static constexpr auto make_Storage()
	{
		return std::array<uint32_t, N / 4 + 1>{};
	}

	template <uint8_t N>
	static constexpr auto make_IndexRanges()
	{
		return std::array<IndexRange, N>{};
	}

	Occluder(int32_t N, void* storage, IndexRange* index_ranges);

	bool filled() const;
	bool insert(uint8_t index, int32_t L, int32_t R);
	void reset();
};

static constexpr auto NegOne = uint8_t{0xfe};
static constexpr auto Inf = uint8_t{0xff};

Occluder::Occluder(int32_t N, void* storage, Occluder::IndexRange* index_ranges)
	: m_N{N}
	, m_empty_ranges{(EmptyRange*)storage}
	, m_index_ranges{index_ranges}
	, m_first_empty_range{}
{
	reset();
}

void Occluder::reset()
{
	m_empty_ranges[m_N / 2] = {Inf, NegOne};
	m_index_ranges[0] = {Inf, 0};
	m_first_empty_range = m_N;
}

bool Occluder::filled() const
{
	return (m_first_empty_range == 0) && (m_empty_ranges[0].end == Inf);
}

bool Occluder::insert(uint8_t index, int32_t L, int32_t R)
{
	// Subsume ranges until first range with start after R
	auto subsume = [this](uint8_t index, int32_t L, int32_t R) {
		auto cursor = L;

		auto inserted = false;

		// Find first range that starts after R
		// Store gaps between ranges
		while (!((R + 1) < m_empty_ranges[cursor / 2].next)) {
			m_index_ranges[m_empty_ranges[cursor / 2].end + 1] = IndexRange
				{ .idx = index
				, .next = m_empty_ranges[cursor / 2].next
			};
			cursor = m_empty_ranges[cursor / 2].next;

			inserted = true;
		}

		// Ends past last range, right-extend last range
		if (m_empty_ranges[cursor / 2].end < R) {
			m_index_ranges[m_empty_ranges[cursor / 2].end + 1] = IndexRange
				{ .idx = index
				, .next = uint8_t(R + 1)
			};

			inserted = true;
		}

		// Update end and next of range
#if 0
		m_empty_ranges[first / 2].end = std::max(R, m_empty_ranges[cursor / 2].end);
		m_empty_ranges[first / 2].next = m_empty_ranges[cursor / 2].next;
#else
		// Saves an indirect load
		static_assert(sizeof(uint16_t) == sizeof(m_empty_ranges[0]));
		((uint16_t*)m_empty_ranges)[L / 2]
			= ((uint16_t const*)m_empty_ranges)[cursor / 2];
		if (m_empty_ranges[L / 2].end < R) {
			m_empty_ranges[L / 2].end = R;
		}
#endif

		return inserted;
	};

	// Find first range overlapping with LR
	// Or first gap containing LR
	auto prev_next = &m_first_empty_range;
	auto cursor = m_first_empty_range;
	while (!((L - 1) <= m_empty_ranges[cursor / 2].end)) {
		prev_next = &m_empty_ranges[cursor / 2].next;
		cursor = m_empty_ranges[cursor / 2].next;
	}

	// LR disjoint in gap before cursor
	if ((R + 1) < cursor) {

		// Store new range and update previous cell
		m_index_ranges[L] = IndexRange
			{ .idx = index
			, .next = uint8_t(R + 1)
		};
		m_empty_ranges[L / 2] = {(uint8_t)R, cursor};
		*prev_next = L;

		return true;

	// L left-extends cursor
	} else if (L < cursor) {

		// Store new range and update previous cell
		m_index_ranges[L] = IndexRange
			{ .idx = index
			, .next = cursor
		};
#if 0
		m_empty_ranges[L / 2].end = m_empty_ranges[cursor / 2].end;
		m_empty_ranges[L / 2].next = m_empty_ranges[cursor / 2].next;
#else
		// Saves a bl memcpy
		static_assert(sizeof(uint16_t) == sizeof(m_empty_ranges[0]));
		((uint16_t*)m_empty_ranges)[L / 2]
			= ((uint16_t const*)m_empty_ranges)[cursor / 2];
#endif
		*prev_next = L;

		// Subsume ranges until first range with start after R
		subsume(index, L, R);

		return true;

	// L begins at or inside cursor
	} else {

		// Completely occluded
		if (R <= m_empty_ranges[cursor / 2].end) {
			return false;

		// Subsume ranges until first range with start after R
		} else {
			return subsume(index, cursor, R);
		}
	}
}

struct Room
{
	Fp<0> x, y, z;
	Fp<0> dx, dy, dz;
	Fp<0> ntx, stx, etx, wtx, btx, ttx;
	Fp<0> nty, sty, ety, wty, bty, tty;
	Room const* next;
	Room const* prev;
};

static constexpr auto room = Room
	{ .x = 0, .y = 0, .z = -120
	, .dx = 300, .dy = 160, .dz = 240
	, .ntx = 0, .stx = 0, .etx = 0, .wtx = 0, .btx = 0, .ttx = 0
	, .nty = 0, .sty = 0, .ety = 0, .wty = 0, .bty = 0, .tty = 0
	, .next = nullptr, .prev = nullptr
};

IWRAM_CODE
bool World::Render(std::array<RenderParams, Sys::screenHeight>& renderParams)
{
	// Occluder storage
	static auto occluderStorage = Occluder::make_Storage<Sys::screenHeight>();
	static auto drawsegIndexRanges
		= Occluder::make_IndexRanges<Sys::screenHeight>();
	static auto occluder = Occluder{Sys::screenHeight, occluderStorage.begin(),
		drawsegIndexRanges.begin()};

	// Tracking last camera state
	static auto lastCamera = World::Camera{};

	auto const moved_xy = (lastCamera.x != m_camera.x) 
		|| (lastCamera.y != m_camera.y);
	auto const moved_z = (lastCamera.z != m_camera.z);

	// If camera did not change, no re-rendering is required
	if (!moved_xy && !moved_z) {
		return false;
	}

	// Only X/Y-position change can result in new sector ordering
	auto sector = (Room const*)nullptr;
	if (moved_xy) {
		// Find new sector
		sector = &room;
	}

	// Occlude, project, and y-scale linedefs
	// Only x-scaling sidedefs is needed if only z-position changed
	if (sector && moved_xy) {

		// Render north
		auto vx = sector->x.shift_to<8>() - m_camera.x + sector->dx.shift_to<8>();
		auto vy2 = sector->y.shift_to<8>() - m_camera.y;
		auto vy1 = vy2 + sector->dy.shift_to<8>();
		auto vz1 = sector->z.shift_to<8>() - m_camera.z;
		auto vz2 = vz1 + sector->dz.shift_to<8>();

		dbgprintf("vx %d vy1 %d vy2 %d\n",
			vx.as<int32_t>(), vy1.as<int32_t>(), vy2.as<int32_t>());

		auto al1 = cordic_atan2(vx.shift_to<16>(), vy1.shift_to<16>());
		auto al2 = cordic_atan2(vx.shift_to<16>(), vy2.shift_to<16>());

		al1 = m_camera.clipFov(al1);
		al2 = m_camera.clipFov(al2);

		auto tan_al1 = tan_approx_npi4_pi4(al1);
		auto tan_al2 = tan_approx_npi4_pi4(al2);

		auto sy1 = (tan_al1 * m_camera.D).shift_to<8>();
		auto sy2 = (tan_al2 * m_camera.D).shift_to<8>();

		auto h1 = (Fp<8>{80} - sy1).floor().as<int32_t>();
		auto h2 = (Fp<8>{80} - sy2).floor().as<int32_t>();

		auto ry1 = (tan_al1 * vx).shift_to<8>();
		auto ry2 = (tan_al2 * vx).shift_to<8>();

		auto tyn = sector->nty.shift_to<8>() + vy1;
		// Subtract ray from normal so that ty = 0 maps to top of texture
		auto ty1 = (tyn - ry1).floor();
		auto ty2 = (tyn - ry2).floor();

		auto dty = (ty2 - ty1).shift_to<8>().as<int32_t>();
		auto dh = Fp<0>{h2 - h1}.as<int32_t>();
		auto dty_dh = Fp<8>::from_int32_t(sdiv(dty, dh));

		dbgprintf("al1 0x%x al2 0x%x tan1 %d tan2 %d sy1 %d sy2 %d h1 %d h2 %d tyn %d ty1 %d ty2 %d dty_dh %d\n",
			al1.as_uint16_t(), al2.as_uint16_t(),
			tan_al1.as<int32_t>(), tan_al2.as<int32_t>(),
			sy1.as<int32_t>(), sy2.as<int32_t>(),
			h1, h2,
			tyn.as<int32_t>(), ty1.as<int32_t>(), ty2.as<int32_t>(), dty_dh.as<int32_t>());

		auto lam = vx.shift_to<8>() / m_camera.D.shift_to<0>();
		auto inv_lam = Fp<16>{1} / lam;

		auto sx1 = (inv_lam * vz1).shift_to<8>();
		auto sx2 = (inv_lam * vz2).shift_to<8>();

		auto to_column = [](Fp<8> const& sx) {
			auto column = (Fp<8>{120} + sx).floor().as<int32_t>();
			column = std::clamp(column, int32_t{0}, int32_t{240});
			return column;
		};

		auto c1 = to_column(sx1);
		auto c2 = to_column(sx2);

		auto dxx = sector->ntx.shift_to<8>() - lam * (sx1.shift_to<0>() + Fp<0>{120});

		auto texright = (lam.as<int16_t>() * (uint16_t)(c2 - 1) + dxx.as<int32_t>()) >> 8;
		dbgprintf("lam %d sx1 %d sx2 %d c1 %d c2 %d texright %d\n",
			lam.as<int32_t>(), sx1.shift_to<0>().as<int32_t>(), sx2.shift_to<0>().as<int32_t>(),
			c1, c2, texright);

		if (texright >= 240) {
			dbgprintf("texright off edge of texture at cam x %d\n",
				m_camera.x.x);
		}

		for (auto h = h1; h <= h2; h++) {

			auto ty = (Fp<0>{h - h1} * dty_dh + ty1.shift_to<8>()).shift_to<8>();

			renderParams[h] = RenderParams
				{ .win0Horz = { .right = (uint16_t)c2, .left = (uint16_t)c1 }
				, .Pa = lam.as<int16_t>()
				, .dx = {dxx.as<int32_t>(), ty.as<int32_t>()}
				, .blendFade = 0
			};
		}

#if 0
		occluder.reset();
		if (occluder.insert(0, 0, 160)) {
			for (uint32_t h = 0; h < 160; h++) {
				renderParams[h] = RenderParams
					{ .win0Horz = { .right = 60, .left = 0 }
					, .Pa = 1 << 8
					, .dx = {0, (uint16_t)h << 8}
					, .blendFade = 5
				};
			}
		}
#endif
	}

	// Update last camera state
	lastCamera = m_camera;

	return true;
}
