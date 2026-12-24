// Private pipe to Blender. Keep the native and Wasm stills on the same entry point.
#include "game/World.hpp"
#include <cstdio>

extern "C" uintptr_t renderPreview(int32_t, int32_t, int32_t, int16_t, uint16_t, int);
extern "C" uint32_t previewProfileHash();
extern "C" uintptr_t previewDiagnosticsAddress();
extern "C" uintptr_t previewSpriteDiagnosticsAddress();

int main() {
    const uint32_t hash = previewProfileHash();
    std::fwrite(&hash, sizeof(hash), 1, stdout);
    std::fflush(stdout);
    int x, y, z, pitch, fov, shadows;
    while (std::scanf("%d%d%d%d%d%d", &x, &y, &z, &pitch, &fov, &shadows) == 6) {
        const auto pixels = renderPreview(x, y, z, pitch, fov, shadows);
        const auto& d = *reinterpret_cast<const RendererDiagnostics*>(previewDiagnosticsAddress());
        const auto& s = *reinterpret_cast<const SpriteDiagnostics*>(previewSpriteDiagnosticsAddress());
        const int32_t stats[] = {d.currentSector, d.rejectedHits, d.compositionConflicts,
                                 s.admittedObjects, s.droppedObjects, d.pitch, d.verticalFov};
        std::fwrite(stats, sizeof(stats), 1, stdout);
        if (std::fwrite(reinterpret_cast<const void*>(pixels), 4, 240 * 160, stdout) != 240 * 160)
            return 1;
        std::fflush(stdout);
    }
}
