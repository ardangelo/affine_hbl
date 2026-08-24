#include "World.hpp"


#include "game/generated/doorway_map.gen.hpp"

namespace {
void increment(uint16_t& value) { if (value != 0xffffu) ++value; }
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
    diagnostics.rejectedHits =
        rasterizeView(generated::doorway::map, camera, currentSector_, frame);

    for (auto& line : frame.lines) {
        const uint16_t visible = line.flags;
        if (visible == 3) {
            const bool contained =
                line.layers[1].left >= line.layers[0].left &&
                line.layers[1].right <= line.layers[0].right;
            if (contained) {
                line.win0H = packWindow(line.layers[1].left, line.layers[1].right);
                line.win1H = packWindow(line.layers[0].left, line.layers[0].right);
                line.winIn = 0x0408;
                increment(diagnostics.primaryHits);
                increment(diagnostics.secondaryHits);
            } else {
                line.win1H = packWindow(line.layers[0].left, line.layers[0].right);
                line.winIn = 0x0400;
                line.flags = 1;
                increment(diagnostics.primaryHits);
                increment(diagnostics.compositionConflicts);
            }
        } else if (visible == 1) {
            line.win1H = packWindow(line.layers[0].left, line.layers[0].right);
            line.winIn = 0x0400;
            increment(diagnostics.primaryHits);
        } else if (visible == 2) {
            line.win0H = packWindow(line.layers[1].left, line.layers[1].right);
            line.winIn = 0x0008;
            increment(diagnostics.secondaryHits);
        } else {
            increment(diagnostics.emptyRows);
        }
    }
}
