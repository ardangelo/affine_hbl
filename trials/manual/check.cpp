#include "tools/play/host.cpp"
#include "game/render/Elbow.hpp"
#include <cstdio>
#include <cassert>
#include <cstring>
using namespace shop;
namespace room=turns::elbow;

// Replay real button masks through Session, including B edges and Start.
int main(int argc,char** argv) {
    assert(argc==2);
    restart();
    Session session;
    unsigned previous=0, keys;
    int duration, tic=0, turns=0, vaults=0;
    bool shot=!std::strcmp(argv[1],"shot");
    auto& h=world->heading;
    const auto& p=world->actor(playerSlot);
    while (std::scanf("%u%d",&keys,&duration)==2) {
        for (int i=0;i<duration;++i,++tic) {
            const auto before=room::position(h.leg,p.x.raw(),p.z.raw());
            const int bearing=session.status.bearing;
            const bool vault=session.status.runner.motion==Vault;
            session.input(*world,keys,keys&~previous);
            previous=keys;
            const auto feet=room::position(h.leg,p.x.raw(),p.z.raw());
            status=session.status;
            paint();
            vaults+=!vault && status.runner.motion==Vault;
            if (tic && bearing!=status.bearing) {
                assert(before.x==feet.x && before.z==feet.z);
                assert(h.orbit && h.orbit==h.halfTime());
                ++turns;
            }
            assert(!h.elapsed);
            assert(!status.drops && !status.rejects && !status.conflicts);
            assert(displayed.relative(feet).z>=viewConfig.minimum-2);
            if (!h.orbit) {
                constexpr int sine[]={0,4096,0,-4096};
                assert(displayed.sine==sine[status.bearing]);
                assert(displayed.cosine==sine[(status.bearing+1)&3]);
                assert(!displayed.doubled);
            }
            if (shot) {
                if (tic==55) {
                    assert(status.bearing==3 && status.hit && status.shots==1);
                    assert(status.enemies[0].health==1 && status.ammo==2);
                }
                if (tic==91) assert(status.health==2 && !status.reload && status.ammo==2);
                if (tic==93) assert(status.reload && status.ammo==2);
            }
        }
    }
    assert(tic && turns);
    if (shot) assert(status.ammo==3 && !status.reload);
    if (!std::strcmp(argv[1],"spin"))
        assert(turns==6 && vaults==1 && !h.leg && status.bearing==2);
    if (!std::strcmp(argv[1],"doors"))
        assert(turns==2 && vaults==2 && h.leg==2 && p.sector==2 && !status.bearing);
    if (!std::strcmp(argv[1],"return"))
        assert(turns==5 && vaults==4 && !h.leg && p.z.raw()==1664 && status.bearing==2);
    if (!std::strcmp(argv[1],"passage") || !std::strcmp(argv[1],"exit"))
        assert(status.delivered);
    std::printf("%s passed %d tics, %d turns and %d vaults\n",argv[1],tic,turns,vaults);
}
