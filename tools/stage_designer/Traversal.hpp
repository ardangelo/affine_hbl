#pragma once
// Host only. Intersect bounded rectangles and boxes independently of the
// renderer's room walk, fixed-point reciprocals and counter clipping.
#include "game/render/Elbow.hpp"
#include "math/division.hpp"
#include <algorithm>
#include <cmath>


namespace traversal {
using namespace turns::elbow;
using namespace trace;
struct Hit { double depth; int surface; };
inline Hit expected[80][120];
inline bool errors[80][120];

inline void reference() {
    const auto& v=eye;
    for (int i=0;i<120;++i) {
        // Cast from the same Q8 sample directions. Keep distances, box
        // intersections and the depth buffer independent of the game.
        const int q=((2*i-119)*fixedRatioQ16(1,v.focal))>>8;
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
            span(d,gate.bottom+2560,hole ? gate.top : gate.bottom,id);
        };
        face(true,-half,0,endWall,ArcadeWall);
        face(false,0,-half,wall,ArcadeWall);
        face(false,endWall,-half,wall,ArcadeWall);
        face(true,wall,0,std::max(north,endWall),Arch);
        face(false,center-half,wall,east,GalleryWall);
        face(true,east,center-half,north,GalleryWall);
        face(false,north,wall,shutterCenter+half,Door);
        for (int x:{shutterCenter-half,shutterCenter+half}) face(true,x,north,stockEnd,StockWall);
        face(false,stockEnd,shutterCenter-half,shutterCenter+half,StockWall);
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
            const int top=gate.bottom+512;
            span(first,top,gate.bottom,id);
            for (int j=0;j<80;++j) {
                const int dy=2*j+1-v.horizon;
                if (dy<=0) continue;
                double d=double(v.y-top)*v.focal/dy;
                auto& hit=expected[j][i];
                if (first<d && d<last && d<hit.depth) hit={d,id};
            }
        };
        rail(-half,wall,shop::firstRail,shop::firstRail+192,LowRail);
        rail(wall+shop::secondExit-gate.z-192,wall+shop::secondExit-gate.z,center-half,north,HighRail);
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
    s.reset(world,true);
    const int lane=(route/6)%3, gait=(route/2)%3;
    const unsigned camera=route%2 ? HandCam : 0;
    int peak=0,steps=0,turnsSeen=0,delay=0;
    bool reversed=false;
    for (int tic=0;tic<1200;++tic) {
        auto& p=world.actor(playerSlot);
        int z=p.z.raw();
        unsigned keys=Push;
        if (lane && tic<20) keys=lane==1 ? Left : Right;
        else if (!reversed && z>=profile::lastZ-6*256) {
            keys=Reload|Back;
            reversed=true;
        } else if (reversed && z<firstRail) break;
        else if (gait==1) keys|=Sprint;
        else if (gait==2 && !s.runner.travel && !s.runner.canVault &&
                 ((z>=path.start-512 && z<=shop::gate.z+768) ||
                  (z>=left.start-768 && z<=shutter.z+1024))) keys|=Aim;
        if (route>=18 && world.heading.elapsed==5 && !delay) {
            delay=1;
            s.recoil=5;
        }
        if (delay && delay<=5) keys=(delay++<=2 ? Back : 0);
        s.advance(world,keys|camera);
        if (world.heading.elapsed==1) ++turnsSeen;
        if (!world.heading.elapsed) delay=0;
        if (review>=0 && review!=tic) continue;
        world.Render(frame,lights,depth,&page);
        reference();
        auto diff=compare(page);
        const auto& diag=world.spriteDiagnostics;
        peak=std::max(peak,int(diag.peakCycles));
        ++steps;
        if (review==tic) {
            const auto feet=turns::elbow::position(p.x.raw(),p.z.raw());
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
        const int flags=(diag.droppedObjects ? 1 : 0) | (!diag.admittedObjects ? 2 : 0) |
            (world.diagnostics.rejectedHits ? 4 : 0) | (world.diagnostics.compositionConflicts ? 8 : 0);
        if (diff.count || flags) {
            std::printf("issue %d %d %d %d %d %d %d %d %d %d %d\n",route,tic,p.z.raw(),
                diff.count,diff.actual,diff.wanted,diff.x,diff.y,diag.peakCycles,page.entryCount,flags);
        }
    }
    std::printf("route %d %d %d %d\n",route,steps,peak,int(reversed && turnsSeen==4 && steps<1200));
    return review<0 ? 0 : 1;
}
}
