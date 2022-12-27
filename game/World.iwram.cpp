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

bool World::Respond(event::KeyState const& keyState)
{
	if (keyState.right) {
		m_incompleteCmd.dcz += coord_fp{1};
	}
	if (keyState.left) {
		m_incompleteCmd.dcz -= coord_fp{1};
	}
	if (keyState.up) {
		m_incompleteCmd.dcx += coord_fp{1};
	}
	if (keyState.down) {
		m_incompleteCmd.dcx -= coord_fp{1};
	}

	return true;
}

void World::Tick()
{
	auto cmd = Cmd{};
	std::swap(cmd, m_incompleteCmd);

	if (m_mode == Mode::InGame) {
		m_camera.Tick(cmd);
	}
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
	if (moved_xy) {
		// Find new sector
	}

	// Occlude, project, and y-scale linedefs
	// Only x-scaling sidedefs is needed if only z-position changed
	if (moved_xy) {

		occluder.reset();
		if (occluder.insert(0, 0, 160)) {
			for (uint32_t h = 0; h < 160; h++) {
				renderParams[h] = RenderParams
					{ .win0Horz = { .right = (uint16_t)h, .left = 0 }
					, .Pa = 1 << 8
					, .dx = {0, (uint16_t)h << 8}
					, .blendFade = 5
				};
			}
		}
	}

	// Update last camera state
	lastCamera = m_camera;

	return true;
}
