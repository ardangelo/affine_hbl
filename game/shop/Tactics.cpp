#ifdef SHOP_GAME
#include "Encounter.hpp"
#ifdef SHOP_ELBOW
#include "Corner.hpp"
#include "system/Optimize.hpp"

namespace shop {
namespace {
namespace room = turns::elbow;
constexpr int radius=movement.body.radius;
struct Goal { int x,z; };
constexpr int clamp(int x,int lo,int hi) { return x<lo ? lo : x>hi ? hi : x; }

// Portal widths already include the actor radius. Walk to the shared
// interval before entering the next cell, even on a reversal.
using level::cameraPath::cells;
constexpr int size=sizeof(cells)/sizeof(*cells);
int cell(int x,int z) {
    // Cells are emitted in order of their leading edge. Start at the
    // first cell which can overlap this depth strip.
    struct Index {
        uint8_t start[49]{};
        constexpr Index() {
            for (int j=0;j<49;++j)
                while (start[j]<size && cells[start[j]].z1<room::rearEdge+j*1024) ++start[j];
        }
    };
    static constexpr Index index{};
    for (int i=index.start[clamp((z-room::rearEdge)>>10,0,48)];i<size;++i) {
        if (cells[i].z0>z) break;
        const auto& b=cells[i];
        if (x>=b.x0 && x<=b.x1 && z>=b.z0 && z<=b.z1) return i;
    }
    return -1;
}
GBA_OPTIMIZE("Os") bool step(Mobj& a,Goal g,int speed) {
    const int x=a.x.raw(), z=a.z.raw();
    if (x==g.x && z==g.z) return false;
    const int here=cell(x,z), there=cell(g.x,g.z);
    if (here<0 || there<0) return false;
    if (here!=there) {
        const auto& b=cells[here];
        const auto* run=level::cameraPath::routeTurn+level::cameraPath::routeStart[here];
        int remaining=there;
        unsigned code;
        do {
            code=*run++;
            remaining-=(code&7) ? int(code&7) : *run++;
        } while (remaining>=0);
        const auto& n=cells[here+int(code>>3)-16];
        const int lo=b.x0>n.x0 ? b.x0 : n.x0, hi=b.x1<n.x1 ? b.x1 : n.x1;
        const int side=clamp(g.x,lo,hi);
        const int edge=n.z0==b.z1 ? b.z1 : b.z0;
        g={side,x>=lo && x<=hi ? clamp(g.z,n.z0+1,n.z1-1) : edge};
    }
    if (x!=g.x && z!=g.z) speed=speed*181>>8;
    const int nx=x+clamp(g.x-x,-speed,speed);
    const int nz=z+clamp(g.z-z,-speed,speed);
    if (!room::inLane(2,nx,nz,radius)) return false;
    a.x=WorldX::fromRaw(nx);
    a.z=MapCoord::fromRaw(nz);
    a.y=MapCoord::fromRaw(room::groundAt(nx,nz));
    return x!=nx || z!=nz;
}
} // namespace

int Status::defeated() const {
    int dead=0;
    for (int i=0;i<slots;++i) dead+=(!enemies[i].health)+(!dormant[i].guard.health);
    return dead;
}

GBA_OPTIMIZE("Os") void Status::selectPosts(World& w) {
    const int z=w.actor(playerSlot).z.raw();
    const unsigned mask=(z>=room::eastAt(62)) | ((z>=room::eastAt(65))<<1) |
                        ((z>=room::eastAt(75))<<2);
    if (mask==eastMask) return;
    for (int i=0;i<slots;++i) if ((mask^eastMask)&(1u<<i)) {
        auto& other=dormant[i];
        Reserve outgoing{w.actor(i),enemies[i],tactics[i],incoming[i]};
        w.actor(i)=other.actor;
        enemies[i]=other.guard;
        tactics[i]=other.tactic;
        incoming[i]=other.impact;
        other=outgoing;
        w.spritePlan.guardDrop[i]=tactics[i].duck*duckStep;
        marks[i]={};
        if (lock==i) lock=-1;
#ifdef SHOP_TEAM
        if (teammate.target==i) teammate.target=-1;
#endif
    }
    eastMask=mask;
}

GBA_OPTIMIZE("Os") void Status::maneuver(World& w) {
    const auto& p=w.actor(playerSlot);
    // No line of fire reaches behind the CRT stacks. Gunfire
    // still alerts both patrols when the player reaches the landing.
    if (p.x.raw()<room::p08 && p.z.raw()<room::eastAt(36) &&
        (!alerted || p.z.raw()<room::eastAt(27))) return;
    for (int i=0;i<slots;++i) {
#ifdef SHOP_TEAM
        if (!(owners&(1<<i))) continue;
#endif
        if (!engaged(i)) continue;
        auto& a=w.actor(i);
        auto& t=tactics[i];
        const auto& g=enemies[i];
        if (eastMask&(1u<<i)) {
            if (p.z.raw()<room::p09) continue;
            if (t.bursts || (i==2 && p.x.raw()<-10*256)) t.rush=5;
            Goal goal;
            if (!i) {
                // Look through the first gap, then slip behind the bank.
                goal=t.rush ? Goal{15*256,78*256} : Goal{11*256,78*256};
            } else if (i==1) {
                // Cross the rear aisle until the pair of glass cases
                // screens the shot. Check both possible cuts.
                goal=p.x.raw()>21*256 && p.z.raw()<90*256 ?
                    Goal{28*256,102*256} : Goal{19*256,106*256};
            } else goal=t.rush ? Goal{-30*256,106*256} : Goal{-18*256,102*256};
            t.moving=g.untilShot>12 && step(a,goal,68);
            const int dx=p.x.raw()-a.x.raw(),dz=p.z.raw()-a.z.raw();
            a.facing=Angle{uint16_t(__builtin_abs(dx)>__builtin_abs(dz) ?
                (dx>0 ? 16384 : 49152) : dz<0 ? 32768 : 0)};
            continue;
        }
        if (i==2) {
            // Leave the last display after a pair or when flanked.
            if (p.z.raw()<room::p07) continue;
            if (t.bursts>=2 || p.z.raw()>=41*256) t.rush=2;
            const bool retreat=t.rush || a.x.raw()>7*256;
            const Goal post=retreat ? Goal{15*256,room::stairStart-256} : Goal{7*256,45*256};
            t.moving=g.untilShot>12 && step(a,post,64);
            a.facing=Angle{uint16_t(a.z<p.z ? 0 : 32768)};
            continue;
        }
        const auto& b=room::panels()[level::cameraPath::greenSlot];
        const bool reload=!i && g.untilShot>cycle-40;
        // Slip behind the green case after each pair. The rear patrol
        // investigates gunfire via the east opening, never across Stock.
        const bool rear=p.x.raw()>6*256;
        // A sound or approach to the far counter commits the patrol.
        // The other controller may own this post on the next tic.
        if (i && (shots || p.z.raw()>-11*256)) t.rush=120;
        const bool investigate=t.rush || t.bursts;
        Goal goal=i ? Goal{rear ? 11*256 : investigate ? -4*256 : 9*256,16*256} :
            Goal{reload ? b.x0-radius : b.x1+radius,
                 reload ? (b.z0+b.z1)/2 : b.z0-2*256};
        // The guard circles the exposed short end on entering cover.
        if (!i) {
            const int end=b.z0-radius;
            if (a.x.raw()!=goal.x && a.z.raw()>end) goal={a.x.raw(),end};
            else if (a.x.raw()!=goal.x) goal.z=end;
        }
        t.moving=alerted && (g.untilShot>12 || reload) && step(a,goal,i ? 58 : 96);
        t.underCover=reload && a.x.raw()<=b.x0-radius && a.z.raw()>=b.z0;
        if (t.underCover && t.duck<rise) ++t.duck;
        if (!t.underCover && t.duck) --t.duck;
        w.spritePlan.guardDrop[i]=t.duck*duckStep;
        a.facing=Angle{uint16_t(a.z<p.z ? 0 : 32768)};
    }
}
} // namespace shop
#ifdef SHOP_TEAM
#include "Kane.inl"
#endif
#endif
#endif
