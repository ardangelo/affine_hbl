// Read the exact 4bpp fragments sent to OBJ memory. A bright contact alone
// can otherwise hide dropped tiles on a nearly horizontal sweep.
#include "tools/play/host.cpp"
#include "game/render/Elbow.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
struct Point { int x,y; };
int distance(Point a,Point b) {
    return std::max(std::abs(a.x-b.x),std::abs(a.y-b.y));
}

Point sample(Point from,Point to,int j) {
    const int length=distance(from,to);
    auto step=[&](int delta) {
        const int offset=(2*j*std::abs(delta)+length)/(2*length);
        return delta<0 ? -offset : offset;
    };
    return {from.x+step(to.x-from.x),from.y+step(to.y-from.y)};
}

std::vector<Point> beam(const ObjFrame& page,bool clear=true) {
    std::vector<Point> result;
    unsigned last=hud::beamInk;
    bool faded=false;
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
            assert(ink>=last && ink<hud::beamInk+4);
            if (clear && result.empty()) assert(ink==hud::beamInk);
            faded|=ink>hud::beamInk;
            last=ink;
            result.push_back({x+j%8,y+j/8});
        }
    }
    if (clear && (!status.beamRange || status.beamRange>=10*256) && result.size()>16) assert(faded);
    return result;
}

int contact(const ObjFrame& page) {
    for (int i=0;i<page.actorCount;++i) {
        const auto& a=page.oam[i];
        if ((a.attr1&511)!=((status.aimX-3)&511) || (a.attr0&255)!=((status.aimY-3)&255)) continue;
        const int color=hud::sample((a.attr2&1023)*16+6,12);
        if (color==0x52df || color==0x255f || color==0x109f) return i;
    }
    return -1;
}

// Hold the projected grip and hit fixed. A longer weapon should
// leave a shorter beam between its muzzle and a distant target.
void compareReach(const ObjFrame& page) {
    auto span=[&](shop::Weapon weapon) {
        auto pose=status;
        pose.weapon=weapon;
        pose.aimX=8;
        pose.aimY=80;
        auto view=page;
        hud::effects(view,pose);
        return beam(view).size();
    };
    const auto pistol=span(shop::Pistol);
    if (page.gripUV&0x8000) {
        // The selected drawing owns the emitter. Changing the HUD weapon
        // alone must neither paint a replacement nor move the beam.
        for (auto gun:{shop::Rifle,shop::Shotgun,shop::Subgun}) assert(span(gun)==pistol);
    } else assert(span(shop::Rifle)<pistol && span(shop::Shotgun)<pistol);
}

void checkFlash(ObjFrame& flash,const ObjFrame& clear) {
    const auto lit=beam(flash), bare=beam(clear);
    assert(lit.size()==bare.size());
    for (unsigned i=0;i<lit.size();++i) assert(!distance(lit[i],bare[i]));
    if (flash.gripUV&0x8000) {
        // An authored flash is already in the OBJ. Suppressing HUD recoil
        // must leave both the beam and the rendered pixels unchanged.
        buildLightingOutput(lights,palette);
        renderSoftwareFrame(frame,palette,flash,pixels);
        const std::vector<uint32_t> shot(pixels,pixels+240*160);
        renderSoftwareFrame(frame,palette,clear,pixels);
        assert(std::equal(shot.begin(),shot.end(),pixels));
        return;
    }
    if (lit.empty()) return;
    // Check the composited pixel, not just overlapping tile bounds.
    // The muzzle is the farthest sample from the projected contact.
    const Point hit{status.aimX,status.aimY};
    const Point base=*std::max_element(lit.begin(),lit.end(),[&](Point a,Point b) {
        return distance(a,hit)<distance(b,hit);
    });
    if (distance(base,hit)<=1) return; // No space left for a flash.
    buildLightingOutput(lights,palette);
    auto color=[&](const ObjFrame& view) {
        renderSoftwareFrame(frame,palette,view,pixels);
        return pixels[base.y*240+base.x];
    };
    const auto combined=color(flash);
    // The underlying authored fire key may already contain white at this
    // pixel. A gold edge can be darker. Check the actual flash inks.
    assert(combined!=color(clear));
    assert(combined==0xff39b4eeu || combined==0xff73accdu); // gold and damage wash
    for (int i=0;i<flash.actorCount;++i) {
        auto& obj=flash.oam[i];
        if ((obj.attr0&0xc00)==0x400 && !(obj.attr2>>12))
            obj.attr0|=0x200; // Disable the translucent beam only.
    }
    assert(combined==color(flash));
}

