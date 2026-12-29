#ifdef SHOP_GAME
#include "Encounter.hpp"
#ifdef SHOP_ELBOW
namespace shop {
namespace {
constexpr int radius=shop::movement.body.radius;
constexpr int inset=256;
using turns::elbow::panels;
// In the side view rotate the solid into the same forward/right
// frame as a doorway. Its end then has two open shoulders.
int lateral(World& w) {
    const auto& p=w.actor(playerSlot);
    return w.heading.sideways ? -p.z.raw() : p.x.raw();
}
int wallGap(World& w,int panel) {
    if (panel) {
        const auto& b=panels()[panel-1];
        if (w.heading.sideways)
            return (w.heading.backward ? b.x1+radius : b.x0-radius)-w.actor(playerSlot).x.raw();
        return (w.heading.backward ? b.z1+radius : b.z0-radius)-w.actor(playerSlot).z.raw();
    }
    return level::openings[w.heading.leg-1].z-radius-w.actor(playerSlot).z.raw();
}
int anchor(World& w,Shelter side,int panel) {
    if (panel) {
        const auto& b=panels()[panel-1];
        if (w.heading.sideways)
            return side==LeftJamb ? -b.z0-inset : -b.z1+inset;
        return side==LeftJamb ? b.x1-inset : b.x0+inset;
    }
    const auto& opening=level::openings[w.heading.leg-1];
    return side==LeftJamb ? opening.left-inset : opening.right+inset;
}
}

void Cover::probe(World& w,const Status& s) {
    const auto& h=w.heading;
    near=Open;
    nearbyPanel=0;
    namespace e=turns::elbow;
    const unsigned low=h.leg==2 ? e::lowMask() : 0;
    if ((h.sideways && !low) || h.elapsed || h.orbit || s.runner.motion==Vault) return;
    const auto& feet=w.actor(playerSlot);
    if (low) {
        const int x=lateral(w);
        for (unsigned bits=low,i=0;bits;bits>>=1,++i) {
            if (!(bits&1)) continue;
            const auto& b=panels()[i];
            const int lo=h.sideways ? -b.z1 : b.x0;
            const int hi=h.sideways ? -b.z0 : b.x1;
            if (x<lo-512 || x>hi+512) continue;
            const int gap=wallGap(w,i+1)*(h.backward ? -1 : 1);
            if (gap<0 || gap>512-radius) continue;
            const bool left=!h.sideways && lo==-e::half;
            const bool right=!h.sideways && hi==e::half;
            near=left || (!right && 2*x>lo+hi) ? LeftJamb : RightJamb;
            nearbyPanel=i+1;
            return;
        }
        if (h.sideways) return;
    }
    if (s.runner.cover) {
        near=Rail;
    } else if (h.leg==2 && feet.z.raw()>=panels()[0].z0-512) {
        const int x=feet.x.raw(), z=feet.z.raw();
        for (const auto& b:panels()) {
            if (b.z0>z+512) break;
            const int gap=h.backward ? z-b.z1 : b.z0-z;
            if (gap<radius || gap>512) continue;
            // The open side of the flight offers no shoulder cover.
            if (!h.backward && &b==e::partitions+e::kitchen::slot) break;
            // A shoulder can lean around either open corner of an island.
            // Keep the anchor in world coordinates on the return trip.
            if (b.x0>-turns::elbow::half && __builtin_abs(x-b.x0)<=512)
                near=RightJamb;
            if (b.x1<turns::elbow::half && __builtin_abs(x-b.x1)<=512 &&
                (!near || 2*x>b.x0+b.x1)) near=LeftJamb;
            if (near) nearbyPanel=&b-panels()+1;
            break;
        }
    } else if (h.leg && !h.backward) {
        const auto& door=level::openings[h.leg-1];
        const int gap=door.z-feet.z.raw();
        const int x=feet.x.raw();
        if (gap>=radius && gap<=512) {
            if (__builtin_abs(x-door.left)<=512 && x<0) near=LeftJamb;
            else if (__builtin_abs(x-door.right)<=512 && x>0) near=RightJamb;
        }
    }
}

void Cover::input(World& w,Status& s,unsigned& keys) {
#ifdef SHOP_TEAM
    const auto before=attached;
    if (shift) --shift;
#endif
    const bool press=(keys&Action) && !held;
    if (!(keys&Action)) consumed=false;
    else if (consumed) keys&=~Action;
    blind=vault=false;
    if (s.flipped || w.heading.elapsed || w.heading.orbit || s.runner.travel) {
        attached=Open;
        crossing=false;
        return;
    }
    if (down) {
        if (falling) {
            --falling;
            keys &= HandCam;
            return;
        }
        if (!press || (keys&Aim)) {
            keys &= ~(Sprint|(keys&Aim ? 0 : Action));
            return;
        }
        down=false;
        rising=8;
        s.health=1;
        s.reload=0;
        attached=near;
        panel=nearbyPanel;
        crossing=inward()!=0;
        consumed=true;
    }
    if (rising) {
        --rising;
        keys &= HandCam;
        return;
    }
    if ((keys&Back) || (attached==Rail && near!=Rail)) {
        attached=Open;
        crossing=false;
    }
    if (!(keys&Aim) && press && !(keys&Back) && (attached || (near && (!(keys&Sprint) || (keys&Push))))) {
        // Consume the entire press. Holding a transfer or vault into aim
        // must never produce a delayed gunshot.
        consumed=true;
        if (!attached && near) {
            attached=near;
            panel=nearbyPanel;
            crossing=inward()!=0;
        } else if (attached==Rail && (keys&Push)) {
            vault=true;
        } else if (inward() && (keys&(Left|Right)) && !panel) {
            const int direction=bool(keys&Right)-bool(keys&Left);
            const auto& opening=level::openings[w.heading.leg-1];
            if (!crossing && direction==inward() && opening.right-opening.left<=4*256) {
                attached=direction>0 ? RightJamb : LeftJamb;
                crossing=true;
            }
        } else if (attached && !crossing && s.weapon && !(keys&(Push|Left|Right))) {
            consumed=false;
        }
    }
    // Holding an automatic works behind cover too. A vault, transfer
    // or entry consumes the entire press, including the initial edge.
    blind=attached && !crossing && !consumed && (keys&Action) && !(keys&Aim);
#ifdef SHOP_TEAM
    if (attached!=before) {
        shift=3;
        facing=attached ? Toward : Ahead;
    }
    if (attached && !crossing && !(keys&Aim)) {
        if (keys&Push) facing=Ahead;
        else if (keys&Left) facing=West;
        else if (keys&Right) facing=East;
    }
#endif
    if (attached) keys &= ~(Push|Sprint);
    if (crossing) keys &= ~(Action|Aim);
}

void Cover::movement(World& w,play::Movement& cfg,play::PlayerCommand& cmd) const {
    if (down || rising) {
        cfg.walk=cfg.aim=24;
        cmd.busy=true;
        return;
    }
    if (!inward()) return;
    const bool end=w.heading.sideways;
    const int x=lateral(w);
    const int edge=anchor(w,attached,panel);
    if (!crossing) {
        // Slide along the wall but stop on the protected side of the edge.
        int& slide=end ? cmd.forward : cmd.strafe;
        if ((end ? -slide : slide)==inward()) {
            const int remaining=(edge-x)*inward();
            if (remaining<=0) slide=0;
            else {
                if (cfg.walk>remaining) cfg.walk=remaining;
                if (cfg.aim>remaining) cfg.aim=remaining;
            }
        }
        return;
    }
    // Close depth first, then make a swept lateral transfer. Shorten the
    // last step of each segment to avoid oscillating across the target.
    const int depth=wallGap(w,panel);
    const int gap=depth ? depth : edge-x;
    const int across=depth ? 0 : (gap>0)-(gap<0);
    const int toward=(depth>0)-(depth<0);
    cmd.strafe=end ? toward : across;
    cmd.forward=end ? -across : toward;
    if (gap) {
        cmd.sprint=true;
        const int distance=__builtin_abs(gap);
        cfg.sprint=distance>128 ? 128 : distance;
    }
}

void Cover::settle(World& w,Status& s,int dz) {
    auto& p=s.runner;
    probe(w,s);
    if (p.motion==Vault) attached=Open;
#ifdef SHOP_TEAM
    if (attached) low=attached==Rail || (panel && (turns::elbow::lowMask()&(1u<<(panel-1))));
    if (p.motion==Vault || down || w.heading.orbit) shift=0;
#endif
    if (p.side) left=p.side<0;
    if (inward()) {
        if (crossing) {
            crossing=wallGap(w,panel) || lateral(w)!=anchor(w,attached,panel);
#ifdef SHOP_TEAM
            if (!crossing) shift=3;
#endif
        }
        if (panel && !crossing) {
            // Sliding past the midpoint changes the open shoulder.
            const auto& b=panels()[panel-1];
            if (w.heading.sideways || (b.x0>-turns::elbow::half && b.x1<turns::elbow::half)) {
                const int middle=w.heading.sideways ? -b.z0-b.z1 : b.x0+b.x1;
                attached=2*lateral(w)<middle ? RightJamb : LeftJamb;
            }
            if (!p.aiming && (turns::elbow::lowMask()&(1u<<(panel-1))))
                p.crouch=shop::movement.riseTicks;
        }
        left=(attached==RightJamb)!=w.heading.backward;
    }
    if (down && p.motion==play::Walk) {
        // Eight rear/side/front views in the walk sheet, excluding the
        // sprint-only view. Derive direction from the actual swept step.
        const int forward=dz;
        crawlView=forward>0 ? (p.side<0 ? 2 : p.side>0 ? 1 : 0) :
                  forward<0 ? (p.side<0 ? 4 : p.side>0 ? 6 : 5) :
                  p.side<0 ? 3 : 7;
    }
    if (down || inward() || rising) {
        p.zoom=0;
        p.close=false;
    }
}

void Cover::knockOut(World& w,Status& s) {
    attached=Open;
    crossing=false;
    down=true;
    falling=6;
    rising=0;
    s.reload=s.recoil=s.runner.zoom=s.runner.aiming=0;
    s.kick={};
    s.lock=-1;
    s.laser=s.aimLeft=false;
    s.aimBlend=4;
    s.raise=s.yaw=s.pitch=0;
    s.resumeSight=s.planted=false;
    w.heading.pendingFlip=false;
    w.heading.pending=0;
}

#ifdef SHOP_TEAM
// Select complete drawings after movement and combat have settled. This
// also runs on an equipment change, so it never advances the action clock.
void Cover::illustrate(const Status& s, SpritePlan& plan) const {
    const auto& p=s.runner;
    const unsigned load=s.reload ? plan.bodyKey : 0;
    const unsigned beat=s.recoil==4 ? 1 : s.recoil ? 2 : 0;
    constexpr unsigned travel=1+SpritePlan::shelterCount;
    if (p.motion==Vault) {
        // Movement has already advanced to the next tick.
        static_assert(play::VaultTicks==20);
        const int t=p.travel ? p.travel-2 : play::VaultTicks-1;
        plan.vaultTic=t;
        plan.scene=t<2 ? SpritePlan::vaultLoad : t<5 ? travel :
            t<9 ? travel+1 : t<13 ? travel+2 : t<18 ? travel+3 : SpritePlan::vaultLand;
        return;
    }
    if (down || rising) {
        plan.reflected=s.raise ? s.aimBlend<0 : left;
        if (falling) plan.scene=travel+9;
        else if (rising) plan.scene=travel+(rising>=5 ? 11 : 12);
        else if (load) plan.scene=travel+44+load;
        else if (s.raise) plan.scene=travel+54+9*beat;
        else if (p.motion==play::Walk) {
            plan.reflected=false;
            plan.scene=travel+13+4*crawlView+((p.stride>>7)&3);
        } else plan.scene=travel+10;
        return;
    }
    if (p.close || (!attached && s.recoil)) return;
    if ((s.fallTicks || s.plantTicks) && !s.raise && !load && !s.recoil) {
        plan.scene=travel+(s.fallTicks ? s.fallTicks<3 ? 4 : s.fallTicks<7 ? 5 : 6 :
                           s.plantTicks==2 ? 7 : 8);
        return;
    }
    if (crossing || (!attached && !(p.crouch || shift))) return;
    const unsigned height=low ? 87 : 0;
    const bool slide=facing==East || facing==West;
    const unsigned view=slide ? 42 : facing==Toward ? 21 : 0;
    const unsigned first=1+height+view;
    plan.reflected=facing==West || (!slide && left);
    if (s.raise) {
        plan.reflected=inward() ? left : s.aimBlend<0;
        plan.scene=1+height+18+beat;
    } else if (load) {
        plan.scene=slide && p.motion==play::Walk ?
            174+36*low+9*plan.gait+load : first+1+load;
    } else if (attached && (blindRecoil || blind)) {
        plan.reflected=left;
        plan.scene=1+height+15+beat;
    } else if (shift || !attached || (p.crouch && p.crouch<5)) plan.scene=first+1;
    else if (p.motion==play::Walk) plan.scene=first+11+plan.gait;
    else plan.scene=first;
}
#endif

uint8_t Cover::pose(const Status& s) const {
    const auto& p=s.runner;
    if (p.motion==Vault) return Ordinary;
    // Steering may switch shoulders without changing the remembered
    // slide or crawl direction used for the next blind shot or raise.
    const bool mirrored=s.raise && !inward() ? s.aimBlend<0 : left;
    const int mirror=mirrored ? Mirrored : 0;
    if (falling) return Fall+mirror;
    if (down) {
        if (p.aiming) return (s.recoil>=3 ? GroundShot : GroundAim)+mirror;
        if (p.motion==play::Walk) return Crawl+4*crawlView+((p.stride>>7)&3);
        return Ground+mirror;
    }
    if (rising) return (rising>=5 ? Prop : Kneel)+mirror;
    if (crossing) return Ordinary;
    if (inward()) {
        if (p.crouch && !p.aiming && !(s.recoil && blindRecoil)) return Kneel+mirror;
        const int pose=p.aiming ? (s.recoil>=3 ? LeanShot : Lean) :
                       s.recoil && blindRecoil ? ReachShot : Tucked;
        return pose+mirror;
    }
    if (attached==Rail) {
        if (s.recoil && blindRecoil && !p.aiming && !p.close) return HighShot+mirror;
        if (!p.aiming && !p.close && p.crouch>=5) return Kneel+mirror;
        const int pose=p.close || (p.aiming && p.crouch<4) ?
                       (s.recoil>=3 ? RailShot : RailAim) : RailRise;
        return pose+(mirrored ? 3 : 0);
    }
    return Ordinary;
}
}
#endif
#endif
