#include "CameraMotion.hpp"

namespace play {
namespace {
template<int N>
static int sample(const int8_t (&track)[N], unsigned phase) {
    static_assert(N==16 || N==32);
    constexpr int step=1024/N;
    const int i = (phase/step) & (N-1);
    const int fraction = phase & (step-1);
    return track[i] + (track[(i+1)&(N-1)]-track[i])*fraction/step;
}

} // namespace

CameraMotion::Angles CameraMotion::drift(unsigned tic) const {
    constexpr int8_t pan[] = {-5,-11,0,-34,28,43,-38,-51,-16,49,28,-49,-23,-20,-13,2};
    constexpr int8_t steer[] = {
        -42,-36,-32,6,-40,-26,46,-12,-9,81,5,-44,55,18,-46,62,
        46,39,20,-40,-57,-38,-39,-26,12,61,-10,-59,-19,1,32,19};
    constexpr int8_t bank[] = {
        -21,2,-15,-12,-19,-12,11,-20,-5,62,-10,-8,87,16,11,9,
        -38,-31,-16,27,49,13,6,13,3,10,-5,-28,-39,-32,7,-23};
    const int run=gain>16 ? gain-16 : 0;
    const int walk=gain-2*run;
    // 248 and 224 tics per cycle. Align phase zero with the first tic.
    const int t=(tic-1)&16383;
    if (!run) return {sample(pan,t*33/8)*walk/16,0};
    const int phase=t*73/16;
    return {(sample(pan,t*33/8)*walk + sample(steer,phase)*2*run)/16,
            sample(bank,phase)*3*run/16};
}

CameraOffset CameraMotion::advance(Motion motion, unsigned tic, unsigned stride,
                                   const MotionProjection& weights) {
    // Small walking corrections use eighths of one Q8 step. Sprint adds
    // a shoulder swing at 1.28 Hz and a faster vertical response at 2.68 Hz.
    constexpr int8_t walkX[] = {-11,-21,-6,21,0,-32,-11,8,-11,-20,-2,-9,6,-19,7,-8};
    constexpr int8_t sprintX[] = {4,-12,-28,-43,-9,-18,23,27,11,4,-24,6,19,34,12,9};
    constexpr int8_t sprintY[] = {-11,-4,-19,-6,-21,-24,-16,-17,-11,-4,-9,-1,-12,-19,-6,-17};
    constexpr int8_t swing[] = {-3,5,12,16,19,15,10,6,-3,-12,-17,-18,-16,-12,-7,-4};
    constexpr int8_t tilt[] = {24,-40,-87,-47,11,66,82,69,35,-28,-99,-61,15,72,94,76};
    // Original arcs. At 29.86 Hz the walk takes 8.57 s and sprint 6.86 s.
    // Sprint keys are in pairs of angle units, tuned for ~0.67 degrees RMS.
    constexpr int8_t walkPitch[] = {-30,-69,-76,0,92,122,83,125,94,33,-12,20,-37,0,62,-18};
    constexpr int8_t sprintPitch[] = {-94,-55,-87,25,54,-48,15,-117,-80,43,18,113,74,-91,76,-35};

    // A blocked input has Stand motion. Fade out at the last actual
    // stride, then leave the follow camera exactly at rest.
    const int target = motion==Run ? 32 : motion==Walk ? 15 : 0;
    if (gain < target) gain = target-gain > 4 ? gain+4 : target;
    if (gain > target) gain = gain-target > 4 ? gain-4 : target;
    if (!gain) return {};
    // The same gain ramps from rest to walk, then crossfades to sprint.
    // Neither clock restarts when the player turns or changes speed.
    const int clock = tic&1023;
    const int foot = sample(tilt,stride);
    const int walk = sample(walkPitch,clock*4) + foot/8;
    const int sprint = sample(sprintPitch,clock*5)*2 + foot*5/8;
    const int blend = gain>16 ? gain-16 : 0;
    const int walkWeight = gain-2*blend;
    int pitch = (walk*walkWeight + sprint*blend)/16;
    const int sx = sample(sprintX,clock*5) + sample(swing,clock*44);
    const int sy = sample(sprintY,clock*5) + sprint/32 + sample(swing,clock*92)/2;
    // Round once after blending so small walking offsets survive.
    const int mx = sample(walkX,clock*4)*walkWeight + sx*8*blend;
    const int my = walk*5*walkWeight + sy*256*blend;
    int x = (mx+(mx<0 ? -64 : 64))/128;
    int y = (my+(my<0 ? -2048 : 2048))/4096;
    // Sprint Z follows the gait's pitch, before recoil or damage. A
    // positive offset brings the camera closer through the normal boom.
    int z = (27+sprint*19/128)*blend/32;

    // Blend the lateral coefficient through the gait transition. Walking
    // uses X alone. Sprint also approximates bank with the other controls.
    const auto a = drift(tic);
    const auto& pan = weights.yaw;
    const auto& bank = weights.roll;
    const int lateral = weights.walkX + (pan.x-weights.walkX)*blend/16;
    const int turn = a.yaw*blend/16;
    x += (lateral*a.yaw + bank.x*a.roll)/256;
    y += (pan.y*turn + bank.y*a.roll)/256;
    z += (pan.z*turn + bank.z*a.roll)/256;
    pitch += (pan.pitch*turn + bank.pitch*a.roll)/256;
    return {x,y,z,pitch,(pan.fov*turn + bank.fov*a.roll)/256};
}

void CameraOffset::attenuate(int gainQ8, int rearSpaceQ8) {
    const int scale = gainQ8<0 ? 0 : gainQ8>256 ? 256 : gainQ8;
    x = x*scale/256;
    y = y*scale/256;
    z = z*scale/256;
    pitch = pitch*scale/256;
    fov = fov*scale/256;
    if (rearSpaceQ8<256) {
        z = rearSpaceQ8>0 ? z*rearSpaceQ8/256 : 0;
        fov = rearSpaceQ8>0 ? fov*rearSpaceQ8/256 : 0;
    }
}

void CameraOffset::apply(FollowConfig& view) const {
    // Equal deltas preserve the interpolation between the two presets.
    auto add = [&](ViewPreset& v) {
        v.shoulder += x;
        v.eye += y;
        v.distance -= z;
        v.pitch += pitch;
        v.fov += fov;
    };
    add(view.normal);
    add(view.aim);
}
} // namespace play
