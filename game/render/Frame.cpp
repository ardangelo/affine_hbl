#include "Workspace.hpp"
#include "system/Optimize.hpp"
#include "Frame.hpp"

void initializeFrameConstants(RenderFrame& frame) {
    if (frame.window[0].win0V == 0x00a0 &&
        frame.window[0].win1V == 0x00a0)
        return;
    for (uint16_t row = 0; row < 160; ++row) {
        frame.affine[row].bg2Pc = 0;
        frame.window[row].win0V = 0x00a0;
        frame.window[row].win1V = 0x00a0;
    }
    frame.affine[160] = {};
    frame.window[160] = {};
    frame.flags[160] = 0;
}

EWRAM_SCRATCH workspace::Storage workspace::storage;

#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_SHARED_RAYS)
EWRAM_SCRATCH uint32_t PortalFrame::words[];
#endif
