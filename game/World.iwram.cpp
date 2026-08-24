#include "World.hpp"


#include "game/generated/doorway_map.gen.hpp"

namespace {
void increment(uint16_t& value) { if (value != 0xffffu) ++value; }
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

    for (uint16_t row = 0; row < 160; ++row) {
        auto& window = frame.window[row];
        window.win0V = window.win1V = 0x00a0;
        const uint8_t visible = frame.flags[row];
        if (visible == 3) {
            const bool contained =
                renderLeft(frame, row, 1) >= renderLeft(frame, row, 0) &&
                renderRight(frame, row, 1) <= renderRight(frame, row, 0);
            if (contained) {
                window.winIn = 0x040c;
                increment(diagnostics.primaryHits);
                increment(diagnostics.secondaryHits);
            } else {
                window.winIn = 0x0400;
                frame.flags[row] = 1;
                increment(diagnostics.primaryHits);
                increment(diagnostics.compositionConflicts);
            }
        } else if (visible == 1) {
            window.winIn = 0x0400;
            increment(diagnostics.primaryHits);
        } else if (visible == 2) {
            window.winIn = 0x0008;
            increment(diagnostics.secondaryHits);
        } else {
            window.winIn = 0;
            increment(diagnostics.emptyRows);
        }
    }
}