void check(const ObjFrame& page) {
    auto points=beam(page);
    if (!status.laser) {
        assert(points.empty());
        return;
    }
    Point hit{status.aimX,status.aimY};
    if (unsigned(hit.x)>=240 || unsigned(hit.y)>=160) return;
    const int index=contact(page);
    if (status.beamRange) {
        assert(index>=0);
        const auto& dot=page.oam[index];
        assert((dot.attr1&511)==((hit.x-3)&511) && (dot.attr0&255)==((hit.y-3)&255));
        const int tile=(dot.attr2&1023)*16;
        const bool guard=status.lock>=0, near=status.beamRange<10*256;
        assert(hud::sample(tile+6,12)==(guard ? 0x52df : near ? 0x255f : 0x109f));
        int area=0;
        for (int p=0;p<64;++p) area+=hud::sample(tile+p/4,(p&3)*4)!=0;
        assert(area==(guard ? 9 : near ? 5 : 1));
    } else {
        // Open sky has no dot. An unobstructed beam still reaches the last sample.
        assert(index<0);
    }
    // Ordering by distance from the hit visits every major-axis pixel
    // exactly once even if the tile data itself is stored bottom to top.
    std::sort(points.begin(),points.end(),[&](Point a,Point b) {
        return distance(a,hit)<distance(b,hit);
    });
    const int gap=status.beamRange && (status.lock>=0 || status.beamRange<10*256);
    auto previous=hit;
    for (auto p:points) {
        const int step=distance(previous,hit)==0 ? gap+1 : 1;
        assert(distance(previous,p)==step && distance(p,hit)==distance(previous,hit)+step);
        previous=p;
    }
    // Find the end of the painted weapon independently of the laser.
    // Read opaque OBJ pixels on the line from the front glove to the hit.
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
        const int u=(page.gripUV&255)*2-63, v=((page.gripUV>>8)&63)*2-63;
        const Point grip{origin(x-(x>=256 ? 512 : 0),u*d-v*b),
                         origin(y-(y>128 ? 256 : 0),v*a-u*c)};
        const int length=distance(grip,hit);
        if (unsigned(grip.x)>=240 || unsigned(grip.y)>=160 || !length) return;
        auto painted=[&](Point p) {
            for (int t=0;t<i;++t) {
                const auto& b=page.oam[t];
                if ((b.attr0&0xff00) || (b.attr2>>12)!=(o.attr2>>12)) continue;
                const int u=(p.x-(b.attr1&511))&511,v=(p.y-(b.attr0&255))&255;
                if (u>=8 || v>=8) continue;
                const int word=((b.attr2&1023)-FirstStreamTile)*8;
                if (word<page.wallWordCount || word>=page.wallWordCount+page.fragmentWords) continue;
                const int source=(b.attr1&0x1000) ? 7-u : u;
                if ((page.words[word+v]>>(4*source))&15) return true;
            }
            return false;
        };
        int barrel=0;
        while (barrel<length && painted(sample(grip,hit,barrel))) ++barrel;
        const bool complete=page.gripUV&0x8000;
        if (complete) assert(barrel==0);
        else assert(barrel<length && barrel<=48 && (length==1 || barrel>0));
        for (int j=barrel;j<length;++j) assert(!painted(sample(grip,hit,j)));

        Point emitter=sample(grip,hit,barrel);
        const int dx=hit.x-grip.x, dy=hit.y-grip.y;
        if (!complete && length-barrel>1) {
            if (std::abs(dy)<=std::abs(dx)) emitter.y+=2;
            else {
                const bool left=dx ? dx<0 : a<0;
                emitter.x+=left==(dy<0) ? -2 : 2;
            }
        }
        const int span=distance(emitter,hit);
        int count=0;
        for (int j=0;j<span-gap;++j) {
            const auto p=sample(emitter,hit,j);
            if (unsigned(p.x)>=240 || unsigned(p.y)>=160) continue;
            assert(count<int(points.size()) && !distance(p,points[points.size()-1-count]));
            ++count;
        }
        assert(count==int(points.size()));
        return;
    }
    assert(false && "missing runner");
}
}

