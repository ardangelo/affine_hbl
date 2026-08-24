#include "World.hpp"

#include <climits>

#include "game/generated/doorway_map.gen.hpp"
#include "math/division.hpp"
#include "system/System.hpp"

namespace {
IWRAM_DATA RasterRow rasterRows[160]{};
struct Planned { AffineLayerLine line{}; bool valid{}; };
void increment(uint16_t& value) { if (value != 0xffffu) ++value; }
bool checkedAdd(int64_t a, int64_t b, int32_t& result) {
    const int64_t value = a + b;
    if (value < INT32_MIN || value > INT32_MAX) return false;
    result = int32_t(value); return true;
}
bool planLayer(const bsp::MapData& map, const Camera& camera, const RasterHit& hit,
               Planned& output) {
    if (hit.left >= hit.right || hit.sidedef >= map.renderSurfaces.count) return false;
    const auto& surface = map.renderSurfaces[hit.sidedef];
    const int64_t paWide = int64_t(hit.lambda.raw()) * surface.texelsPerUnitQ8;
    const int32_t pa = fixed::clampI64(fixed::roundShiftAway(paWide, 16));
    if (pa < INT16_MIN || pa > INT16_MAX) return false;

    const int32_t lambda120Q8 = fixed::clampI64(fixed::roundShiftAway(int64_t(hit.lambda.raw()) * 120, 8));
    int32_t relative;
    if (!checkedAdd(int64_t(camera.x.raw()) - surface.xLeftQ8, -lambda120Q8, relative)) return false;
    const int64_t xScaled = fixed::roundShiftAway(int64_t(relative) * surface.texelsPerUnitQ8, 8);
    int32_t x;
    if (!checkedAdd(int64_t(surface.materialU0) << 8, xScaled, x)) return false;
    int32_t y;
    if (!checkedAdd(int64_t(surface.materialV0) << 8, hit.localV.raw(), y)) return false;
    if (hit.localV.raw() < 0 ||
        hit.localV.raw() >= (int32_t(surface.materialV1 - surface.materialV0) << 8))
        return false;
    const auto affineX = AffineReference::fromRaw(x), affineY = AffineReference::fromRaw(y);
    if (!affineX.ok || !affineY.ok) return false;

    if (hit.left >= hit.right) return false;
    output.line = {
        int16_t(pa), hit.left, hit.right, affineX.value.raw(), affineY.value.raw()
    };
    output.valid = true;
    return true;
}
uint16_t packWindow(uint8_t left, uint8_t right) { return uint16_t(uint16_t(left) << 8 | right); }
}

void World::Render(RenderFrame& frame) {
    const uint16_t transitionCount = diagnostics.stackTransitions;
    const uint16_t nextFrame = uint16_t(diagnostics.frame + 1);
    diagnostics = {};
    diagnostics.frame = nextFrame;
    diagnostics.currentSector = currentSector_;
    diagnostics.stackTransitions = transitionCount;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
    rasterizeView(generated::doorway::map, camera, currentSector_, rasterRows);

    for (int row = 0; row < 160; ++row) {
        frame.lines[row] = {};
        const auto& hits = rasterRows[row].layers;
        Planned planned[2]{};
        for (uint8_t layer = 0; layer < 2; ++layer) {
            if (hits[layer].left < hits[layer].right &&
                !planLayer(generated::doorway::map, camera, hits[layer], planned[layer]))
                increment(diagnostics.rejectedHits);
        }
        auto& line = frame.lines[row];
        if (planned[0].valid && planned[1].valid) {
            const bool contained = planned[1].line.left >= planned[0].line.left &&
                                   planned[1].line.right <= planned[0].line.right;
            if (contained) {
                line.layers[0] = planned[0].line; line.layers[1] = planned[1].line;
                line.win0H = packWindow(planned[1].line.left, planned[1].line.right);
                line.win1H = packWindow(planned[0].line.left, planned[0].line.right);
                line.winIn = 0x0408; line.flags = 3;
                increment(diagnostics.primaryHits); increment(diagnostics.secondaryHits);
            } else {
                line.layers[0] = planned[0].line;
                line.win1H = packWindow(planned[0].line.left, planned[0].line.right);
                line.winIn = 0x0400; line.flags = 1;
                increment(diagnostics.primaryHits); increment(diagnostics.compositionConflicts);
            }
        } else if (planned[0].valid) {
            line.layers[0] = planned[0].line;
            line.win1H = packWindow(planned[0].line.left, planned[0].line.right);
            line.winIn = 0x0400; line.flags = 1;
            increment(diagnostics.primaryHits);
        } else if (planned[1].valid) {
            line.layers[1] = planned[1].line;
            line.win0H = packWindow(planned[1].line.left, planned[1].line.right);
            line.winIn = 0x0008; line.flags = 2;
            increment(diagnostics.secondaryHits);
        } else {
            increment(diagnostics.emptyRows);
        }
    }
}
