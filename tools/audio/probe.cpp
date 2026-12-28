// Host-only mGBA reader. No injected hooks or writes to game memory.
// Addresses and scalar sizes come from the linked ARM image in probe.py.
#include "game/shop/Encounter.hpp"
#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Field { unsigned addr, bytes; };
static color_t pixels[240*160];

int main(int argc, char** argv) {
    if (argc<3) return 1;
    std::vector<Field> fields;
    for (int i=2;i<argc;i++) {
        Field f;
        if (std::sscanf(argv[i],"%x:%u",&f.addr,&f.bytes)!=2) return 2;
        fields.push_back(f);
    }
    auto* core=mCoreFind(argv[1]);
    if (!core || !core->init(core)) return 3;
    mCoreInitConfig(core,"pearl");
    core->setVideoBuffer(core,pixels,240);
    core->setAudioBufferSize(core,4096);
    if (!mCoreLoadFile(core,argv[1])) return 4;
    core->reset(core);
    for (int i=0;i<2;i++)
        blip_set_rates(core->getAudioChannel(core,i),16777216,32768);

    // Export only the level translations. The independent listener in
    // probe.py folds each actor from its actual chart into camera space.
    namespace room=turns::elbow;
    std::printf("MAP %d %d %d %d %d %d %d %d\n",room::pivot,room::center,
                room::shutterCenter,room::north-room::shutter.z,room::north,
                room::stockEnd,room::stockBase + (room::ceilingY - room::floorY),
                shop::viewConfig.normal.eye);
    unsigned frame=0, keys, count;
    while (std::scanf("%u%u",&keys,&count)==2) {
        core->setKeys(core,keys);
        for (unsigned i=0;i<count;i++) {
            core->runFrame(core);
            std::printf("POSE %u %u %u",frame++,keys,core->busRead16(core,0x04000082));
            for (const auto& field:fields) {
                unsigned value;
                switch (field.bytes) {
                case 1: value=core->busRead8(core,field.addr); break;
                case 2: value=core->busRead16(core,field.addr); break;
                case 4: value=core->busRead32(core,field.addr); break;
                default: return 5;
                }
                std::printf(" %d",int32_t(value));
            }
            // Compute mean square per ear with DC removed. Keep 10
            // fractional bits for the quiet ear at a panning boundary.
            for (int ear=0;ear<2;ear++) {
                short pcm[4096];
                int n=blip_read_samples(core->getAudioChannel(core,ear),pcm,4096,0);
                int64_t sum=0, energy=0;
                for (int j=0;j<n;j++) {
                    sum+=pcm[j];
                    energy+=pcm[j]*pcm[j];
                }
                std::printf(" %lld",static_cast<long long>(n ? (energy-sum*sum/n)*1024/n : 0));
            }
            std::putchar('\n');
        }
    }
    core->unloadROM(core);
    mCoreConfigDeinit(&core->config);
    core->deinit(core);
}
