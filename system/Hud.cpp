#include "Hud.hpp"
#include "game/shop/Itinerary.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/Elbow.hpp"
#ifdef SYS_GBA
#include "system/GBA.hpp"
#include "system/System.hpp"
#endif
#include "system/Optimize.hpp"
#include "system/ActorTiles.hpp"
#include "math/division.hpp"
#include "game/render/Barrels.hpp"

namespace hud {
using namespace shop;
namespace {
// No joined strips in this map. Bank 0 and the tail above both OBJ streams are free.
static_assert(!generated::profile::joined);
constexpr unsigned base = FirstStreamTile + (WallWordCapacity + FragmentWords) / 8;
enum Color { ClearPixel, Ink, Cream, Ice, Red, Gold, Dim, Scarlet, Wine };
constexpr uint16_t palette[] = {0,0x0c41,0x6fbf,0x77ef,0x313f,0x2eff,0x3548,0x043f,0x043b,
                               beamRamp[0],beamRamp[1],beamRamp[2],beamRamp[3],0x109f,0x255f,0x52df};
static_assert(palette[beamInk]==beamRamp[0]);
enum Icon {
    Blank = 36, Health, Round, Empty, Alert, Accent, Spark, Chips,
    Aim, Lock, Hit, Wait, Open, Danger, Solid, Dust, Progress = Solid + 9, Drop = Progress + 9, Fleck, Count, Strike=Progress, Fade=Progress+1
};
#ifdef SHOP_TEAM
// The blank glyph is unused. Give its tile and the dim-pip ink to the
// teammate marker without claiming another HUD tile or OBJ color bank.
constexpr uint16_t allyGreen=0x23e6;
static_assert(base + Blank == KaneMarker);
#endif
struct Tiles {
    uint16_t data[Count][16]{};
    constexpr void dot(int tile, int x, int y, int color) {
        auto& word = data[tile][y*2 + x/4];
        const int shift = 4 * (x%4);
        word = (word & ~(15 << shift)) | (color << shift);
    }
    constexpr Tiles() {
        // Five columns per glyph, top pixel in the low bit.
        constexpr uint8_t font[][5] = {
            {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
            {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
            {65,65,127,65,65},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
            {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
            {62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
            {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
            {7,8,112,8,7},{97,81,73,69,67},
            {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
            {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,48},{1,113,9,5,3},
            {54,73,73,73,54},{6,73,73,73,62}
        };
        for (int t=0; t<Count; ++t)
            for (int y=0; y<8; ++y)
                for (int x=0; x<8; ++x) {
                    int c = Ink;
                    if (t<Blank && x>=1 && x<=5 && (font[t][x-1] & (1<<y))) c = Cream;
                    if (t==Health && x>0 && x<7 && y>0 && y<7) c = Red;
                    if (t==Round && x>=2 && x<=5 && y<7 && (y || x==3 || x==4)) c = Gold;
                    if (t==Empty && x>0 && x<7 && y>0 && y<7) c = Dim;
                    if (t==Alert && x>=2 && x<=5) c = Red;
                    if (t==Accent && x>=2 && x<=5) c = Ice;
#ifdef SHOP_ELBOW
                    // Contact flare, splitting fragments, then falling grit.
                    // The central strike is at (3,3). Mirror the spray independently.
                    if (t==Spark || t==Chips || t==Dust) {
                        constexpr uint8_t shape[][8]={
                            {0x20,0x10,0x1a,0x3c,0x0c,0x02,0,0},
                            {0x40,0x02,0x20,0x08,0x04,0,0x01,0},
                            {0,0x80,0,0x01,0x40,0,0x04,0}
                        };
                        const int phase=t==Spark ? 0 : t==Chips ? 1 : 2;
                        c=!(shape[phase][y]&(1<<x)) ? ClearPixel :
                            !phase && (x==3 || y==3) ? Cream : phase==2 ? Ice : Gold;
                    }
#endif
                    if (t>=Aim && t<=Hit) {
#ifdef SHOP_ELBOW
                        const int r=(x-3)*(x-3)+(y-3)*(y-3);
                        // Distant surface, nearby spill and a hot guard return.
                        if (t==Aim) c=r==0 ? 13 : ClearPixel;
                        if (t==Lock) c=r==0 ? 14 : r<=1 ? int(beamInk)+2 : ClearPixel;
                        if (t==Hit) c=r==0 ? 15 : r<=1 ? 13 : r==2 ? int(beamInk) : ClearPixel;
#else
                        c = (x<3 && y<7) || (y<3 && x<7) ? Ink : ClearPixel;
                        if ((x==1 && y>0 && y<6) || (y==1 && x>0 && x<6))
                            c = t==Aim ? Cream : t==Lock ? Ice : Red;
#endif
                    }
                    if (t>=Wait && t<=Danger && x>=2 && x<6 && y>=2 && y<5)
                        c = t==Wait ? Gold : t==Open ? Ice : Red;
                    if (t>=Progress && y>=2 && y<=4 && x<(t-Progress)%9) c = Ice;
                    if (t==Drop || t==Fleck) {
                        const int u=2*x-7,v=2*y-7,r=u*u+v*v;
                        if (t==Drop)
                            c=r>64 ? ClearPixel : r>50 ? Wine : Scarlet;
                        else c=r<=15 ? Scarlet : r<=26 ? Wine : ClearPixel;
                    }
#ifdef SHOP_TEAM
                    if (t==Blank) {
                        const int u=x<4 ? x : 7-x;
                        c=y==u+2 || y==u+3 ? Dim : y>=u+1 && y<=u+4 ? Ink : ClearPixel;
                    }
#endif
                    if (t==Strike || t==Fade) {
                        // Four single-pixel tips. Keep the contact itself visible.
                        const bool tip=(x==1 || x==5) && (y==1 || y==5);
                        c=tip ? (t==Strike ? Cream : Dim) : ClearPixel;
                    }
                    dot(t,x,y,c);
                }
    }
};
#ifdef SYS_GBA
// HUD glyphs reuse many identical four-byte rows. Index them at compile
// time and expand once on upload, leaving the runtime OBJ layout intact.
// Low bits select the row, high bits count extra copies across tile
// boundaries. The other profiles have more distinct reticle rows.
struct HudRows {
    static constexpr int bits=7;
    uint32_t rows[96]{};
    uint8_t runs[Count*8]{};
    static constexpr unsigned stride=1u<<bits;
    uint16_t count{};
    constexpr HudRows() {
        const Tiles src{};
        unsigned used=0;
        for (unsigned i=0;i<Count*8;++i) {
            const auto* pair=src.data[i/8]+2*(i%8);
            const unsigned row=pair[0] | (unsigned(pair[1])<<16);
            unsigned j=0;
            while (j<used && rows[j]!=row) ++j;
            if (j==used) rows[used++]=row;
            if (count && (runs[count-1]&(stride-1))==j && runs[count-1]<256-stride)
                runs[count-1]+=stride;
            else runs[count++]=j;
        }
    }
};
constexpr HudRows glyphs{};
#else
constexpr Tiles tiles{};
#endif
static_assert(base + Count <= 1024);
#ifdef SHOP_ELBOW
static_assert(Drop == generated::assets::shopHudTiles);
static_assert(base - FirstStreamTile == generated::assets::streamTiles);
#endif

// Ordinary 8x8 sprites cost eight cycles on each touched row. A prefix wins
// OBJ priority. Only move the three attributes, keeping matrix slots fixed.
struct Overlay {
    struct Item { uint16_t y, x, tile; };
    Item list[hudEntries];
    unsigned size, rowLimit;
    uint8_t rows[160];

    // Text, bars and icons often share a baseline. Charge each consecutive
    // run once, when another Y first needs its row counts. The final run
    // needs no flush because only put() reads this scratch.
    int runY;
    unsigned runStart, runLimit;

#ifdef SHOP_ELBOW
    // A beam fragment follows the given prefix of the depth-sorted
    // actor list. OBJ transparency then clips to the painted silhouettes.
    unsigned first, end;
    uint8_t behind[hudEntries];
    void placeBeam(unsigned slot,unsigned actors) {
        if (slot==size) return;
        behind[slot]=actors;
        // Keep both parts at the BG2 priority. With translucent tiles
        // at actor priority mGBA darkens the guard inside the tile box.
        list[slot].tile|=1u<<10;
    }
#endif
    // Keep a single resident copy instead of specializing each label.
#if defined(SYS_GBA) && defined(SHOP_ELBOW)
    IWRAM_CODE __attribute__((noipa))
#endif
    GBA_OPTIMIZE("Os") void put(int x, int y, int tile, unsigned flip=0) {
        if (x<=-8 || x>=240 || y<=-8 || y>=160 || size>=hudEntries) return;
        if (y!=runY) {
            for (int i=runY<0 ? 0 : runY; i<runY+8 && i<160; ++i)
                rows[i] += size-runStart;
            unsigned peak=0;
            for (int i=y<0 ? 0 : y; i<y+8 && i<160; ++i)
                if (rows[i]>peak) peak=rows[i];
            runY=y;
            runStart=size;
            runLimit=size+(peak<rowLimit ? rowLimit-peak : 0);
        }
        if (size>=runLimit) return;
        list[size++] = {uint16_t(y&255), uint16_t((x&511)|flip), uint16_t(base + tile)};
    }
    void text(int x, int y, const char* str) {
        for (; *str; ++str, x+=7) if (*str!=' ')
            put(x, y, *str>='A' ? *str-'A' : *str-'0'+26);
    }
    GBA_OPTIMIZE("Os") __attribute__((noinline)) void tag(int y, const char* str, bool warning=false) {
        const int left = 120 - int(__builtin_strlen(str)*7)/2;
        put(left-7,y,warning ? Alert : Accent);
        text(left,y,str);
    }
    GBA_OPTIMIZE("Os") __attribute__((noinline)) void bar(int x, int y, int kind, int amount, int width) {
        for (int i=0; i<width; ++i, amount-=8)
            put(x+8*i,y,amount<=0 ? Solid : kind==Progress && amount==1 ? Progress+2 : kind+(amount>8 ? 8 : amount));
    }
#if defined(SYS_GBA) && defined(SHOP_ELBOW)
    IWRAM_CODE __attribute__((noipa))
#endif
    GBA_OPTIMIZE("Os") void publish(ObjFrame& page) const {
        if (page.entryCount + size > MaxObjEntries) return;
        unsigned src=page.entryCount, next=size;
#ifdef SHOP_ELBOW
        unsigned beam=end;
#endif
        unsigned dst=src+size;
        for (;;) {
#ifdef SHOP_ELBOW
            const unsigned stop=beam>first ? behind[beam-1] : 0;
#else
            constexpr unsigned stop=0;
#endif
            while (src>stop) {
                auto& a=page.oam[--dst];
                const auto& b=page.oam[--src];
                a.attr0=b.attr0; a.attr1=b.attr1; a.attr2=b.attr2;
            }
#ifdef SHOP_ELBOW
            if (beam==first) break;
            const auto& item=list[--beam];
            auto& a=page.oam[--dst];
            a.attr0=item.y; a.attr1=item.x; a.attr2=item.tile;
#else
            break;
#endif
        }
        while (dst) {
#ifdef SHOP_ELBOW
            if (next==end) next=first;
#endif
            const auto& item=list[--next];
            auto& a=page.oam[--dst];
            a.attr0=item.y; a.attr1=item.x; a.attr2=item.tile;
        }
        // The next build reuses the wall suffix and replaces the whole actor prefix.
        page.actorCount += size;
        page.entryCount += size;
    }
};

}

void load() {
#ifdef SYS_GBA
    for (unsigned i=0; i<sizeof(palette)/2; ++i) GBA::objPalette()[i] = palette[i];
    auto* dst=GBA::objVram()+base*16;
    for (unsigned i=0;i<glyphs.count;++i) {
        const auto run=glyphs.runs[i];
        const auto row=glyphs.rows[run&(HudRows::stride-1)];
        for (int repeat=run>>HudRows::bits;repeat>=0;--repeat) {
            *dst++=uint16_t(row);
            *dst++=uint16_t(row>>16);
        }
    }
#endif
}

#ifndef SYS_GBA
uint16_t sample(unsigned word, unsigned shift) {
    word -= base * 16;
    if (word >= Count * 16) return 0;
    const auto ink=(tiles.data[word/16][word%16] >> shift) & 15;
#ifdef SHOP_TEAM
    if (word/16==Blank && ink==Dim) return allyGreen;
#endif
    return palette[ink];
}
#endif

// Menu and results formatting never runs during active play.
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static void banners(Overlay& h, const Session& session) {
    const auto& s = session.viewed();
    const auto mode = session.mode;
    if (s.phase==Lost) {
        h.tag(65,"DOWN",true);
        const int shots = s.shots % 100, secs = s.ticks/30 % 1000;
        const char score[] = {char('0'+shots/10),char('0'+shots%10),' ','S','H','O','T','S',' ',
                              char('0'+secs/100),char('0'+secs/10%10),char('0'+secs%10),'S',0};
        h.tag(77,score);
        h.tag(101,"START RETRY");
    } else {
        if (mode==Paused) {
            constexpr const char* names[]={"UNARMED","PISTOL","RIFLE","SHOTGUN","SUBGUN"};
            h.tag(89,names[s.weapon]);
            h.tag(76,"LEFT RIGHT");
        } else h.tag(89,"LAST COPY");
        h.tag(102,session.handheld ? "B HANDICAM ON" : "B HANDICAM OFF");
        if (mode==Paused) h.tag(115,session.hideHud ? "A HUD OFF" : "A HUD ON");
        h.tag(128,mode==Ready ? "PRESS START" : "SELECT GO");
    }
}

#ifndef SHOP_ELBOW
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static void reticle(Overlay& h,const Status& s) {
    if (!s.runner.aiming) return;
    const int x = s.lock<0 ? 120 : s.enemies[s.lock].x;
    const int y = s.lock<0 ? 80 : s.enemies[s.lock].y;
    const int radius = s.recoil ? 14 : 10;
    for (int i=0; i<4; ++i)
        h.put(x+(i&1 ? radius-6 : -radius-1), y+(i&2 ? radius-6 : -radius-1),
              s.hit ? Hit : s.lock>=0 ? Lock : Aim, i<<12);
}
#endif

// Only one action prompt can be visible. Keep its selection outside
// resident IWRAM alongside the menu, impact arc and guard markers.
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static void prompt(Overlay& h,const Status& s) {
    if (s.reload) {
        h.tag(137,"RELOADING");
        const unsigned duration=reloadTime(s.weapon);
        h.bar(100,146,Progress,udiv(40*(duration-s.reload),duration),5);
    } else if (s.cover.down) h.tag(135,"A GET UP",true);
    else if (s.cover.rising) h.tag(135,"RECOVER");
#ifdef SHOP_ELBOW
    else if (s.district==Produce && s.locationTicks && !s.runner.aiming)
        h.tag(140,"DVD SHOP 2");
    else if (s.district==MarketEnd && s.locationTicks && !s.runner.aiming)
        h.tag(140,s.arrived ? "P11 MARKET" : "EXIT HALL");
    else if (s.district==MiddleHall && s.locationTicks && !s.runner.aiming) h.tag(140,"MIDDLE HALL");
#endif
    else if (s.turnHint==TurnRight) h.tag(140,"B RIGHT");
    else if (s.turnHint==TurnLeft) h.tag(140,"B LEFT");
    else if (s.turnHint==AboutFace) h.tag(140,"B DOWN");
    else if (s.runner.motion==Vault) h.tag(140,"VAULT");
#ifdef SHOP_TEAM
    else if (s.teamEnabled && s.teammate.down) h.tag(140,s.playingKane ? "LYNCH DOWN" : "KANE DOWN",true);
    else if (s.teamEnabled && s.teammate.hurt) h.tag(140,s.playingKane ? "LYNCH HIT" : "KANE HIT",true);
    else if (s.teamEnabled && s.teammate.danger) h.tag(140,s.playingKane ? "LYNCH TARGETED" : "KANE TARGETED",true);
#endif
    else if (s.obstructed) h.tag(140,"SHOT BLOCKED",true);
    else if (s.cover.crossing) h.tag(140,"MOVING");
    else if (!s.runner.aiming && !s.ammo && s.weapon) h.tag(140,"R B RELOAD",true);
    else if (s.cover.attached>=LeftJamb && !s.runner.aiming)
        h.tag(140,s.cover.panel ? "A BLIND" : s.cover.attached==LeftJamb ? "RIGHT A MOVE" : "LEFT A MOVE");
    else if (s.cover.attached==Rail && !s.runner.aiming) h.tag(140,s.runner.canVault ? "UP A VAULT" : "A BLIND");
    else if (s.cover.near && !s.runner.aiming) h.tag(140,"A COVER");
#ifdef SHOP_ELBOW
    else if (!s.runner.aiming && s.routeHint)
        h.tag(140,s.routeHint==GoLeft ? "GO LEFT" : "GO RIGHT");
    else if (!s.runner.aiming && s.locationTicks && s.district>=Landing) {
        constexpr const char* names[]={"LANDING","CAFE","MARKET","STAIRS","DVD SHOP",
            "MIDDLE HALL","PRODUCE","BUTCHERS","MARKET CENTER","FISH MARKET","EXIT HALL","GLASS HALL","BIG STREET","COURTYARD"};
        h.tag(140,names[s.district-Landing]);
    }
#endif
    else if (s.runner.motion==Run) h.tag(140,"SPRINT");
    else if (s.weapon && !s.ammo) h.tag(140,"R B RELOAD",true);
    else if (s.lock>=0) h.tag(140,"ON TARGET");
}

#if defined(SYS_GBA) && defined(SHOP_ELBOW)
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("Os") static void labels(Overlay& h, const Session& session) {
    const auto& s = session.viewed();
    const auto mode = session.mode;
#ifdef SHOP_TEAM
    // Solid is an ink tile, leaving Dim free.
    const auto empty=s.teamEnabled ? Solid : Empty;
#ifdef SYS_GBA
    const uint16_t ink=s.teamEnabled ? allyGreen : palette[Dim];
    if (GBA::objPalette()[Dim]!=ink) GBA::objPalette()[Dim]=ink;
#endif
    if (mode!=Ready) h.text(6,5,s.teamEnabled ? (s.playingKane ? "K" : "L") : "HP");
#else
    constexpr auto empty=Empty;
    if (mode!=Ready) h.text(6,5,"HP");
#endif
    if (mode!=Ready) for (int i=0;i<3;++i) h.put(20+8*i,5,i<s.health ? Health : empty);
    if (s.weapon) {
        // Keep the six top-right slots even at 30 rounds. The compass
        // and health meter share the same scanlines on the tightest turns.
        static constexpr char kits[][4]={"","PST","RFL","SGN","SMG"};
        h.text(191,5,kits[s.weapon]);
        h.put(212,5,s.ammo ? Round : Alert);
        const int tens=(s.ammo*26)>>8; // Exact for 0..30.
        h.put(219,5,26+tens);
        h.put(226,5,26+s.ammo-10*tens);
    }
#ifdef SHOP_TEAM
    if (s.teamEnabled && mode==Running) {
        const auto& k=s.teammate;
        h.put(12,14,(s.playingKane ? 'L' : 'K')-'A');
        for (int i=0;i<3;++i)
            h.put(20+8*i,14,i>=k.health ? empty :
                  k.hurt ? Danger : k.danger ? Wait : Open);
    }
#endif
    if (s.phase==Lost || mode!=Running) {
        banners(h, session);
    } else {
#ifndef SHOP_ELBOW
        reticle(h,s);
#endif
        if (s.phase==Won && s.hit) h.tag(19,"AREA CLEAR");
        else if (s.health==1) h.tag(19,"CRITICAL",true);
#ifdef SHOP_FOLDED
        h.text(117,5,s.bearing==0 ? "N" : s.bearing==1 ? "E" : s.bearing==2 ? "S" : "W");
#endif
        prompt(h,s);
    }
}

#ifdef SHOP_ELBOW
// Project the bore from the front glove toward the hit. The laser
// leaves a separate socket just underneath the last opaque slice.
// Use major/minor coordinates. Only the minor axis can skip a step.
struct SightLine {
    int u,v,major,minor,du,dv,err;
    __attribute__((always_inline)) void step() {
        u+=du;
        err+=minor;
        if (err>=major) { err-=major; v+=dv; }
    }
};

namespace bend=turns::elbow;
constexpr int unit=1<<22;

// Match the two-pixel wall grid and half-open edges used by billboards.
// The line advances in reciprocal camera depth (2^22 / z in Q8).
static __attribute__((always_inline)) inline bool clearPixel(int x,int y,unsigned inv) {
    if (unsigned(x)>=240 || unsigned(y)>=160) return false;
    const auto& view=bend::laserView;
#ifdef SYS_GBA
    const auto* rays=PortalFrame::words;
#else
    const auto* rays=view.rays;
#endif
    const int i=x>>1;
    const auto* ray=rays+i*bend::stride;
    const unsigned stop=*ray, row=y>>1;
    unsigned nearest=stop&65535;
    // A sample above a tread can be beyond its front edge.
    if (!view.railScale || int(2*row+1)-displayed.horizon>=(view.railScale*int(inv)+8192)>>14) {
        for (unsigned j=(stop>>16)&255;j;--j) {
            const unsigned hit=j<bend::stride ? ray[j] : bend::sight[i].extra[j-bend::stride];
            if (row<(hit>>16) || (hit&65535)>=nearest) continue;
            nearest=hit&65535;
        }
    }
    const auto& d=view.planes->rows[y];
    const unsigned ground=(x>=renderLeft(*view.frame,y,1) && x<renderRight(*view.frame,y,1)
                           ? d.backQ16 : d.frontQ16)>>8;
    const unsigned z=nearest<ground ? nearest : ground;
    // Allow for angular quantization of peripheral ray pairs.
    return (z+16+(z>>4))*inv>=unit;
}

// Use the same ray and actor tests as the laser. Insert in depth order
// among any beam fragments before the overlay is merged with the actors.
GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
static void guards(Overlay& h,const Status& s) {
    const auto& scene=bend::laserView;
    for (int i=0;i<=Status::slots;++i) {
        const auto& hit=i==Status::slots ? s.outgoing : s.incoming[i];
        const int life=i==Status::slots ? s.surfaceLife : s.tactics[i].discharge;
        if (!life || !hit.surface || !hit.inv || !clearPixel(hit.x,hit.y,hit.inv)) continue;
        const unsigned flip=(hit.point.x^hit.point.z)&128 ? 4096 : 0;
        const unsigned slot=h.size;
        h.put(hit.x-(flip ? 4 : 3),hit.y-3+(life<=2),
              life>=5 ? Spark : life>=3 ? Chips : Dust,flip);
        if (slot==h.size) continue;
        unsigned ahead=0;
        for (int j=0;j<scene.count;++j) {
            const auto& layer=scene.layers[j];
            if (layer.z*hit.inv>=unit) break;
            ahead=layer.end;
        }
        const auto item=h.list[slot];
        unsigned at=slot;
        while (at>h.first && h.behind[at-1]>ahead) {
            h.list[at]=h.list[at-1];
            h.behind[at]=h.behind[at-1];
            --at;
        }
        h.list[at]=item;
        h.placeBeam(at,ahead);
        h.end=h.size;
    }
}

struct Stroke {
    int x,y,dx,dy,major,minor,err,inv,slope;
    bool vertical;
};

// Keep the dual-depth sight test in the compact resident loop.
#ifdef SYS_GBA
IWRAM_CODE __attribute__((noipa))
#endif
GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
static void beamTile(Stroke& l,uint32_t* tile,int steps,unsigned shade) {
    if (tile) for (int i=0;i<8;++i) tile[i]=0;
    int x=l.x, y=l.y, err=l.err, inv=l.inv;
    const int left=x-(l.dx<0 ? 7 : 0), top=y-(l.dy<0 ? 7 : 0);
    do {
        if (tile && clearPixel(x,y,inv>>8)) tile[y-top]|=shade<<((x-left)*4);
        inv-=l.slope;
        err+=l.minor;
        if (err>=l.major) { err-=l.major; x+=l.dx; y+=l.dy; }
        else if (l.vertical) y+=l.dy;
        else x+=l.dx;
    } while (--steps);
    l.x=x; l.y=y; l.err=err; l.inv=inv;
}

#ifdef SYS_GBA
IWRAM_CODE __attribute__((noinline))
#else
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("Os")
static uint32_t* fragment(Overlay& h,ObjFrame& page,int x,int y,unsigned bank) {
    if (page.fragmentWords+8>int(FragmentWords)) return nullptr;
    const auto count=h.size;
    h.put(x,y,0);
    if (count==h.size) return nullptr;
    auto& sprite=h.list[count];
    sprite.tile=bank | (FirstStreamTile+(page.wallWordCount+page.fragmentWords)/8);
    if (!bank) sprite.y|=0x400;
    auto* tile=actorFragments(page)+page.fragmentWords;
    page.fragmentWords+=8;
    return tile;
}

// Prepack the vertical view too, keeping the sights on the upper side
// of the bore without reversing seven nibbles for every projected slice.
constexpr int stockLength=12;
template<unsigned N> struct Barrel {
    uint32_t ink[2][stockLength+N+5]{};
    constexpr Barrel(const uint32_t (&art)[N],unsigned accent,bool wire=false) {
        auto* front=ink[0]+stockLength;
        // Dark butt, steel rail and a raised rear sight over the grip.
        for (int i=-stockLength;i<-4;++i)
            front[i]=wire ? 0x0100100 : i<-9 ? 0x1123410 : 0x0123410;
        front[-4]=0x0013410;
        front[-3]=0x01234f5;
        front[-2]=front[-1]=accent;
        for (unsigned i=0;i<N;++i) front[i]=art[i];
        // Opaque OBJ ink wins over the translucent laser. Keep the
        // white core rimmed in gold down to the socket two pixels below.
        constexpr unsigned flash[]={0x0bafab0,0xbafffab,0x0bafab0,0x00bfb00,0x000b000};
        for (int i=0;i<5;++i) front[N+i]=flash[i];
        for (unsigned i=0;i<stockLength+N+5;++i)
            for (int j=0;j<7;++j)
                ink[1][i]=(ink[1][i]<<4)|((ink[0][i]>>(4*j))&15);
    }
};
constexpr Barrel sidearm{runner64::pistol,0x012de10};
constexpr Barrel carbine{runner64::rifle,0x0124510};
constexpr Barrel pump{runner64::shotgun,0x017ba10};
constexpr Barrel compact{runner64::subgun,0x012de51,true};

struct Profile {
    const uint32_t* ink[2];
    int count;
    template<unsigned N> constexpr Profile(const Barrel<N>& b)
        : ink{b.ink[0]+stockLength,b.ink[1]+stockLength}, count(N) {}
};
constexpr Profile profiles[]={sidearm,carbine,pump,compact};
static_assert(sizeof(profiles)/sizeof(*profiles)==WeaponCount-1);

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
IWRAM_CODE __attribute__((noinline))
#else
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("Os")
static void barrel(Overlay& h,ObjFrame& page,SightLine& line,const Status& s,unsigned bank,int scale,bool vertical) {
    const int major=line.major,minor=line.minor;
    if (major<=1 || !scale || !s.weapon) return;
    const bool flip=vertical && line.du==line.dv;
    const auto& profile=profiles[s.weapon-Pistol];
    const auto* art=profile.ink[flip];
    const int count=profile.count;
    // Shorten the projection on diagonals. Leave room for the contact
    // even when the target is closer than a full weapon length.
    const int slope=fixedRatioQ16(minor,major)>>8;
    const int factor=256-((slope*slope*75)>>16);
    if (!s.runner.close) scale*=2;
    const int reach=udiv(count*factor+scale/2,scale);
    const int length=reach<major-1 ? reach : major-1;
    if (!length) return;
    const int stride=fixedRatioQ16(count,length);
    const int flare=s.recoil==4 ? 5 : s.recoil==3 ? 3 : 0;
    const int end=length+flare<major ? length+flare : major-1;

    // Extend the receiver back over the glove. Rewind the accumulated
    // error as well so the bore still passes through the exact socket.
    const int stock=s.weapon==Rifle ? (reach+1)>>1 : s.weapon==Subgun ? (reach*5+4)>>3 : 2;
    const int heel=stock<2 ? 2 : stock>stockLength ? stockLength : stock;
    const int across=(slope*heel+128)>>8;
    auto cursor=line;
    const int du=line.du,dv=line.dv;
    cursor.u-=heel*du;
    cursor.v-=across*dv;
    cursor.err+=across*major-heel*minor;
    const auto mask=scale>216 ? 0x0fffff0u : 0xfffffffu;
    for (int i=-heel;i<end;) {
        // Eight steps span at most fourteen rows, even on a diagonal.
        // Pack two adjacent tiles and skip either if it is transparent.
        const int left=cursor.u-(du<0 ? 7 : 0);
        const int top=cursor.v-(dv>0 ? 3 : slope<=32 ? 4 : 10);
        uint32_t strip[16]{};
        do {
            unsigned slice=art[i<0 ? i : i<length ? (stride*i+stride/2)>>16 : count+i-length];
            slice&=mask;
            const int u=cursor.u, offset=cursor.v-top-3;
            if (vertical) {
                const int shift=4*offset;
                strip[u-left]=slice<<shift;
                strip[u-left+8]=(slice>>1)>>(31-shift);
            } else {
                const int shift=4*(u-left);
                for (auto* row=strip+offset;slice;slice>>=4) *row++|=(slice&15)<<shift;
            }
            cursor.step();
            if (++i==length) line=cursor;
        } while (i<end && unsigned(cursor.u-left)<8);
        for (int j=0;j<16;j+=8) {
            unsigned any=0;
#pragma GCC unroll 8
            for (int k=0;k<8;++k) any|=strip[j+k];
            if (!any) continue;
            auto* tile=fragment(h,page,vertical ? top+j : left,vertical ? left : top+j,bank);
            if (tile) for (int k=0;k<8;++k) tile[k]=strip[j+k];
        }
    }

}

#ifdef SYS_GBA
IWRAM_CODE __attribute__((noipa))
#endif
GBA_OPTIMIZE("Os")
static void trace(Overlay& h,ObjFrame& page,const Status& s,Stroke& stroke,int farInv,
                  int step,bool dot,int icon,int length) {
    const auto& scene=bend::laserView;
    int actor=0, ahead=0;
    // The larger contact glyph already covers the adjacent sample.
    const int n=length-(dot && icon!=Aim && length>0);
    for (int p=0;;) {
        const int inv=p==n ? farInv : stroke.inv>>8;
        while (actor<scene.count) {
            const auto& layer=scene.layers[actor];
            if (layer.id==s.lock || (layer.id!=playerSlot && layer.z*inv>=unit)) break;
            ahead=layer.end;
            ++actor;
        }
        const unsigned slot=h.size;
        if (p==n) {
            if (dot) h.put(s.aimX-3,s.aimY-3,icon);
            h.placeBeam(slot,ahead);
            break;
        }
        const int travel=(p>>3)*step;
        const int px=stroke.x, py=stroke.y;
        if ((stroke.dx<0 ? px<0 : px>=240) || (stroke.dy<0 ? py<0 : py>=160)) break;
        auto* tile=fragment(h,page,px-(stroke.dx<0 ? 7 : 0),py-(stroke.dy<0 ? 7 : 0),0);
        h.placeBeam(slot,ahead);
        // Split exactly at an actor plane, retaining the fade phase.
        int steps=8-(p&7);
        if (steps>n-p) steps=n-p;
        if (actor<scene.count && scene.layers[actor].id!=s.lock) {
            const int z=scene.layers[actor].z;
            while (steps>1 && z*((stroke.inv-stroke.slope*(steps-1))>>8)<unit) --steps;
        }
        beamTile(stroke,tile,steps,beamInk+(travel>>10));
        p+=steps;
    }
    h.end=h.size;
}

GBA_COLD_CODE GBA_OPTIMIZE("Os") static void beam(Overlay& h,ObjFrame& page,const Status& s) {
    if (s.aimX==-256) return;
    for (int i=0;i<page.actorCount;++i) {
        const auto& o=page.oam[i];
        const unsigned id=(o.attr2&1023u)-RunnerTile;
        if (id>=128 || (o.attr0&0xc300)!=0x300 || (o.attr1>>14)!=3) continue;
        if (!page.gripUV) return;
        const auto* m=page.oam+4*((o.attr1>>9)&31);
        const int a=m[0].affine, b=m[1].affine, c=m[2].affine, d=m[3].affine;
        // Invert the published OBJ matrix at the selected socket, including
        // the sign change when the runner aims over the other shoulder.
        const int u=2*(page.gripUV&255)-63, v=2*((page.gripUV>>8)&63)-63;
        const int det=a*d-b*c;
        if (!det) return;
        const int x0=o.attr1&511,y0=o.attr0&255;
        const int x=x0+64-(x0>=256 ? 512 : 0)+((fixedRatioQ16(u*d-v*b,det)+256)>>9);
        const int y=y0+64-(y0>128 ? 256 : 0)+((fixedRatioQ16(v*a-u*c,det)+256)>>9);
        const int dx=__builtin_abs(x-s.aimX),dy=__builtin_abs(y-s.aimY);
        // On a vertical shot the runner's facing picks the underside.
        const int sx=x<s.aimX || (x==s.aimX && a>0) ? 1 : -1, sy=y<s.aimY ? 1 : -1;
        const bool vertical=dy>dx;
        SightLine line=vertical ? SightLine{y,x,dy,dx,sy,sx,dy/2}
                                : SightLine{x,y,dx,dy,sx,sy,dx/2};
        const bool complete=page.gripUV&0x8000;
        if (!complete) barrel(h,page,line,s,o.attr2&0xf000,__builtin_abs(a),vertical);
        h.first=h.end=h.size;
        const auto& scene=bend::laserView;
        const int hit=displayed.relative({s.aim.x,s.aim.z}).z;
        // Start immediately beyond the muzzle, even during a flash.
        // Mirror the offset with the steep barrel profile. Leave a
        // point-blank contact alone when there's no room for a beam.
        if (!complete && __builtin_abs(line.u-(vertical ? s.aimY : s.aimX))>1)
            line.v+=vertical && line.du==line.dv ? -2 : 2;
        const int px=vertical ? line.v : line.u, py=vertical ? line.u : line.v;
        // Converge on the unchanged hit. A short or diagonal stroke
        // can change its major axis or reverse its minor direction.
        const int width=__builtin_abs(s.aimX-px), height=__builtin_abs(s.aimY-py);
        const bool steep=height>width;
        const int length=steep ? height : width;
        // A sky miss keeps the projected ray but has no contact glyph.
        // Spread all four ink levels across it, as for a distant wall.
        // With p < length, the last tile always starts below 16 units.
        const int range=s.beamRange && s.beamRange<16*256 ? s.beamRange : 16*256;
        // Interpolate reciprocal view depth. Anchor the last sample at
        // the real hit even on short beams and grazing wall contacts.
        const int farInv=udiv(unit,hit);
        const int nearInv=udiv(unit,scene.hand);
        const int slope=length ? sdiv((nearInv-farInv)*256,length) : 0;
        const int step=length ? udiv(range*8,length) : 0;
        const bool dot=s.beamRange && clearPixel(s.aimX,s.aimY,farInv);
        const int icon=s.lock>=0 ? Hit : s.beamRange<10*256 ? Lock : Aim;
        Stroke stroke{px,py,px<s.aimX ? 1 : -1,py<s.aimY ? 1 : -1,
                      length,steep ? width : height,length/2,nearInv*256+128,slope,steep};
        trace(h,page,s,stroke,farInv,step,dot,icon,length);
        return;
    }
}

#ifdef SYS_GBA
IWRAM_CODE __attribute__((noinline))
#endif
GBA_OPTIMIZE("Os")
static void arc(Overlay& h,const Status& s) {
    const int t=s.recoveryDelay-s.recovery;
    const int radius=46+(t<6 ? 6-t : 0);
    for (int i=0;i<8;++i) {
        const int k=i>>1;
        if (t>=s.arcLife-2*k) break;
        const int u=k ? (i&1 ? -4 : 4)*k : 0;
        const int v=radius+(i==1 ? 4 : -k);
        h.put(116+((s.lateral*v+s.forward*u+128)>>8),
              76+((s.lateral*u-s.forward*v+128)>>8),
              i==1 || k>=3 || t>=s.arcLife-5 ? Fleck : Drop);
    }
}
#endif

GBA_OPTIMIZE("Os") static void compose(ObjFrame& page,const Status& s,const Session* session) {
    page.wash=s.desaturation();
#ifdef SHOP_ELBOW
    if (s.shade) page.wash=8+s.shade;
    if (page.roomLighting) page.roomLighting=s.lamps;
#endif
    if (session && session->hideHud && session->mode==Running && s.phase!=Lost) session=nullptr;
#ifdef SHOP_ELBOW
    const bool sight=s.laser && s.phase!=Lost && (!session || session->mode==Running || session->mode==Paused);
    const bool impacts=s.surfaceLife || (s.tactics[0].discharge && s.incoming[0].surface) ||
                       (s.tactics[1].discharge && s.incoming[1].surface) ||
                       (s.tactics[2].discharge && s.incoming[2].surface);
    if (!impacts && !session && !sight && !s.hit && s.recovery<=s.recoveryDelay-s.arcLife) return;
#else
    if (!session) return;
#endif
    // Transient scratch only. Publishing copies attributes into the build
    // page before this call returns, including on a paused frame.
    Overlay h;
    h.size = h.runStart = h.runLimit = 0;
    h.runY = -8; // Empty run just above the first visible scanline.
    h.rowLimit = page.wallCycles==4*objCycles(64) ? elbowHudCycles/8 : hudCycles/8;
    for (auto& cost : h.rows) cost=0;
#ifdef SHOP_ELBOW
    if (page.wallCycles==4*objCycles(64)) {
        // Up to 31 partially visible beam tiles and the contact. Charge
        // any extra slots against actual free cycles on each scanline.
        if (sight) h.rowLimit=32;
        chargeHudEdges(h.rows,h.rowLimit*8-elbowHudCycles);
    }
    h.first=h.end=0;
    if (sight) beam(h,page,s);
    if (impacts) guards(h,s);
    if (s.hit) for (const auto& mark:s.marks) if (mark.life && mark.x>=0)
        h.put(mark.x-3,mark.y-3,mark.life<=(mark.lethal ? 2 : 4) ? Fade : Strike);
    if (s.recovery>s.recoveryDelay-s.arcLife) arc(h,s);
#endif
    if (session) labels(h,*session);
    h.publish(page);
}
void draw(ObjFrame& page,const Session& session) { compose(page,session.viewed(),&session); }
#ifndef SYS_GBA
void effects(ObjFrame& page,const Status& s) { compose(page,s,nullptr); }
#endif
} // namespace hud
