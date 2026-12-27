"""Doorway plane tiles. One shared map selects three filtered character blocks."""

from functools import lru_cache

# Bank 7 shares its last entry with the animated sign in inspection mode.
PALETTE = [
    (0,0,0), (3,4,5), (5,6,6), (7,8,8), (9,10,10),
    (11,12,12), (13,14,14), (16,17,16), (20,20,18), (25,25,22),
    (8,7,6), (11,10,8), (15,14,12), (8,11,12), (14,18,18), (0,0,0),
]


def pattern(tx, ty, roof):
    """Aisle centers are at tiles 18.5, 5.5 and 29 in every filter bank."""
    # The second hall samples the unused west edge of the same map,
    # with the same three filtered footprints and longitudinal scale.
    if not roof and ((ty>=6 and 3<=tx<9) or (ty>=12 and 16<=tx<=20)):
        # Three tile variants share a pool of light. The center tile carries
        # the broad reflection and two penumbra tiles soften its edges.
        if ty in (8,12,16,20,22):
            dx=tx-(5 if tx<12 else 18)
            if abs(dx)<2: return "pool",dx+1
    if tx>=26 and ty>=5:
        if roof:
            return "skylight", int(tx in (28,29))
        if ty < 9:
            return "gallery", int(tx in (28,29))
        if ty < 15:
            return "street", int(tx in (27,30))
        if tx in (26,31):
            return "wet", (tx+ty)%2
        return ("slate", (tx+ty)%3) if tx in (28,29) else ("sheen", 0)
    if ty >= 6 and tx < 12:
        if roof:
            if ty<10:
                return "market_truss", tx%2
            return ("lightbox",1) if tx%3==1 else ("market_truss",int(ty<15))
        if ty<10:
            return "gallery", int(tx%4==1)
        if ty<15:
            return "red_tile", (tx+ty)%3
        if tx in (2,9):
            return "drain", 0
        return "wet", (tx+2*ty)%3
    if roof:
        if ty < 9:
            # The corner sample is reserved for stair nosing in the far bank.
            if not tx and not ty:
                return "nosing", 0
            return "sky", (ty//3 + (tx%7 == 4 and ty > 3)) % 5
        if ty < 12:
            return "awning", (tx//2 + ty) % 3
        if ty < 16:
            return "marquee", (tx + ty) % 4
        if ty%3 == 0:
            return "crossbeam", 0
        return "lightbox", (tx-16)%4
    # Reserve three common IDs for reflections by sharing grain variants
    # across the zinc, tar and landing. Keep their seams and highlights.
    # The rooftop runs up the middle of tiles 11–14 and turns
    # east across row 3. Metal strips flank a patched zinc walkway.
    if ty < 5:
        if tx in (10,15,20):
            return "flashing", ty%2
        if 11<=tx<=14:
            return "zinc", (0,1,0,3)[(tx+ty*2)%4]
        return "tar", ty%2
    if ty < 8:
        if ty == 6 and tx%4 == 1:
            return "drain", 0
        return "landing", 2 if (tx+ty)%3==2 else 0
    if ty < 12:
        if tx in (14,22) and ty in (8,11):
            return "curb", tx == 22
        return "paver", (tx + ty*3)%5
    if ty < 16:
        if tx in (14,23):
            return "guide", tx == 23
        return "market", (tx+ty)%3
    # Two lit runs converge on the center rack, with darker service tiles.
    if tx in (15,21):
        return "reflection", ty%3
    return "slate", (tx+ty*3)%5


def pixel(kind, k, x, y):
    grain = (13*x+23*y+11*x*y+7*k)%31
    if kind=="pool":
        # Broad window spill, broken by the outer frame and a narrow stile.
        u=8*k+x
        if u+y//3 in (7,8): return 115
        dist=abs(u-11)+abs(2*y-7)
        return 116+(dist<13)+2*(dist<9)+(dist<5)+(grain==4)
    if kind=="skylight":
        if y in (0,1) or x in (0,7): return 113
        if y==2: return 118
        if x==y or x==7-y: return 115
        return 75 if k else 126
    if kind=="street":
        if x==4 and k: return 119 if 1<y<7 else 117
        if x<2 and k: return 114
        if x==6 and y<5 and k: return 117
        return 117 if grain<3 else 115 if grain<12 else 114
    if kind=="sheen":
        if not y or not x: return 113
        if y in (1,5): return 119 if x in (3,4) else 117
        if y==4 and grain<15: return 126
        return 115 if x in (2,3,4,5) else 114
    if kind=="market_truss":
        if y in (0,1,7) or not x: return 113
        if x==y or x==7-y: return 118 if k else 116
        return 125 if k else 114
    if kind=="gallery":
        if y in (0,7): return 115+(x>0)
        if x==0 and k: return 116
        return 117+(grain<3)+(k and 1<y<5)
    if kind=="red_tile":
        if k==2 and y==0: return 114
        if k==1 and x in (2,3) and 0<y<4: return 116
        return (122 if k==2 else 123) if grain>5 else 116
    if kind=="wet":
        if k==2 and y in (1,2,4,5) and x in (1,2,3,4,5):
            return 126 if x==3 and y!=2 else 125
        if k==1 and x==7: return 113
        return 114+(grain<11)+(grain==0)
    if kind == "sky" or kind == "nosing":
        return 114 + min(2, k//2)
    if kind == "zinc":
        if y==0 and k==3: return 114
        if y==1 and x in (1,5) and k==3: return 120
        if y>3 and x in (2,3) and k==1: return 122
        # Cross seams and worn ribs give scale in both directions.
        if y==0: return 114 if x%4==3 else 115
        if y==1 and x in (0,6): return 118
        return (116,117,116,115)[x%4]-(grain<5)
    if kind == "flashing":
        if x in (0,7): return 114
        if x==1: return 119
        if y in (2,6) and x==4: return 116
        return (122 if k else 123)+(grain<4)
    if kind == "tar":
        if k and y==0: return 115
        return 114+(grain<6)+(grain==1)
    if kind == "landing":
        if k and x==0: return 115
        return 117+(grain>26)-(grain<5)-(k==2 and y>5)
    if kind == "drain":
        return 118 if x in (0,7) else (114 if y%2 else 116)
    if kind == "curb":
        if k: x=7-x
        return (114,118,119,123,124,123,122,117)[x]
    if kind=="paver":
        # Concrete repairs and stains break up the long affine runs.
        if y==0: return 115 if k==0 else 116
        if k==1 and x==7 and y>2: return 116
        if k==4 and 4<x+y<11 and 1<x<6: return 123 if grain<25 else 122
        if k==2 and y>=x+2: return 116+(grain>24)
        return 117-(grain<4)+(grain>=28)
    if kind=="guide":
        if k: x=7-x
        if x==1 and grain>6: return 120
        return 115+(x>1)+(grain==1)
    if kind=="market":
        if k==1 and x==0: return 114
        return (116,117,116)[k]-(grain<5)+(grain>27)
    if kind=="reflection":
        if x==0: return 114
        if 1<=x<=5 and grain>6 and y>k:
            return 120 if x==3 and y>4 else 126 if x==3 else 125
        return 115+(grain<5)
    if kind=="slate":
        if y==0 and k in (1,4): return 114
        if x==0 and k==2: return 114
        if k==3 and x+2*y>11: return 122
        if k==4 and grain<8: return 125
        return (115,116,115,116,116)[k]+(grain<3)
    if kind=="awning":
        if not y or x==0: return 115
        if y==1: return 120
        return (118,119,123)[k]
    if kind=="marquee":
        if y in (0,1) or x==0: return 115
        if y==2: return 119
        if k==1 or k==3: return 114 if x%2 else 117
        return (78 if k else 74) if y<5 else 121
    if kind=="crossbeam":
        return (113,116,114,113,114,115,117,113)[y]
    if kind=="lightbox":
        if x==0 or y==0: return 113
        if k!=1: return 114 if x%2 else 115
        if y==7 or x in (1,7): return 125
        return 74 if x in (2,6) else 75
    raise ValueError(kind)


@lru_cache(None)
def raw(kind, variant):
    return bytes(pixel(kind,variant,x,y) for y in range(8) for x in range(8))


def tiles(ramp):
    @lru_cache(None)
    def blend(a,b,c):
        if a==b==c: return b
        target = tuple(l+2*m+r for l,m,r in zip(ramp[a],ramp[b],ramp[c]))
        return min(ramp,key=lambda i:sum((4*v-s)**2 for v,s in zip(ramp[i],target)))

    @lru_cache(None)
    def filtered(texels):
        return bytes(blend(texels[i-1 if x else i], texels[i], texels[i+1 if x<7 else i])
                     for i in range(64) for x in (i%8,))

    for roof in (0,1):
        for y in range(24):
            for x in range(32):
                key = pattern(x,y,roof)
                native = raw(*key)
                middle = filtered(native)
                far = filtered(middle)
                if key[0]=="nosing":
                    far = bytes([74]) + far[1:]
                group = (far, middle, native) if roof else (far, native, middle)
                yield x,y,roof,group


def near_roof(bank, tilemap, limit):
    """Double the native square density in the unused 24 × 16 map rectangle."""
    slots = {}
    for ty in range(16):
        for tx in range(24):
            kind, variant = pattern(8+tx//2, ty//2, False)
            source = raw(kind, variant)
            pixels = bytearray()
            for y in range(8):
                for x in range(8):
                    u, v = 8*(tx%2)+x, 8*(ty%2)+y
                    ink = source[(v//2)*8+u//2]
                    # Preserve joint anchors. Give each rib a narrow bevel
                    # and keep the fasteners out of the reduced levels.
                    if kind == "zinc":
                        ink = (116,117,118,117,116,116,115,114)[u%8]
                        if v == 0:
                            ink = 114
                        elif v == 1:
                            ink = 116
                        elif v == 2 and u in (2, 10):
                            ink = 119
                        elif v == 3 and u in (2, 10):
                            ink = 114
                        elif variant == 1 and v >= 8 and 4 <= u < 7:
                            ink = 122
                    elif kind == "flashing":
                        ink = (114,115,119,118,117,116,116,116,116,116,116,116,115,115,114,114)[u]
                    pixels.append(ink)
            data = bytes(pixels)
            if data not in slots:
                if len(bank) >= limit:
                    raise ValueError("near roof overlaps common filter tiles")
                slots[data] = len(bank)
                bank.append(data)
            dest = (8+ty)*64+36+tx
            if tilemap[dest]:
                raise ValueError("near roof overlaps existing map cells")
            tilemap[dest] = slots[data]
