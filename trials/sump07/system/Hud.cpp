#include "Hud.hpp"
#include "../Runner.hpp"
#include "system/GBA.hpp"
#include "system/Optimize.hpp"

namespace hud {
namespace {
// No joined strips in this map. Bank 0 and the tail above both OBJ streams are free.
static_assert(!generated::profile::joined);
constexpr unsigned base = FirstStreamTile + (WallWordCapacity + FragmentWords) / 8;
enum Color { ClearPixel, Ink, Cream, Ice, Red, Gold, Dim };
using runner::palette;
enum Icon {
    Blank = 36, Health, Round, Empty, Alert, Accent, Trail, Deflect,
    Aim, Lock, Hit, Wait, Open, Danger, Timer, Progress = Timer + 9, Count = Progress + 9
};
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
                    if (t==Round && x>=2 && x<=5 && y<7) c = Gold;
                    if (t==Empty && x>0 && x<7 && y>0 && y<7) c = Dim;
                    if (t==Alert && x>=2 && x<=5) c = Red;
                    if (t==Accent && x>=2 && x<=5) c = Ice;
                    if (t==Trail || t==Deflect)
                        c = x>=2 && x<5 && y>=2 && y<5 ? (t==Trail ? Gold : Ice) : ClearPixel;
                    if (t>=Aim && t<=Hit) {
                        c = (x<3 && y<7) || (y<3 && x<7) ? Ink : ClearPixel;
                        if ((x==1 && y>0 && y<6) || (y==1 && x>0 && x<6))
                            c = t==Aim ? Cream : t==Lock ? Ice : Red;
                    }
                    if (t>=Wait && t<=Danger && x>=2 && x<6 && y>=2 && y<5)
                        c = t==Wait ? Gold : t==Open ? Ice : Red;
                    if (t>=Timer && y>=2 && y<=4 && x<(t-Timer)%9) c = t<Progress ? Red : Ice;
                    dot(t,x,y,c);
                }
    }
};
constexpr Tiles tiles{};
constexpr unsigned playerBase = base + Count;
static_assert(playerBase + sizeof(runner::tiles)/32 <= 1024);

// Ordinary 8x8 sprites cost eight cycles on each touched row. A prefix wins
// OBJ priority. Only move the three attributes, keeping matrix slots fixed.
struct Overlay {
    struct Item { uint16_t y, x, tile; };
    Item list[64];
    unsigned size;

    void put(int x, int y, int tile, unsigned flip=0) {
        if (x<=-8 || x>=240 || y<=-8 || y>=160 || size>=64) return;
        list[size++] = {uint16_t(y&255), uint16_t((x&511)|flip), uint16_t(base + tile)};
    }
    void text(int x, int y, const char* str) {
        for (; *str; ++str, x+=7)
            put(x, y, *str==' ' ? int(Blank) : *str>='A' ? *str-'A' : *str-'0'+26);
    }
    void tag(int y, const char* str, bool warning=false) {
        const int left = 120 - int(__builtin_strlen(str)*7)/2;
        put(left-7,y,warning ? Alert : Accent);
        text(left,y,str);
    }
    void bar(int x, int y, int kind, int amount, int width) {
        for (int i=0; i<width; ++i, amount-=8)
            put(x+8*i,y,kind + (amount<0 ? 0 : amount>8 ? 8 : amount));
    }
    void part(runner::Part p, int x, int y) {
        if (y>=160 || size>=64) return;
        const unsigned shape = p.w==p.h ? 0 : 0x8000;
        const unsigned scale = p.h==64 ? 3 : p.h==32 ? 2 : 1;
        list[size++] = {uint16_t((y&255)|shape),uint16_t((x&511)|(scale<<14)|(p.mirror ? 0x1000 : 0)),
                        uint16_t(playerBase+p.tile)};
    }
    void publish(ObjFrame& page) const {
        if (page.entryCount + size > MaxObjEntries) return;
        for (int i=page.entryCount-1; i>=0; --i) {
            auto& dst = page.oam[i+size];
            const auto& src = page.oam[i];
            dst.attr0 = src.attr0;
            dst.attr1 = src.attr1;
            dst.attr2 = src.attr2;
        }
        for (unsigned i=0; i<size; ++i) {
            auto& a = page.oam[i];
            a.attr0 = list[i].y;
            a.attr1 = list[i].x;
            a.attr2 = list[i].tile;
        }
        // The next build reuses the wall suffix and replaces the whole actor prefix.
        page.actorCount += size;
        page.entryCount += size;
    }
};
EWRAM_BSS Overlay overlay;
}

