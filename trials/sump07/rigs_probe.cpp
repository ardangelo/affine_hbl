// Supply Blender with the actual fixed-point mixer output for each mount.
#include "game/play/CameraMotion.hpp"
#include <cstdio>

int main() {
    int shoulder, count[2];
    play::MotionProjection fit{};
    auto& p = fit.yaw;
    auto& b = fit.roll;
    if (std::scanf("%d%d%d%d%d%d%d%d%d%d%d%d%d", &shoulder, &count[0], &count[1],
                   &p.x,&p.y,&p.z,&p.pitch,&p.fov,&b.x,&b.y,&b.z,&b.pitch,&b.fov)!=13)
        return 1;
    fit.walkX = p.x;
    const auto selected = shoulder<0 ? play::leftShoulder :
                          shoulder>0 ? play::rightShoulder : play::centeredView;
    // The first path carries the same gait without the pan/bank correction.
    const play::MotionProjection mounts[] = {{}, play::rightShoulder, fit, selected};
    constexpr play::Movement move{};
    for (int run=0; run<2; ++run) {
        play::CameraMotion cameras[4]{};
        for (int t=1; t<=count[run]; ++t) {
            const int stride = t*(run ? move.sprint : move.walk);
            for (int i=0; i<4; ++i) {
                const auto v = cameras[i].advance(run ? play::Run : play::Walk,t,stride,mounts[i]);
                std::printf("%d %d %d %d %d\n",v.x,v.y,v.z,v.pitch,v.fov);
            }
        }
    }
}
