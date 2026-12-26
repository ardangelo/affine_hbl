// Read the exact 4bpp fragments sent to OBJ memory. A bright contact alone
// can otherwise hide dropped tiles on a nearly horizontal sweep.
#include "tools/play/host.cpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
struct Point { int x,y; };
int distance(Point a,Point b) {
    return std::max(std::abs(a.x-b.x),std::abs(a.y-b.y));
}

std::vector<Point> beam(const ObjFrame& page) {
    std::vector<Point> result;
    for (int i=0;i<page.actorCount;++i) {
        const auto& a=page.oam[i];
        if ((a.attr0&0xc00)!=0x400 || a.attr2>>12) continue;
        int x=a.attr1&511,y=a.attr0&255;
        if (x>=256) x-=512;
        if (y>=160) y-=256;
        const unsigned word=((a.attr2&1023)-FirstStreamTile)*8;
        assert(word>=page.wallWordCount && word+8<=unsigned(page.wallWordCount+page.fragmentWords));
        for (int j=0;j<64;++j) {
            const auto ink=(page.words[word+j/8]>>(4*(j%8)))&15;
            if (!ink) continue;
            assert(ink==hud::beamInk);
            result.push_back({x+j%8,y+j/8});
        }
    }
    return result;
}

void check(const ObjFrame& page) {
    auto points=beam(page);
    if (!status.laser) {
        assert(points.empty());
        return;
    }
    Point hit{status.aimX,status.aimY};
    if (unsigned(hit.x)>=240 || unsigned(hit.y)>=160) return;
    const auto& dot=page.oam[0];
    assert((dot.attr1&511)==((hit.x-3)&511) && (dot.attr0&255)==((hit.y-3)&255));
    assert(hud::sample((dot.attr2&1023)*16+6,12)==0x67ff);
    // Ordering by distance from the hit visits every major-axis pixel
    // exactly once even if the tile data itself is stored bottom to top.
    std::sort(points.begin(),points.end(),[&](Point a,Point b) {
        return distance(a,hit)<distance(b,hit);
    });
    auto previous=hit;
    for (auto p:points) {
        assert(distance(previous,p)==1 && distance(p,hit)==distance(previous,hit)+1);
        previous=p;
    }
    // Map the other endpoint back through the actual runner matrix. One
    // screen pixel of rounding is allowed at the muzzle texel center.
    for (int i=0;i<page.actorCount;++i) {
        const auto& o=page.oam[i];
        if ((o.attr0&0xc300)!=0x300 || o.attr1>>14!=3 || (o.attr2&1023u)-RunnerTile>=128) continue;
        const auto* m=page.oam+4*((o.attr1>>9)&31);
        const int x=o.attr1&511,y=o.attr0&255;
        const int dx=previous.x-(x+64-(x>=256 ? 512 : 0));
        const int dy=previous.y-(y+64-(y>128 ? 256 : 0));
        const int u=(m[0].affine*dx+m[1].affine*dy+8192)>>8;
        const int v=(m[2].affine*dx+m[3].affine*dy+8192)>>8;
        assert(page.muzzleUV && distance({u,v},{page.muzzleUV&255,page.muzzleUV>>8})<=1);
        return;
    }
    assert(false && "missing runner");
}
}

int main() {
    using namespace shop;
    std::vector<unsigned> route;
    unsigned keys,tics;
    while (std::scanf("%u%u",&keys,&tics)==2) route.insert(route.end(),tics,keys);
    for (unsigned cam:{0u,unsigned(HandCam)}) {
        for (int gun=Unarmed;gun<WeaponCount;++gun) {
            restart();
            while (status.weapon!=gun) status.equip(*world,1);
            int active=0;
            for (unsigned input:route) {
                advance(input|cam);
                world->Render(frame,lights,depth,&objects);
                status.project(*world);
                Session session{};
                session.mode=Running;
                session.status=status;
                auto shown=objects, hidden=objects;
                hud::draw(shown,session);
                session.hideHud=true;
                hud::draw(hidden,session);
                hud::effects(objects,status);
                assert(hidden.entryCount==objects.entryCount && hidden.fragmentWords==objects.fragmentWords);
                check(shown);
                check(hidden);
                check(objects);
                active+=status.laser;
            }
            assert(bool(active)==(gun!=Unarmed));
        }
    }
}
