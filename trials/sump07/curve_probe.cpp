// Motion bench. Hold the encounter on the spawn page so the two views
// differ only by the camera. No KL2 data is linked into any target.
#include "host.cpp"
#include <cassert>
#include <cstdio>

int main() {
    restart();
    const Camera base = world->camera;
    // Keep the Blender stage and native view in sync.
    assert(base.x.raw()==608 && base.y.raw()==384 && base.z.raw()==128);
    assert(base.projection.pitch.raw()==-2731 && base.projection.verticalFov.raw()==10923);
    Handheld motion{};
    auto draw = [&](int x,int y,int z,int pitch,int fov) {
        world->SetView(WorldX::fromRaw(base.x.raw()+x),MapCoord::fromRaw(base.y.raw()+y),
                       MapCoord::fromRaw(base.z.raw()+z),
                       SignedAngle{int16_t(base.projection.pitch.raw()+pitch)},
                       Angle{uint16_t(base.projection.verticalFov.raw()+fov)});
        paint();
        assert(!status.drops && !status.rejects && !status.conflicts);
        assert(world->camera.projection.pitch.raw()==base.projection.pitch.raw()+pitch);
        assert(std::fwrite(pixels,sizeof pixels,1,stdout)==1);
        return world->camera.projection.horizon;
    };
    int kind,t,x,y,z,pitch;
    while (std::scanf("%d%d%d%d%d%d",&kind,&t,&x,&y,&z,&pitch)==6) {
        if (!t) motion={};
        play::Player p{};
        p.motion=kind==1 ? play::Walk : kind==2 ? play::Run : play::Stand;
        p.stride=((t+1)*(kind==2 ? movement.sprint : movement.walk))&1023;
        const int reload=kind==3 && t<reloadTime ? reloadTime-t : 0;
        if (kind==4) p.zoom=t<zoomTicks ? t+1 : zoomTicks;
        const int hurt=kind==5 && t<10 ? 10-t : 0;
        motion.hitSide=-1;
        auto view=viewConfig;
        motion.apply(view,p,t+1,0,hurt,reload);
        const auto drift=motion.gait.drift(t+1);
        const int sample[] = {view.normal.shoulder-viewConfig.normal.shoulder,
                              view.normal.eye-viewConfig.normal.eye,view.normal.pitch-viewConfig.normal.pitch,
                              viewConfig.normal.distance-view.normal.distance,
                              view.normal.fov-viewConfig.normal.fov,drift.yaw,drift.roll};
        static_assert(sizeof(int)==4);
        assert(std::fwrite(sample,sizeof sample,1,stdout)==1);
        const int rows[] = {draw(x,y,z,pitch,0),draw(sample[0],sample[1],sample[3],sample[2],sample[4])};
        assert(std::fwrite(rows,sizeof rows,1,stdout)==1);
    }
    return std::feof(stdin) ? 0 : 1;
}
