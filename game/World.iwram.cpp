#include "system/System.hpp"

#include "World.hpp"

#include "Occluder.hpp"

#ifdef __sdl
#include "Minimap.hpp"
#endif

#include "ExampleMap.hpp"

using Map = ExampleMap;

// struct Camera

void World::Camera::Tick(Cmd const& cmd)
{
	x += cmd.dcx;
	y += cmd.dcy;
	z += cmd.dcz;
	theta += cmd.dtheta;
}

// struct World

bool World::Respond(event::KeyState const& keyState)
{
	if (keyState.right) {
		m_incompleteCmd.dcx += coord_fp{1.0};
	}
	if (keyState.left) {
		m_incompleteCmd.dcx -= coord_fp{1.0};
	}
	if (keyState.up) {
		m_incompleteCmd.dtheta += Angle{0.01};
	}
	if (keyState.down) {
		m_incompleteCmd.dtheta -= Angle{0.01};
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

#ifdef __sdl
static auto minimap = Minimap{400, 400};
#endif

IWRAM_CODE
void World::Render(RenderBuffer& renderParams)
{
	static bsp::Sector const* _sorted_sectors[Map::sectors.size()];
	static auto sortedSectors = ArrayPtr<bsp::Sector const*>{_sorted_sectors,
		Map::sectors.size()};

	static auto occArray = Occluder::make_Array<H>();
	static auto occluder = Occluder{occArray.data(), H};

	static auto last_x = std::numeric_limits<coord_fp>::min();
	static auto last_y = std::numeric_limits<coord_fp>::min();
	static auto last_theta = Angle{};

	auto const moved = (last_x != m_camera.x) || (last_y != m_camera.y);
	auto const rotated = (last_theta != m_camera.theta);
	if (moved) {
		bsp::sort_sectors_from(sortedSectors.begin(), Map::nodes,
			m_camera.x, m_camera.y);
		last_x = m_camera.x;
		last_y = m_camera.y;
	}
	if (rotated) {
		last_theta = m_camera.theta;
	}
	if (moved || rotated) {

		occluder.reset();
#ifdef __sdl
		minimap.renderReset(Map::sectors, Map::nodes, Map::linedefs,
			m_camera.x, m_camera.y, m_camera.z, m_camera.theta);
#endif

		auto render = [](void* raw, int32_t h1, int32_t h2) {
			auto bufferDrawsegPairPtr
				= (std::pair<RenderBuffer*, ProjectedLinedef*>*)raw;
			auto& renderParams = *bufferDrawsegPairPtr->first;
			auto ds = bufferDrawsegPairPtr->second;

			auto linedef = ds->linedef;

			auto v1 = linedef->v1;
			auto v2 = linedef->v2;

			auto cz = float{0};
			auto z1 = float(linedef->z1) - cz;
			auto z2 = float(linedef->z2) - cz;

			// Only supporting rendering single-sided linedefs for now
			dbgassert(linedef->front && !linedef->back);
			auto sidedef = linedef->front;

			// Calculate texture x-span (inclusive)
			auto tx1 = sidedef->tx1;
			auto tx2 = floor(sidedef->tx1 + (z2 - z1) - 1);

			dbgprintf(stdout,
				"Render linedef (%.0f, %.0f) -> (%.0f, %.0f) from %d to %d\n\n",
				v1.x, v1.y, v2.x, v2.y, h1, h2);

			for (auto h = h1; h <= h2; h++) {

				auto dh = float(h - ds->h1);
				auto invscale = ds->h_by_invscale.at_dx(dh);

				// Find screen column for z-span
				auto x1 = int32_t(ceil(W/2 + z1 * invscale));
				auto x2 = int32_t(floor(W/2 + z2 * invscale)) - 1;

				// Find dxx and Pa such that
				// tx1 = dxx + Pa * x1
				// tx2 = dxx + Pa * x2
				auto Pa = (tx2 - tx1) / (x2 - x1);
				auto dxx = (tx1 * x2 - tx2 * x1) / (x2 - x1);

				// Adjust dxx so that rounding down in final affine calculation
				// is equivalent to rounding here
				dxx += 0.5;

				// Calculate texture y-coordinate
				// Right triange with base normal_length and height skew_ty
				// Hyp. is ray through h intersecting texture at ty
				auto skew = ds->normal_angle - h_to_angle(D, h);
				auto skew_ty = skew.tan() * ds->normal_length;
				auto ty = round(ds->ty_normal + skew_ty);

				// Texture y-offset is equal to ty
				auto dxy = ty;

				// Clip x1, x2 to screen edges
				x1 = std::max(int32_t{0}, x1);
				x2 = std::min(int32_t{W - 1}, x2);

				renderParams[h].Pa = int16_t(Pa * 256);
				renderParams[h].dx[0] = int32_t(dxx * 256);
				renderParams[h].dx[1] = int32_t(dxy * 256);

				renderParams[h].win0Horz =
					{ .right = uint16_t(x2)
					, .left  = uint16_t(x1)};
				renderParams[h].blendFade = 17 - uint16_t(invscale * 17);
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
				auto drawseg = ProjectedLinedef{&linedef, D, m_camera.x,
					m_camera.y, m_camera.z, m_camera.theta};

				// If it's visible, draw its rows based on occlusion information
				if (drawseg.visible) {
					auto paramsDrawsegPair = std::make_pair(
						&renderParams, &drawseg);
					occluder.insert(render, (void*)&paramsDrawsegPair, drawseg.h1,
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
#endif
	}

#if 0
	volatile int x = 10000000;
	while (x--);
#endif
}
