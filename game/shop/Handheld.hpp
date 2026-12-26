#pragma once
#include "game/play/CameraMotion.hpp"

namespace shop {
// Event envelopes and eight-tic aim transition belong to this encounter.
struct Handheld {
    play::CameraMotion gait{};
    int landing{}, hitSide{};
    static constexpr int8_t drop[] = {-34,-78,-94,-55,-12,18,28,16,4};
    void land() { landing=sizeof drop; }

    // An impulse from a change in resolved travel, followed by one
    // damped correction. Clamp velocity too, so reversing at full speed
    // takes several tics to pull the camera across the runner.
    struct Lag {
        int filtered{}, offset{}, velocity{};
        void step(int speed, int limit) {
            // Spread each velocity change over a few tics. Round toward
            // the target so a one-unit discrepancy cannot keep driving it.
            const int change=speed-filtered;
            filtered+=(change+(change>0 ? 1 : -1))/2;
            if (!change && !velocity && !offset) return;
            const int v=(velocity*11-offset*2+change*4)/16;
            velocity=v<-limit ? -limit : v>limit ? limit : v;
            offset+=velocity;
            if (offset>3*limit) offset=3*limit;
            if (offset<-3*limit) offset=-3*limit;
            if (__builtin_abs(offset)<=6 && __builtin_abs(velocity)<=2)
                offset=velocity=0;
        }
    };
    Lag side{}, forward{}, effort{};

    bool resume{};
    int panGain{}, approach{}, carry{}, coast{};

    void approachTurn(int direction, int gap, int& step) {
        // Reach across the last four strides. Back out one key at a
        // time if the runner hesitates or moves away from the line.
        if (step>0 && gap>=0 && gap<4*step) {
            if (direction*approach<5) approach+=direction;
            // A stride shortened by the trigger is not a full brake.
            // Carry the change of pace in the boom.
            if (!gap && forward.filtered>step) {
                coast=(forward.filtered-step)/4;
                step=forward.filtered;
            }
        } else {
            approach+=(approach<0)-(approach>0);
        }
    }

    void resetLag(bool afterTurn) {
        side={};
        forward={};
        effort={};
        resume=afterTurn;
    }

    void chase(int dx, int dz) {
        // Approximate diagonal speed. Emphasize the extra effort of
        // breaking out of a walk even when the heading stays the same.
        const int x=__builtin_abs(dx), z=__builtin_abs(dz);
        const int speed=x>z ? x+z/2 : z+x/2;
        const int drive=speed+(speed>64 ? speed-64 : 0);
        if (resume) {
            // A committed pan already swung the camera. Accept the
            // first new velocity as the baseline, including a full stop.
            side.filtered=dx;
            forward.filtered=dz;
            effort.filtered=drive;
            resume=false;
            return;
        }
        side.step(dx,44);
        forward.step(dz,40);
        effort.step(drive,40);
    }

    // A slow reach and a later lens correction. These clocks keep running
    // across gait changes, independently of stride. Interpolate each pair
    // with smoothstep to round off the reversals at 30 Hz.
    static int arc(unsigned phase) {
        constexpr int8_t keys[] = {-30,53,38,-63,8,60,-28,-50,42,-9,-61,27,59,12,-42,13};
        const int i=(phase>>6)&15, t=phase&63;
        const int weight=t*t*(192-2*t);
        return keys[i]+(keys[(i+1)&15]-keys[i])*weight/262144;
    }

