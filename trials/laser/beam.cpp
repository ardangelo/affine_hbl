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
    // The projected hand is the beginning of one uninterrupted line.
    // Check actual OBJ pixels, including the opaque weapon, instead of
    // accepting a red beam that merely touches the end of a painted gun.
    for (int i=0;i<page.actorCount;++i) {
        const auto& o=page.oam[i];
        if ((o.attr0&0xc300)!=0x300 || o.attr1>>14!=3 || (o.attr2&1023u)-RunnerTile>=128) continue;
        const auto* m=page.oam+4*((o.attr1>>9)&31);
        assert(page.gripUV);
        const int a=m[0].affine,b=m[1].affine,c=m[2].affine,d=m[3].affine;

        const int det=a*d-b*c;
        auto origin=[&](int offset,int n) {
            return offset+64+((int(int64_t(n)*65536/det)+256)>>9);
        };
        const int x=o.attr1&511, y=o.attr0&255;
        const int center=x+64-(x>=256 ? 512 : 0);
        if (status.runner.close) {
            assert((a<0)==(hit.x<center));
        } else assert((a<0)==world->spritePlan.mirrorAim());
        const int u=(page.gripUV&255)*2-63, v=(page.gripUV>>8)*2-63;
        const Point grip{origin(x-(x>=256 ? 512 : 0),u*d-v*b),
                         origin(y-(y>128 ? 256 : 0),v*a-u*c)};
        const int length=distance(grip,hit);
        if (unsigned(grip.x)>=240 || unsigned(grip.y)>=160 || !length) return;
        assert(int(points.size())<=length);
        const int barrel=length-int(points.size());
        assert(barrel<=48 && (length==1 || barrel>0));
        const int dx=hit.x-grip.x, dy=hit.y-grip.y;
        for (auto p:points)
            assert(2*std::abs((p.x-grip.x)*dy-(p.y-grip.y)*dx)<=length);
        for (int j=0;j<barrel;++j) {
            auto step=[&](int delta){
                const int offset=(2*j*std::abs(delta)+length)/(2*length);
                return delta<0 ? -offset : offset;
            };
            const Point p{grip.x+step(dx),grip.y+step(dy)};
            bool ink=false;
            for (int t=1;t<i;++t) {
                const auto& b=page.oam[t];
                if ((b.attr0&0xff00) || (b.attr2>>12)!=(o.attr2>>12)) continue;
                const int u=(p.x-(b.attr1&511))&511,v=(p.y-(b.attr0&255))&255;
                if (u>=8 || v>=8) continue;
                const int word=((b.attr2&1023)-FirstStreamTile)*8;
                if (word<page.wallWordCount || word>=page.wallWordCount+page.fragmentWords) continue;
                const int source=(b.attr1&0x1000) ? 7-u : u;
                if ((page.words[word+v]>>(4*source))&15) ink=true;
            }
            assert(ink && "barrel centerline must meet the beam");
        }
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