void load() {
    for (unsigned i=0; i<sizeof(palette)/2; ++i) GBA::objPalette()[i] = palette[i];
    for (unsigned i=0; i<sizeof(runner::tiles)/2; ++i)
        GBA::objVram()[playerBase*16+i] = runner::tiles[i];
    for (unsigned t=0; t<Count; ++t)
        for (unsigned i=0; i<16; ++i)
            GBA::objVram()[(base+t)*16+i] = tiles.data[t][i];
}

static void labels(Overlay& h, const Status& s, Mode mode) {
    h.text(6,5,"HP");
    h.text(189,5,"MAG");
    for (int i=0; i<3; ++i) {
        h.put(20+8*i,5,i<s.health ? Health : Empty);
        h.put(210+8*i,5,i<s.ammo ? Round : Empty);
    }
    if (s.phase>=Won) {
        h.tag(65,s.phase==Won ? "SHIFT CLEAR" : "DOWN",s.phase==Lost);
        const int shots = s.shots % 100, secs = s.ticks/30 % 1000;
        const char score[] = {char('0'+shots/10),char('0'+shots%10),' ','S','H','O','T','S',' ',
                              char('0'+secs/100),char('0'+secs/10%10),char('0'+secs%10),'S',0};
        h.tag(77,score);
        h.tag(101,"START RETRY");
    } else if (mode!=Running) {
        h.tag(115,mode==Ready ? "SUMP 07" : "PAUSED");
        h.tag(128,"A FIRE  B RELOAD");
        h.tag(141,mode==Ready ? "PRESS START" : "START RESUME");
    } else {
        bool danger = false;
        for (int i=0; i<3; ++i) {
            if (!s.engaged(i)) continue;
            const auto& g = s.enemies[i];
            const int t = g.untilShot;
            for (int j=0; j<g.health; ++j)
                h.put(g.x-4*g.health+8*j,g.y-10,t<=26 ? Danger : t>68 ? Open : Wait);
            if (t<=26) {
                danger = true;
                h.bar(g.x-12,g.y-18,Timer,(24*t+25)/26,3);
            }
            if (t>102) {
                for (int k=1; k<=8; ++k)
                    h.put(g.x-4+((120-g.x)*k)/8,g.y+7+(((s.block ? 69 : 157)-g.y-11)*k)/8,
                          s.block ? Deflect : Trail);
            }
        }
        if (!s.crouch && (s.phase==Intake || s.phase==Turbines)) {
            const int x = s.lock<0 ? 120 : s.enemies[s.lock].x;
            const int y = s.lock<0 ? 80 : s.enemies[s.lock].y+14;
            const int radius = s.recoil ? 14 : 10;
            for (int i=0; i<4; ++i)
                h.put(x+(i&1 ? radius-6 : -radius-1), y+(i&2 ? radius-6 : -radius-1),
                      s.hit ? Hit : s.lock>=0 ? Lock : Aim, i<<12);
        }
        if (s.hurt) h.tag(19,"HIT",true);
        if (s.reload) {
            h.tag(137,"RELOADING");
            h.bar(100,146,Progress,40*(reloadTime-s.reload)/reloadTime,5);
        } else if (s.phase==Clear) h.tag(140,"UP VAULT  R RUN");
        else if (s.phase==Crossing) {
            const char* label = s.motion==Vault ? "VAULT" : s.motion==Run ? "RUN" :
                                s.motion==Walk ? "WALK" : "UP WALK R RUN";
            h.tag(140,label);
        }
        else if (s.block) h.tag(140,"BLOCKED");
        else if (s.crouch>=5) h.tag(140,"IN COVER");
        else if (danger) h.tag(140,"DUCK",true);
        else if (!s.ammo) h.tag(140,"RELOAD",true);
        else if (s.lock>=0) h.tag(140,"ON TARGET");
    }
}

void draw(ObjFrame& page, const Status& s, Mode mode, bool visible) {
    auto& h = overlay;
    h.size = 0;
    if (visible) labels(h,s,mode);
    runner::pose(s, [&](runner::Part p, int x, int y) { h.part(p,x,y); });
    h.publish(page);
}
} // namespace hud
