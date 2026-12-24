#pragma once
#include "game/play/CameraMotion.hpp"

namespace shop {
// Resolve motion relative to the driver's unshaken pose on every tic.
// Never feed the result back into the controls or the endpoint keys.
struct Handicam {
    play::CameraMotion gait{};
    unsigned tic{}, stride{};

    static int limit(int value, int bound) {
        return value < -bound ? -bound : value > bound ? bound : value;
    }

    Camera resolve(const Route& route, Camera eye, int delta, bool sprint) {
        stride = (stride + delta*64) & 1023;
        const auto motion = !delta ? play::Stand : sprint ? play::Run : play::Walk;
        const auto offset = gait.advance(motion, ++tic, stride);
        if (!gait.gain) return eye;
        const int y = route.reference.y.raw();
        eye.x = WorldX::fromRaw(limit(eye.x.raw()+offset.x,128));
        eye.y = MapCoord::fromRaw(y+limit(eye.y.raw()-y+offset.y,Route::liftLimit));
        auto& p = eye.projection;
        p.setPitch(SignedAngle{int16_t(limit(p.pitch.raw()+offset.pitch,1092))});
        p.setVerticalFov(Angle{uint16_t(p.verticalFov.raw()+offset.fov)});
        if (route.turning()) {
            // A forward Q8 displacement on the 16-unit turn plane changes
            // magnification by approximately dz/4096. Keep the anchor Z.
            p.focalDistance += (p.focalDistance*offset.z)>>12;
            if (p.focalDistance > (120<<8)) p.focalDistance = 120<<8;
        } else {
            eye.z = MapCoord::fromRaw(eye.z.raw()+offset.z);
        }
        return eye;
    }
};
}
