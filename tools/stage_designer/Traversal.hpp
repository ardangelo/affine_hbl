#pragma once
// Host only. Intersect bounded rectangles and boxes independently of the
// renderer's room walk, fixed-point reciprocals and counter clipping.
#include "game/render/Elbow.hpp"
#include "math/division.hpp"
#include <algorithm>
#include <cmath>


namespace traversal {
using namespace turns::elbow;
using namespace audit;
struct Hit { double depth; int surface; };
inline Hit expected[80][120];
inline bool errors[80][120];

inline void reference() {
    const auto& v=eye;
    for (int i=0;i<120;++i) {
        // Cast from the same Q8 sample directions. Keep distances, box
        // intersections and the depth buffer independent of the game.
        const int sample=paired(i,v.doubled) ? 2*(i&~1)+1 : 2*i;
        const int q=((sample-119)*fixedRatioQ16(1,v.focal))>>8;
        const double dx=((v.sine*256+v.cosine*q)>>12)/256.;
        const double dz=((v.cosine*256-v.sine*q)>>12)/256.;
        for (auto& row:expected) row[i]={1e9,Plane};
        auto span=[&](double d,double top,double bottom,int id) {
            if (d<=0) return;
            const double first=v.horizon+(v.y-top)*v.focal/d;
            const double end=v.horizon+(v.y-bottom)*v.focal/d;
            for (int j=0;j<80;++j) {
                auto& hit=expected[j][i];
                if (first<=2*j+1 && 2*j+1<end && d<hit.depth) hit={d,id};
            }
        };
        auto face=[&](bool xAxis,int plane,int a,int b,int id) {
            const double dir=xAxis ? dx : dz;
            if (!dir) return;
            const double d=(plane-(xAxis ? v.x : v.z))/dir;
            const double u=xAxis ? v.z+d*dz : v.x+d*dx;
            if (u<a || u>b) return;
            const bool hole=(id==Arch && u>=nearJamb && u<farJamb) ||
                (id==Door && u>=shutterCenter+shutter.left && u<shutterCenter+shutter.right);
            const int base=id==StockWall ? physicalGroundAt(int(xAxis ? u : plane)) : gate.bottom;
            span(d,ceilingY,hole ? gate.top : base,id);
        };
        for (const auto& panel:walls) {
            // Cast a whole partition once. The hole test above checks
            // the lintel separately from the panels on either side.
            if (panel.x0==wall && panel.x1==wall) {
                if (panel.y0==gate.top) face(true,wall,westEnd,westTop,Arch);
            } else if (panel.z0==north && panel.z1==north) {
                if (panel.y0==shutter.top) face(false,north,wall,east,Door);
            } else {
                if (panel.z0==stockEnd && v.z>=stockEnd) continue;
                const int id=panel.x1<=wall ? ArcadeWall : panel.z0>=north ? StockWall : GalleryWall;
                if (panel.x0==panel.x1) {
                    const int end=panel.z1==stockEnd && v.z>=stockEnd ? stockEnd+2*half : panel.z1;
                    face(true,panel.x0,panel.z0,end,id);
                } else face(false,panel.z0,panel.x0,panel.x1,id);
            }
        }
        for (const auto& p:level::cameraPath::partitions) {
            if (v.cutaway&(1u<<(&p-level::cameraPath::partitions))) continue;
            const int x0=p.x0+shutterCenter, x1=p.x1+shutterCenter;
            const int z0=p.z0+north-shutter.z, z1=p.z1+north-shutter.z;
            face(true,x0,z0,z1,StockWall);
            face(true,x1,z0,z1,StockWall);
            face(false,z0,x0,x1,StockWall);
            face(false,z1,x0,x1,StockWall);
        }
        auto rail=[&](int x0,int x1,int z0,int z1,int id) {
            double first=0,last=1e9;
            auto slab=[&](int a,int b,int pos,double dir) {
                if (!dir) return pos>=a && pos<=b;
                double lo=(a-pos)/dir,hi=(b-pos)/dir;
                if (lo>hi) std::swap(lo,hi);
                first=std::max(first,lo);
                last=std::min(last,hi);
                return last>first;
            };
            if (!slab(x0,x1,v.x,dx) || !slab(z0,z1,v.z,dz)) return;
            const int top=railY;
            span(first,top,gate.bottom,id);
            for (int j=0;j<80;++j) {
                const int dy=2*j+1-v.horizon;
                if (dy<=0) continue;
                double d=double(v.y-top)*v.focal/dy;
                auto& hit=expected[j][i];
                if (first<d && d<last && d<hit.depth) hit={d,id};
            }
        };
        for (const auto& box:counters)
            rail(box.x0,box.x1,box.z0,box.z1,box.x1<=wall ? LowRail : HighRail);
    }
}

// Ignore one sample of edge quantization. Interior disagreements are
// actionable even if the two materials happen to use the same palette.
struct Difference { int count=0, actual=0, wanted=0, x=0,y=0; };
inline Difference compare(const ObjFrame& page) {
    // Verify the final transposed 32x32 OBJ tiles as well as the span
    // annotations. Index zero actually exposes the affine background.
    for (int y=0;y<80;++y) for (int x=0;x<120;++x) {
        const int block=(y/32)*4+x/32;
        const int tile=(x%32/8)*4+y%32/8;
        const unsigned word=page.words[(block*16+tile)*8+(x%8)];
        if (!((word>>(4*(y%8)))&15)) owner[y][x]=Plane;
    }
    Difference result;
    for (int y=0;y<80;++y) for (int x=0;x<120;++x) {
        const auto hit=expected[y][x];
        const int id=owner[y][x];
        errors[y][x]=false;
        if (hit.surface==id) {
            if (id==Plane || id>=LowRail || std::abs(hit.depth-distance[y][x])<64+hit.depth*.03) continue;
        }
        bool edge=false;
        for (int j=std::max(0,y-1);j<=std::min(79,y+1);++j)
            for (int i=std::max(0,x-1);i<=std::min(119,x+1);++i)
                edge |= expected[j][i].surface!=hit.surface || owner[j][i]!=id;
        if (edge) continue;
        errors[y][x]=true;
        if (!result.count) result={0,id,hit.surface,x*2,y*2};
        ++result.count;
    }
    return result;
}
}

