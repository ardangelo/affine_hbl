"""Doorway plane tiles. One shared map selects three filtered character blocks."""

from functools import lru_cache

# Bank 7 shares its last entry with the animated sign in inspection mode.
PALETTE = [
    (0,0,0), (3,5,8), (5,8,11), (7,10,13), (8,12,15),
    (11,15,18), (14,18,20), (17,21,22), (22,23,21), (25,26,23),
    (8,8,7), (12,12,10), (17,16,14), (9,14,14), (15,19,18), (0,0,0),
]


def pattern(tx, ty, roof):
    """The last aisle's center falls at tile X 18.9 in the near bank."""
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
        return "wet", (tx+2*ty)%4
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
    if ty < 4:
        if tx in (1,4,8,10,16,22):
            return "flashing", ty%2
        if tx < 11:
            return "zinc", (0,1,0,3)[(tx+ty*2)%4]
        return "tar", ty%2
    if ty < 7:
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
        return "market", (tx+ty)%4
    # Two lit runs converge on the center rack, with darker service tiles.
    if tx in (15,21):
        return "reflection", ty%3
    return "slate", (tx+ty*3)%6


def pixel(kind, k, x, y):
    grain = (13*x+23*y+11*x*y+7*k)%31
    if kind=="pool":
        dist=abs(8*k+x-12)+abs(2*y-7)
        if x==0 or y%4==0: return 116 if dist<10 else 114
        if dist<5: return 120 if grain>7 else 119
        return 118 if dist<10 else 117 if dist<14 else 116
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
        if y%3==0 or not x: return 116
        if y%3==1: return (121 if k and x in (2,3,4,5) else 119)
        return 118 if k else 117
    if kind=="red_tile":
        if x%4==0 or y%4==0: return 115
        if y%4==1: return 125 if k==1 and x<4 else 118
        return 125 if k!=1 else 116
    if kind=="wet":
        if not y or not x: return 114
        if y==4: return 113
        if y in (1,5) and (x+k)%6<4:
            return 118 if k==2 else 126
        if grain<5: return 118
        return 125 if k==1 else 114
    if kind == "sky" or kind == "nosing":
        return 114 + min(2, k//2)
    if kind == "zinc":
        if y == 0: return 113
        if y == 1: return 118 if k!=3 else 117
        if y == 2 and x in (1,6): return 114
        c = (117,116,114,115)[x%4]
        return c - (grain < 3 or k==1 and y>5)
    if kind == "flashing":
        if y in (0,7): return 113
        if x in (1,6): return 118
        if x in (0,7): return 114
        if y==3 and x in (2,5): return 121
        return 122 if k else 117
    if kind == "tar":
        if x%4==0 or y==0: return 113
        if y==1: return 117
        return 114+(grain<8 or x%4==1)
    if kind == "landing":
        if y==0 or x==0: return 114
        if y==1: return 119
        return 117+(grain>18)-(k==2)
    if kind == "drain":
        return 118 if x in (0,7) else (114 if y%2 else 116)
    if kind == "curb":
        if k: x=7-x
        return (114,118,119,123,124,123,122,117)[x]
    if kind == "paver":
        # Long edge across the path, with half-bonded courses. A ground
        # texel spans 2.67 times as much depth as it does width.
        if y in (0,3,6) or x==(4 if 3<y<6 else 0):
            return 116 if grain>7 else 117
        if x==1 and y==1 and k==4: return 118
        if x==5 and y==4 and k==2: return 117
        return (123,124,119,119,123)[(k + (y>>1))%5]
    if kind == "guide":
        if k: x=7-x
        if y in (0,7): return 114
        if 1<=x<=2 and 2<=y<6: return 78 if k else 74
        return 117 if 0<x<4 else 115
    if kind == "market":
        if x==0 and y in (1,4): return 114
        if x==7 and y in (2,5): return 116
        return (117,118,117,116)[k]
    if kind in ("slate","reflection"):
        if y%4==0 or x==0: return 115
        if kind=="reflection":
            if x in (3,4,5) and y%4==1: return (57,58,126)[k]
            if x in (2,3,4,5,6) and grain>5: return 126
            return 125
        if y%4==1 and grain>2: return 117 if k<3 else 126
        return (114,115,125,115,116,125)[k]+(grain==2)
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