    void apply(play::FollowConfig& view, const play::Player& p, int tic,
               int recoil, int hurt, int reload, int rearSpace = 256, int tracking = 256, int pan = 0) {
        constexpr int8_t kick[] = {0,-10,-21,60,104};
        constexpr int8_t impact[] = {0,2,5,4,-3,-11,-14,-3,18,30,19};

        // Capture approach strength before the gait changes in the bend.
        // Signed pan tics encode the actual turn direction in either aisle.
        if (pan<-9 || pan>9) pan=0;
        const int t=__builtin_abs(pan);
        if (t) {
            if (t==1) panGain=gait.gain>16 ? gait.gain : 16;
            approach=0;
            carry=t==9 && panGain ? (pan>0 ? 10 : -10) : 0;
        }
        auto offset = gait.advance(play::Motion(p.motion),tic,p.stride);
        if (gait.gain) {
            const int g=gait.gain;
            const int sway=arc(tic*7u+224);
            const int lift=arc(tic*5u+527);
            const int lens=arc(tic*5u+508);
            // The shop often frames from the feet. A rise of the eye and a
            // tighter lens move the horizon up even when pitch is capped.
            offset.x += sway*g*5/128;
            offset.y += lift*g*3/128;
            offset.pitch -= lift*g/4;
            const int space=2*(rearSpace-128);
            if (space>0) offset.fov += (32-lens)*g*(space<256 ? space : 256)/1024;
        }
        // Lag behind the new heading. Dip and open the lens under
        // acceleration, then carry through the stop before settling.
        const int pull=effort.offset;
        offset.x -= side.offset*5/4;
        offset.y -= (pull*3+forward.offset)/8;
        offset.pitch += pull*3;
        if (rearSpace>128) {
            const int room=rearSpace<256 ? 2*(rearSpace-128) : 256;
            offset.z -= forward.offset*room/512;
            offset.fov += pull*5*room/256;
        }
        if (pan || carry || approach) {
            // Keys -4..0 lead into the turn, 1..9 orbit the runner.
            // Keep moving across the chart change at 10. The shoulder
            // recovers before the lens closes on the new aisle.
            struct Key { int8_t drag, lens, reach, drop; };
            static constexpr Key keys[]={
                {2,2,0,1}, {8,6,0,3}, {18,13,0,6}, {33,24,0,12}, {49,38,0,19},
                {64,52,0,26}, {76,65,0,32}, {82,80,0,40}, {77,97,0,48}, {55,109,0,54},
                {15,106,6,53}, {-25,90,23,45}, {-48,71,41,39}, {-47,57,46,40},
                {-31,51,35,46}, {-10,49,21,32}, {12,45,9,23}, {28,37,2,18},
                {33,27,0,13}, {27,17,0,8}, {15,8,0,4}, {4,2,0,1}
            };
            const int swing=pan ? pan : carry;
            const int key=swing ? __builtin_abs(swing)+4 : __builtin_abs(approach)-1;
            const auto& k=keys[key];
            const int strength=swing ? panGain : gait.gain;
            const int lean=k.lens*strength/32;
            offset.x += ((swing ? swing : approach)>0 ? -k.drag : k.drag)*strength/16;
            offset.y -= k.drop*strength/32;
            offset.z -= k.reach*strength/32;
            offset.pitch += lean*3;
            offset.fov += lean*8;
            if (!pan && carry)
                carry=key==21 ? 0 : carry+(carry>0 ? 1 : -1);
        }
        if (coast) {
            offset.z-=coast;
            coast/=2;
        }
        if (p.motion==play::Vault && !p.travel) land();
        if (landing) {
            const int d = drop[sizeof drop-landing--];
            offset.y += d/5;
            offset.pitch += d*2;
        }
        int gain=256-31*p.zoom;
        if (tracking<256) gain=(gain*tracking)>>8;
        offset.attenuate(gain,rearSpace);
        offset.x += hitSide*impact[hurt];
        // The aim close-up limits positive pitch. Dip and widen on the
        // firing tic, then spring slightly past the original framing.
        const int k=kick[recoil];
        offset.x -= k*5/32;
        offset.y -= k*3/16;
        offset.pitch += 4*k - impact[hurt]*5;
        offset.fov += 3*k;
        if (reload>24) offset.pitch -= 2*(36-reload)*(reload-24);
        offset.apply(view);
    }
};
} // namespace shop