namespace traversal {
// Independently intersect the centre ray with the authored profile.
// For each span solve the continuous height equation. Treat a vertical
// riser as a bounded Z plane rather than interpolating across its edge.
inline double floorStride(int dy) {
    if (eye.z<north && (eye.x<wall || eye.cosine<=0))
        return double(eye.y-gate.bottom)/dy;
    const double from=eye.z+shutter.z-north;
    const double delta=eye.focal*eye.cosine/4096.;
    double best=1e9;
    auto span=[&](double a,double b,int lo,int hi) {
        if (a==b) {
            if (!delta) return;
            const auto t=(a-from)/delta;
            const double y=eye.y-dy*t;
            if (t>0 && y>=hi && y<=lo) best=std::min(best,t);
            return;
        }
        const double m=(hi-lo)/(b-a);
        if (!delta && (from<a || from>=b)) return;
        if (dy+m*delta==0) return;
        const double t=(eye.y-lo-m*(from-a))/(dy+m*delta);
        const double z=from+t*delta;
        if (t>0 && z>=a-1e-6 && z<=b+1e-6) best=std::min(best,t);
    };
    int y=gate.bottom,prev=-1000000;
    for (const auto& g:level::cameraPath::grades) {
        if (!g.steps) {
            span(prev,g.z0,y,y);
            span(g.z0,g.z1,g.y0,g.y1);
            y=g.y1;
            prev=g.z1;
        } else for (int j=0;j<g.steps;++j) {
            const int z=g.z0+128+256*j;
            span(prev,z,y,y);
            span(z,z,y,y-64);
            y-=64;
            prev=z;
        }
    }
    span(prev,1000000,y,y);
    return best;
}
inline bool matchesLip(int dy) {
    if (eye.sine || eye.doubled) return false;
    auto matches=[&](int z,int y) {
        const int distance=(z-shutter.z+north-eye.z)*(eye.cosine<0 ? -1 : 1);
        return distance>0 && std::ceil(double(eye.y-y)*eye.focal/distance)==dy;
    };
    for (const auto& g:level::cameraPath::grades) {
        if (!g.steps && (matches(g.z0,g.y0) || matches(g.z1,g.y1))) return true;
        for (int j=0;j<g.steps;++j)
            if (matches(g.z0+128+256*j,g.y0-j*64)) return true;
    }
    return false;
}

// Check the affine result at the exposed ends of every span. Affine
// error is linear within a row, so bounds and phase at both ends
// constrain every intermediate sample. The hardware truncates PA/PC
// to Q8, introducing up to 60/256 texel at either edge.
inline int planes(const RenderFrame& frame,const LightingFrame& lights,const MapDepthFrame& depths) {
    int flags=0;
    for(int y=0;y<160;++y) {
        const int source=eye.doubled ? y&~1 : y;
        const int dy=source-eye.horizon;
        const double ground=dy>0 || (eye.y<=gate.bottom && eye.cosine<0) ?
                            floorStride(dy) : 1e9;
        const bool roof=dy<0 && ground==1e9;
        const double step=roof ? double(ceilingY-eye.y)/-dy : ground;
        const auto& a=frame.affine[y];
        const auto& line=lights.rows[y];
        const int base=(roof ? 256 : 0);
        const double u=4*(eye.x+eye.sine*step*eye.focal/4096.);
        const double v=4*(eye.z+eye.cosine*step*eye.focal/4096.);
        const double pa=step*eye.cosine/1024., pc=-step*eye.sine/1024.;
        const bool badDepth=std::abs(depths.rows[y].frontQ16/256.-step*eye.focal)>8;
        if (!roof && !a.bg2Pa && !a.bg2Pc && !line.front.bank &&
            (a.bg2X>>8)>=256 && (a.bg2X>>8)<512 && a.bg2Y==320*256) {
            if (!matchesLip(dy) || badDepth) flags|=512;
            continue;
        }
        const int factor=line.front.bank ? 1 : 2;
        const int pad=factor==2 ? 16*256 : 0;
        const int expectedBank=step>=32 ? 0 : step>=23 ? 2-roof : 1+roof;
        const bool wrongBank=line.front.bank!=expectedBank &&
            std::min(std::abs(step-32),std::abs(step-23))>.1;
        for(int i=0;i<120;++i) {
            if(owner[y/2][i]!=Plane) continue;
            if(i>0 && i<119 && owner[y/2][i-1]==Plane && owner[y/2][i+1]==Plane) continue;
            for(int column : {2*i,2*i+1}) {
                const int x=eye.doubled ? column&~3 : column;
                const int tu=a.bg2X+a.bg2Pa*x,tv=a.bg2Y+a.bg2Pc*x;
                const bool sample=wrongBank || (tu>>8)<base || (tu>>8)>=base+256 ||
                                  (tv>>8)<320 || (tv>>8)>=512;
                // The native patch can use earlier Stockroom repeats.
                // Select the same row using the actual fixed-point depth.
                const int z=eye.z+((eye.cosine*(depths.rows[y].frontQ16>>8))>>12);
                const int periods=z<0 && factor==2 ? ((z+2048)>>11) :
                    std::max(0,(z-(factor==2 ? 54 : 30)*256)/(8*256));
                const int repeat=periods*32*256/factor;
                const bool projection=badDepth ||
                    std::abs((tu-base*256-pad)*factor-16*1024-u-pa*(x-120))>160 ||
                    std::abs((tv-320*256-pad+repeat)*factor-2*1024-v-pc*(x-120))>160;
                if(projection || sample) {
                    flags|=(projection ? 512 : 0)|(sample ? 1024 : 0);
                    errors[y/2][i]=true;
                }
            }
        }
    }
    return flags;
}
// One deterministic trip per lane, pace and camera. The review command
// reconstructs the exact tic rather than teleporting to a saved camera.
inline int run(int route,int review) {
    using namespace shop;
    static World world;
    static RenderFrame frame;
    static LightingFrame lights;
    static MapDepthFrame depth;
    static ObjFrame page;
    static PaletteFrame palette;
    static uint32_t pixels[240*160];
    prepareCorner();
    Status s{};
    s.reset(world);
    // Let guards move, but hold shots until the traversal audit ends.
    for (auto& guard:s.enemies) guard.untilShot=2401;
    const int lane=route<18 ? (route/6)%3 : 0, gait=route<20 ? (route/2)%3 : 0;
    int strafe=0,lastX=0,stopped=0;
    View lastEye{};
    const unsigned camera=route%2 ? HandCam : 0;
    int peak=0,steps=0,turnsSeen=0,delay=0;
    bool reversed=false;
    for (int tic=0;tic<2400;++tic) {
        auto& p=world.actor(playerSlot);
        int z=p.z.raw();
        unsigned keys=Push;
        if (lane && tic<19) keys=lane==1 ? Left : Right;
        else if (!reversed && z==stockContact) {
            keys=Reload|Back;
            reversed=true;
        } else if (reversed && z<firstRail) break;
        else if (gait==1) keys|=Sprint;
        else if (gait==2 && !(tic%4) && !s.runner.travel && !s.runner.canVault &&
                 ((z>=path.start-512 && z<=shop::gate.z+768) ||
                  (z>=left.start-768 && z<=shutter.z+1024))) keys|=Aim;
        // Walk the two aisles past the café island, kitchen and DVD
        // rack. Cross between lanes in the clear landings on both trips.
        if (world.heading.leg==2 && !world.heading.orbit && z>=shutter.z+384 &&
            keys&Push) {
            const int lane=z<46*256 ? 0 : z<70*256 ? 5 : z<82*256 ? -5 : z<101*256 ? 0 : 5;
            const int dx=lane*256-p.x.raw();
            if (std::abs(dx)>80)
                keys=(dx>0)!=world.heading.backward ? Right : Left;
        }
        // Enter the return at either jamb. Cross to that lane under
        // player input after the vault, with no camera or body resets.
        if (route>=20 && route<24 && reversed && world.heading.leg==1 && z<shop::gate.z &&
            strafe<22 && !world.heading.elapsed) {
            keys=route<22 ? Right : Left;
            ++strafe;
        }
        // Reach the second landing from both edges and the former
        // stuck lane. Strafe only after the second vault has landed.
        if (route>=24 && route<30 && !reversed && world.heading.leg==1 &&
            z>secondExit && !s.runner.travel && strafe<(route<26 ? 10 : route<28 ? 21 : 34)) {
            keys=route<28 ? Left : Right;
            ++strafe;
        }
        if (route>=30 && reversed && world.heading.leg==2 && z<shutter.z-256 &&
            !world.heading.elapsed && strafe<6) {
            keys=route<32 ? Right : Left;
            ++strafe;
        }
        if ((route==18 || route==19) && world.heading.elapsed==5 && !delay) {
            delay=1;
            s.recoil=5;
        }
        if (delay && delay<=5) keys=(delay++<=2 ? Back : 0);
        const auto& h=world.heading;
        const int leg=h.leg;
        const auto before=position(leg,p.x.raw(),z);
        const bool wasTurning=h.elapsed, wasOrbiting=h.orbit;
        if ((keys&Push) && s.runner.canVault && (s.runner.landing<z)==h.backward)
            keys=s.cover.attached==Rail ? (s.cover.held ? 0 : Push|Action) : Action;
        s.advance(world,keys|camera);
        const auto feet=position(h.leg,p.x.raw(),p.z.raw());
        const bool turning=wasTurning || h.elapsed;
        const bool orbiting=wasOrbiting || h.orbit;
        if (world.heading.elapsed==1) ++turnsSeen;
        if (!world.heading.elapsed) delay=0;
        if (review>=0 && review!=tic) continue;
        world.Render(frame,lights,depth,&page);
        reference();
        auto diff=compare(page);
        const int sampling=planes(frame,lights,depth);
        const auto& diag=world.spriteDiagnostics;
        peak=std::max(peak,int(diag.peakCycles));
        ++steps;
        if (review==tic) {
            const int32_t pose[]={p.z.raw(),feet.x,feet.z,eye.x,eye.z,eye.cosine,eye.sine,
                                  diag.peakCycles,page.entryCount,diff.count};
            std::fwrite(pose,sizeof pose,1,stdout);
            buildLightingOutput(lights,palette);
            renderSoftwareFrame(frame,palette,page,pixels);
            constexpr uint32_t colors[]={0xff312429,0xff987555,0xffc69670,0xffaf90cc,
                                         0xffa55fee,0xffce72e3,0xff99ad23,0xffbecd51};
            for (int i=0;i<240*160;++i)
                if (errors[i/240/2][i%240/2]) pixels[i]=0xff3232ff;
            std::fwrite(pixels,sizeof pixels,1,stdout);
            for (int i=0;i<240*160;++i)
                pixels[i]=colors[expected[i/240/2][i%240/2].surface];
            std::fwrite(pixels,sizeof pixels,1,stdout);
            return 0;
        }
        if (!turning && !orbiting && keys&Push && !s.runner.travel && !s.runner.canVault &&
            before.x==feet.x && before.z==feet.z) ++stopped;
        else stopped=0;
        int flags=(stopped>=3 ? 2048 : 0) | sampling | (diag.droppedObjects ? 1 : 0) | (!diag.admittedObjects ? 2 : 0) |
            (world.diagnostics.rejectedHits ? 4 : 0) | (world.diagnostics.compositionConflicts ? 8 : 0);
        if (wrongPanel) flags|=16;
        {
            // Compare physical coordinates across the change of chart.
            const int dx=feet.x-before.x,dz=feet.z-before.z;
            if (turning && h.duration==10) {
                // Both components may advance through a moving bend. A
                // release or the inside rail can bring the runner to rest.
                const int incoming=(leg==1 ? dx : dz)*(h.backward ? -1 : 1);
                const int outgoing=(leg==1 ? -dz : dx)*(leg==int(h.backward) ? 1 : -1);
                if (incoming<0 || outgoing<0 || dx*dx+dz*dz>128*128 ||
                    ((dx || dz) && s.runner.motion==play::Stand)) flags|=32;
            } else if ((turning || orbiting) ? dx || dz || s.runner.motion!=play::Stand :
                       !(keys&(Left|Right)) && (leg==1 ? dz : dx)) flags|=32;
            const auto pt=eye.relative(feet);
            const bool cutaway=h.leg==2 && h.backward && world.camera.z.raw()<profile::lastZ &&
                (h.orbit ? eye.cosine<0 && eye.z<=feet.z+5*256 :
                 eye.cosine==-4096 && eye.z==feet.z+viewConfig.minimum);
            const bool inside=eye.x<wall ? eye.x>-half && eye.z>0 && eye.z<endWall :
                eye.z<north ? eye.x<east && eye.z>(eye.x<recess ? aisle : southWall) :
                (eye.z<stockEnd || cutaway) && std::abs(eye.x-shutterCenter)<half;
            if (pt.z<viewConfig.minimum-4 || !inside) flags|=64;
            if (pt.z>0) {
                const auto& pose=world.spritePlan;
                const int lift=pose.raise && pose.raise<8 ? (8-pose.raise)*12 : 0;
                const int x=pt.x+(pose.raise ? pose.swayX+pose.yaw/16 : 0);
                const int y=p.y.raw()+pose.subjectLiftQ8+
                    (pose.raise ? pose.swayY+pose.pitch/12-lift : 0);
                const int sx=120+int(std::round(double(x)*eye.focal/pt.z));
                const int sy=eye.horizon+int(std::round(double(eye.y-y)*eye.focal/pt.z));
                if (!subject.valid || subject.shear || std::abs(subject.x-sx)>1 ||
                    std::abs(subject.y-sy)>1 || (!s.runner.zoom && sy>155)) flags|=128;
                if ((turning || orbiting) && lastEye.focal) {
                    const int cross=lastEye.cosine*eye.sine-lastEye.sine*eye.cosine;
                    const int dot=lastEye.cosine*eye.cosine+lastEye.sine*eye.sine;
                    if ((turning && (leg==1 ? -cross : cross)<0) || dot<15500000 ||
                        std::abs(sx-lastX)>20) flags|=256;
                }
                lastX=sx;
            }
        }
        lastEye=eye;
        if (diff.count || flags) {
            std::printf("issue %d %d %d %d %d %d %d %d %d %d %d\n",route,tic,p.z.raw(),
                diff.count,diff.actual,diff.wanted,diff.x,diff.y,diag.peakCycles,page.entryCount,flags);
        }
    }
    std::printf("route %d %d %d %d\n",route,steps,peak,int(reversed && turnsSeen==4 && steps<2400));
    return review<0 ? 0 : 1;
}
}
