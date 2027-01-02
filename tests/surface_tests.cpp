// Compare packed Spectrum scenery and the matching per-column actor openings.
#include "game/render/Elbow.hpp"
#include "game/shop/Corner.hpp"
#include "game/shop/Encounter.hpp"
#include "system/Packed8.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
namespace e = turns::elbow;
RenderFrame frame;
LightingFrame lights;
MapDepthFrame depth;
ObjFrame page;
constexpr int subject=1667;

void draw(e::View eye,int distance=subject) {
    turns::beginBackdrop(page);
    e::draw(eye,distance,page,frame,lights,depth);
    assert(page.entryCount==12 && page.wallWordCount==304*8);
    assert(page.oam[0].affine==0 && page.oam[1].affine==128 &&
           page.oam[2].affine==128 && page.oam[3].affine==0);
}

const uint8_t* tile(int x,int y) {
    const int at=turns::columnOffset(x)+turns::bandOffset(y,turns::lowerOffset(x));
    return reinterpret_cast<const uint8_t*>(page.words+at);
}

void checkScenery() {
    // A tread used to expose a dark strip at screen x=158, y=138..143.
    constexpr int cx=e::shutterCenter, cz=e::north-e::shutter.z;
    draw({cx-11385,cz-14009,4096,0,1400,135,7});
    for (int y=69;y<72;++y) {
        const int tread=tile(78,y)[y&7];
        assert(tread && tile(79,y)[y&7]==tread && tile(80,y)[y&7]==tread);
    }
    for (int i=0;i<=16;++i) {
        // The DVD lightbox remains visible across the old centreline cutoff.
        draw({cx+256-32*i,cz-8136,4096,0,384,135,29});
        int green=0;
        for (int y=4;y<12;++y) for (int x=22;x<69;++x)
            green+=tile(x,y)[y&7]==59;
        assert(green>=69); // At least 276 screen pixels.

        // Climbing P08 changes ceiling depth but leaves its world origin fixed.
        const int height=384+40*i, z=cz-7290;
        draw({cx-4208-80*i,z,0,-4096,height,135,29});
        const auto& roof=frame.affine[0];
        const int stride=((e::ceilingY-height)*((65536+14)/29)+128)>>8;
        assert(depth.rows[0].frontQ16==((stride*135)>>8)*256);
        assert(roof.bg2Y+120*roof.bg2Pc==320*256+192+((13*(512+z+64*256))>>3));
    }
}

struct Column {
    uint8_t ink[80];
    unsigned stop,hits[8];
    e::RaySpan runner;
    unsigned count() const { return stop>>16; }
    bool sameDepths(const Column& b) const {
        if (stop!=b.stop) return false;
        for (unsigned k=0;k<count();++k)
            if ((hits[k]^b.hits[k])&65535) return false;
        return true;
    }
    bool matches(const Column& b,bool checkRunner=true) const {
        return stop==b.stop && !std::memcmp(hits,b.hits,count()*sizeof(*hits)) &&
            !std::memcmp(ink,b.ink,sizeof(ink)) &&
            (!checkRunner || !std::memcmp(&runner,&b.runner,sizeof(runner)));
    }
    void read(int x,int distance) {
        for (int y=0;y<80;y+=8) std::memcpy(ink+y,tile(x,y),8);
        const auto* ray=page.portal.words+x*e::stride;
        stop=ray[0];
        assert(count()<=8);
        unsigned previous=0;
        for (unsigned k=1;k<=count();++k) {
            const auto hit=k<e::stride ? ray[k] : e::sight[x].extra[k-e::stride];
            const unsigned d=hit&65535;
            assert(d>=previous && d<=(stop&65535) && (hit>>16)<=80);
            previous=d;
            hits[k-1]=hit;
        }
        runner=e::runner[x];
        assert(e::opening(page,x,distance,0).bottom==runner.bottom);
    }
};

unsigned draws,corners,overlaps,split,unequal,changed;

void checkPose(e::View eye) {
    static Column first[120];
    // Compare cold, partially cached and restored pages. A changed subject
    // depth invalidates visibility but cannot alter scenery or portal hits.
    for (int f=0;f<15;++f) {
        eye.doubled=f&1;
        std::memset(page.words,f+1,sizeof(page.words));
        const int distance=f==14 ? 0 : subject;
        draw(eye,distance);
        ++draws;
        for (int x=0;x<120;++x) {
            if (!f) {
                first[x].read(x,distance);
                overlaps+=first[x].count()>1;
            } else {
                Column current;
                current.read(x,distance);
                assert(current.matches(first[x],distance!=0));
            }
        }
    }
    for (int x=0;x<120;x+=2) {
        const auto& a=first[x];
        const auto& b=first[x+1];
        if (!a.sameDepths(b)) {
            // Crossing a vertical corner transfers one complete half-ray.
            assert((x && a.matches(first[x-1])) || (x+2<120 && b.matches(first[x+2])));
            ++corners;
        } else {
            for (unsigned k=0;k<a.count();++k) split+=a.hits[k]!=b.hits[k];
        }
        unequal+=a.runner.bottom!=b.runner.bottom;
        changed+=std::memcmp(a.ink,b.ink,sizeof(a.ink))!=0;
    }
}
}

int main(int argc,char** argv) {
    shop::prepareCorner();
    checkScenery();
    const bool sweep=argc==2 && !std::strcmp(argv[1],"--sweep");
    struct Pose { int x,z,y; };
    constexpr int cx=e::shutterCenter, cz=e::north-e::shutter.z;
    // Close views of corners and fixtures, plus the descent through the exit.
    constexpr Pose close[]={{cx-9540,cz-8620,1024},{cx-1597,cz-6016,384},
                            {cx-1142,cz-2546,384},{cx-9621,cz-7763,1024}};
    constexpr Pose route[]={{-5704,-18550,1053},{-5704,-17667,1045},{4849,-12092,373},
        {4781,-6802,403},{6690,2671,384},{9856,8820,962},{10316,10368,1013},
        {10518,21580,1008},{-3033,26919,977},{-13785,26827,1018}};
    constexpr int directions[][2]={{4096,0},{0,4096},{-4096,0},{0,-4096},
        {2896,-2896},{2896,2896},{-2896,-2896},{-2896,2896}};
    auto visit=[&](Pose p,int dx,int dz,int dy) {
        for (auto& dir:directions)
            for (int i=-8;i<=8;i+=sweep ? 1 : 8)
                for (int j=-7;j<=7;j+=sweep ? 1 : 7)
                    checkPose({p.x+i*dx,p.z+j*dz,dir[0],dir[1],p.y+i*dy,135+j,29-2*j});
    };
    for (auto p:close) visit(p,50,62,7);
    for (auto p:route) visit(p,70,160,12);
    assert(corners && overlaps && split && unequal && changed);
    std::printf("%u draws, %u corner transfers, %u multi-hit columns, %u split lips, "
                "%u split runner bounds, %u distinct colour pairs\n",
                draws,corners,overlaps,split,unequal,changed);
}