int main(int argc,char** argv) {
    const bool skyline=argc==2 && !std::strcmp(argv[1],"laser/sky");
    using namespace shop;
    std::vector<unsigned> route;
    unsigned keys,tics;
    while (std::scanf("%u%u",&keys,&tics)==2) route.insert(route.end(),tics,keys);
    for (unsigned cam:{0u,unsigned(HandCam)}) {
        for (int gun=Unarmed;gun<WeaponCount;++gun) {
            restart();
            while (status.weapon!=gun) status.equip(*world,1);
            int active=0, crossings=0;
            bool aboveRoof=false;
            for (unsigned input:route) {
                advance(input|cam);
                world->Render(frame,lights,depth,&objects);
                status.project(*world);
                Session session{};
                session.mode=Running;
                session.status=status;
                auto shown=objects, hidden=objects, clear=objects, blocked=objects;
                hud::draw(shown,session);
                session.hideHud=true;
                hud::draw(hidden,session);
                hud::effects(objects,status);
                assert(hidden.entryCount==objects.entryCount && hidden.fragmentWords==objects.fragmentWords);
                // The pistol sweep clears the guard before crossing the
                // roofline twice. Check the actual depth-tested pixels too.
                if (skyline && gun==Pistol && status.pitch>0) {
                    assert(status.laser && unsigned(status.aimX)<240 && unsigned(status.aimY)<160);
                    check(objects);
                    const bool sky=status.beamRange==0;
                    if (sky!=aboveRoof) ++crossings;
                    aboveRoof=sky;
                }
                if (status.laser && unsigned(status.aimX)<240 && unsigned(status.aimY)<160) {
                    // A control with unobstructed rays must still draw the full stroke.
                    auto& scene=turns::elbow::laserView;
                    for (auto& ray:scene.rays) ray=1;
                    hud::effects(blocked,status);
                    assert(contact(blocked)<0 && beam(blocked,false).empty());
                    for (auto& ray:scene.rays) ray=65535;
                    for (auto& row:depth.rows) row.frontQ16=32767*256;
                    if (gun==Pistol && !active) compareReach(clear);
                    if (status.recoil>=3) {
                        // Keep the same recoil pose, removing only the
                        // flash. It must not push the beam forward.
                        auto flash=clear;
                        hud::effects(flash,status);
                        session.status.recoil=0;
                        hud::effects(clear,session.status);
                        checkFlash(flash,clear);
                    } else hud::effects(clear,status);
                    check(clear);
                    const auto line=beam(clear);
                    for (const auto* view:{&shown,&hidden,&objects}) {
                        assert((contact(*view)>=0)==(contact(objects)>=0));
                        for (auto p:beam(*view,false)) {
                            // A hidden large glyph no longer owns the last pixel.
                            if (contact(*view)<0 && contact(clear)>=0 &&
                                distance(p,{status.aimX,status.aimY})==1) continue;
                            assert(std::any_of(line.begin(),line.end(),[&](Point q){return !distance(p,q);}));
                        }
                    }
                } else check(objects);
                active+=status.laser;
            }
            if (skyline && gun==Pistol) assert(crossings==2);
            assert(bool(active)==(gun!=Unarmed));
        }
    }
}
