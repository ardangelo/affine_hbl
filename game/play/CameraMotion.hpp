#pragma once
#include "Follow.hpp"

namespace play {
// Q8 translation (+Z shortens the boom), binary pitch and vertical FOV.
struct CameraOffset {
    int x{}, y{}, z{}, pitch{}, fov{};

    // Apply gain before adding any unscaled impulses. A rear stop also
    // suppresses Z and FOV over the first free unit.
    void attenuate(int gainQ8, int rearSpaceQ8 = 256);
    void apply(FollowConfig& view) const;
};

// Coefficients per 256 binary angle units. Select the mount from the
// authored pose, not the eye after zoom, lag or collision.
struct MotionProjection {
    int walkX;
    CameraOffset yaw, roll;
};
inline constexpr MotionProjection rightShoulder{52,{52,15,-18,-29,-32},{4,-23,0,68,-11}};
inline constexpr MotionProjection leftShoulder{52,{52,-15,18,29,32},{4,23,0,-68,11}};
inline constexpr MotionProjection centeredView{52,{44,0,0,0,0},{6,0,0,0,0}};

// One instance per follow camera. Zero initialization and assignment reset
// the gain. The caller owns the clock, the follow anchor and event timing.
struct CameraMotion {
    struct Angles { int yaw, roll; };
    int gain{};

    // Advance once per simulation tic. Stride wraps at 1024.
    CameraOffset advance(Motion motion, unsigned tic, unsigned stride,
                         const MotionProjection& weights = rightShoulder);
    Angles drift(unsigned tic) const;
};
} // namespace play
