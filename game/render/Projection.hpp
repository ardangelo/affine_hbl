#pragma once
#include "math/Angle.hpp"
#include "math/Fp.hpp"

struct Projection {
    int32_t focalDistance;
    int32_t forwardY, forwardZ;
    int32_t upY, upZ;
    Angle verticalFov;
    SignedAngle pitch;
    int16_t horizon;

    Projection();
    void setVerticalFov(Angle fov);
    void setPitch(SignedAngle angle);
};

struct Camera {
    WorldX x;
    MapCoord y, z;
    Projection projection;
    // Physical gate visible along the current leg (-1 for free inspection).
    int8_t passage = -1;
    bool reverse = false;
};
