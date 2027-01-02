"""First-shop indexed elevations, cabinet strips and shared paving."""
from functools import lru_cache

import numpy as np
from PIL import Image

from .asset_catalog import opaque, indexed, catalog

FACES = ('shelf', 'shutter', 'packing', 'plaster')
CASES = ('tray', 'glass', 'till', 'parcel')
SIZES = {**dict.fromkeys(FACES, (128,128)), **dict.fromkeys(CASES,(96,32))}
# Representative neutral, cool and warm material colors before lighting.
RGB = np.array([(2,3,4),(5,6,7),(8,9,10),(12,13,13),(16,17,16),(21,22,20),(27,28,25),
                (3,8,9),(6,13,14),(11,20,21),(20,30,29),(9,5,3),(15,8,4),
                (23,13,6),(31,23,12)], dtype=np.int32)


def artwork():
    files = catalog()['shop_materials']
    if files.keys() != SIZES.keys():
        raise ValueError('incomplete Shop elevations')
    return {k: opaque(files[k], size, 15) for k,size in SIZES.items()}


def reduce(image, factor, vertical=None):
    """Average each footprint in RGB before returning to the three ink ramps."""
    vertical = vertical or factor
    w,h = image.size
    colors = RGB[np.asarray(image)-1].reshape(h//vertical, vertical, w//factor, factor, 3)
    total = colors.sum(axis=(1,3))
    error = total[:,:,None,:] - RGB*factor*vertical
    match = np.argmin((error*error).sum(axis=3),axis=2)
    return Image.fromarray((match+1).astype(np.uint8))


def strips(image):
    return image.transpose(Image.Transpose.TRANSPOSE).tobytes()


# A single sampler handles every distance. All levels share the same 128 rows.
MATERIALS = tuple(family+str(n) for family,count in (
    ('shelf',6),('shutter',3),('service',3),('plaster',4),('column',4))
    for n in range(count)) + ('ad3',)
# Frequent mid-distance faces from the nine Shop replays.
RESIDENT = {'shelf0','shelf1','shelf2','shelf4','shelf5','service1','plaster1'}


def fixtures(sales, finishes):
    """Resolve named fixtures in the same order as collision and cutaway IDs."""
    names, boxes = sales["names"], sales["boxes"]
    if not isinstance(finishes, dict) or finishes.keys() != {"cases", "walls"}:
        raise ValueError("expected shop cases and walls")
    cases, walls = finishes["cases"], finishes["walls"]
    # Keep the raster's two contiguous groups and three special surfaces.
    anchors = {"shops": "shops", "lastShop": "P07-south", "westSouth": "west-south",
               "neonSouth": "neon-south", "landingWest": "landing-west",
               "baySouth": "bay-south", "bayNorth": "bay-north"}
    if not set(anchors.values()) <= set(names):
        raise ValueError("missing shop fixture in sales floor")
    ids = {key: names.index(name) for key, name in anchors.items()}
    first, last, west, neon, landing, south, north = ids.values()
    if not (0 < first <= last < west < neon and neon+1 == landing < south <= north):
        raise ValueError("invalid shop fixture groups")
    if not isinstance(cases, dict) or cases.keys() != set(names[:first]):
        raise ValueError("expected a finish for each shop case")
    styles = []
    for i, name in enumerate(names[:first]):
        if boxes[i][4] not in ("case", "rack") or cases[name] not in CASES:
            raise ValueError(f"invalid shop case finish on {name}")
        styles.append(str(CASES.index(cases[name])))

    hosts = [*range(first, last+1), west, neon, landing, *range(south, north+1)]
    if not isinstance(walls, dict) or walls.keys() != {names[i] for i in hosts}:
        raise ValueError("expected a finish for each shop wall")
    lines = ["#ifdef SHOP_RASTER", "namespace shopFixtures {"]
    for key, index in ids.items():
        lines.append(f"inline constexpr int {key} = {index};")
    lines += ["constexpr uint8_t caseStyle[] = {" + ", ".join(styles) + "};",
              "struct FaceRun { uint8_t host, side, reverse, bays[8]; };",
              "inline constexpr FaceRun runs[] = {"]
    for i in hosts:
        name = names[i]
        x0, x1, z0, z1, kind = boxes[i]
        faces = walls[name]
        # Side then reverse, matching the signed X/Z ray tests in finish().
        edges = ("z0", "z1") if i == neon else ("z0", "z1", "x1", "x0")
        if (kind not in ("wall", "endcap", "pier") or not isinstance(faces, dict)
                or faces.keys() != set(edges)):
            raise ValueError(f"invalid shop wall faces on {name}")
        for edge, key in enumerate(edges):
            side, reverse = divmod(edge, 2)
            width = z1-z0 if side else x1-x0
            count = max(1, (width+1536)//3072)
            run = faces[key]
            if count > 8 or not isinstance(run, list) or len(run) != count:
                raise ValueError(f"{name}.{key} needs {count} shop bays (maximum 8)")
            if any(material not in MATERIALS for material in run):
                raise ValueError(f"unknown material on {name}.{key}")
            lines.append(f"    {{{i}, {side}, {reverse}, {{" + ", ".join(run) + "}},")
    return lines + ["};", "}", "#endif"]


# One drawing across the full range. Keep the light on the products
# local, especially on warm service hatches and cool metal end panels.
def master(name):
    source=opaque('scenery/material-'+name+'.png',(128,128),15)
    ink=[0,1,2,3,4,4,4,4,8,8,9,9,12,12,13,13]
    if not name.startswith('shelf'):
        ink[8:]=[2,8,3,4,2,12,3,4]
    if name=='column3':
        ink=[0,1,2,2,3,3,3,3,2,2,3,3,2,2,3,3]
    result = source.point(ink+[0]*240)
    if name.startswith('shelf'):
        # Author each horizontal shelf course once. Preserve the two
        # end posts on each side and all stock between the ledges.
        # All horizontal reductions inherit exactly the same heights.
        for y in (56, 74, 92):
            result.paste(3, (2, y, 126, y+4))
            result.paste(1, (2, y+4, 126, y+7))
        result.paste(3, (2, 110, 126, 114))
    return result


def horizontal(image, factor):
    # Fixed vertical phase. Average in RGB, restricting the result to
    # steel and the warm/cool families represented within this footprint.
    cells=np.asarray(image).reshape(128,-1,factor)
    total=RGB[cells-1].sum(axis=2)
    palette=np.array([1,2,3,4,8,9,12,13])
    diff=total[:,:,None,:]-RGB[palette-1]*factor
    cost=(diff*diff).sum(axis=3)
    cost[:,:,4:6]+=1000000*(~((cells>=8)&(cells<12)).any(axis=2))[:,:,None]
    cost[:,:,6:]+=1000000*(~(cells>=12).any(axis=2))[:,:,None]
    return Image.fromarray(palette[cost.argmin(axis=2)].astype(np.uint8))


def walls():
    for name in MATERIALS:
        source=master(name)
        for mip in range(4):
            yield name,mip,strips(horizontal(source,1<<mip))


def elevations(emit):
    lines = ['#ifdef SHOP_RASTER', 'enum Finish { '+', '.join(MATERIALS)+' };']
    for name,mip,data in walls():
        if (mip==1 and name in RESIDENT) or (mip==2 and name in ('shelf0','shelf1','shelf4')):
            lines += ['#ifdef SYS_GBA', '__attribute__((section(".ewram")))', '#endif']
        lines += emit(name+'Level'+str(mip), 'uint8_t', data)
    lines += ['struct Elevation { const uint8_t* column; unsigned shift; };',
              'inline constexpr Elevation elevations[][4] = {']
    for name in MATERIALS:
        parts = ['{'+name+'Level'+str(i)+','+str(shift)+'}'
                 for i,shift in enumerate((1,2,3,4))]
        lines.append('    {'+', '.join(parts)+'},')
    return lines+['};','#endif']


def window():
    rear=np.asarray(opaque('scenery/display-dvd.png',(128,64),15))
    front=np.asarray(indexed('scenery/display-dvd-front.png'))
    if front.shape!=(64,128) or not front.any() or front.all() or front.max()>15:
        raise ValueError('invalid DVD display mask')
    return np.where(front,front,rear).T.tobytes()


PROPS = {'lightbox':(64,16),'return':(32,64)}


def objects():
    for name,size in PROPS.items():
        yield name,strips(opaque('scenery/display-'+name+'.png',size,15))


def cabinets(art):
    # The cartridge shares the compact sources' layout, but gets its own
    # elevations. Keep the existing 64-byte column stride and lid sampler.
    faces = (opaque(f'scenery/display-{name}.png', art[name].size, 15) for name in CASES)
    return b''.join(strips(face.resize((96,64),Image.Resampling.NEAREST)) for face in faces)


def compact(art, policy):
    if policy.keys() != {'case','rack','stockwall'} or policy['stockwall'] not in FACES:
        raise ValueError('invalid compact shop')
    result = {'stockwall': reduce(art[policy['stockwall']],2)}
    for name in ('case','rack'):
        if policy[name] not in CASES:
            raise ValueError('unknown counter')
        result[name] = reduce(art[policy[name]],2).resize((48,32),Image.Resampling.NEAREST)
    return result


def pattern(x,y):
    # World-locked scars in the foreground. y is the actual map row after rebasing.
    breaks = {(16,46):9, (17,47):8, (16,48):10, (15,49):6, (18,45):6, (17,49):7, (19,48):8, (16,50):9,
              (21,47):6, (15,46):8, (13,44):7, (20,44):10,
              (19,51):11, (18,51):12, (21,51):9}
    if (x,y) in breaks:
        return breaks[x,y]
    return ((x*17 + y*7 + (x^y)*3 + x*y*5) % 13) % 6


@lru_cache(None)
def ceramic(k):
    # A 1.97 m character covers sixteen worn ceramic tiles. Keep grout subtle.
    out = bytearray()
    for y in range(16):
        for x in range(16):
            i,j = x//4,y//4
            tone = (k*13 + i*11 + j*7 + i*j + k*j*3) % 17
            c = 116 if tone<5 else 117 if tone<16 else 118
            if tone==8 or tone==2: c=123
            if x%4==0 or y%4==0:
                c = 115 if tone<7 else 116
            elif (x%4==1 or y%4==1) and tone==14:
                c = 118
            if k in (6,7,8):
                a,b = ((x,y),(15-y,x),(15-x,15-y))[k-6]
                if 4<a<12 and 4<b<12:
                    edge = (0,0,0,0,0,10,10,8,7,7,6,5)[b]
                    if a>edge: c=113 if a==edge+1 or a==11 else (114,115)[(a+b)%2]
                    elif a==edge: c=118
                if b<6 and a==(12,12,13,12,11,10)[b]: c=114
            elif k in (9,10):
                a,b = (x,y) if k==9 else (y,x)
                if a==(4,5,5,6,5,6,7,9,10,10,11,10,11,12,13,13)[b]: c=114
                if 2<b<8 and a==15-b: c=115
            elif k in (11,12):
                a = x if k==11 else x+16
                if 5+abs(y-8)<a<27-abs(y-9) and 2<y<14:
                    c=114 if a in (11,12,20) else 125 if y in (6,9,10) else 115
            out.append(c)
    return bytes(out)


@lru_cache(None)
def base(k):
    """Give each grout direction the same coverage at regular resolution."""
    p=ceramic(k)
    def sample(j):
        block=(p[j],p[j+1],p[j+16],p[j+17])
        if block.count(125)>=2: return 125
        if block.count(123)>=2: return 123
        v=[116 if t==123 else 117 if t==125 else t for t in block]
        if min(v)<=114: return min(v)+int(max(v)>115)
        return (sum(v)+2)//4
    return bytes(sample(32*y+2*x) for y in range(8) for x in range(8))


def paving_at(x, y):
    """Match the regular atlas, including its six-row world rebase."""
    from .shop_planes_art import ORIGINS, paving
    if 12 <= x < 26 and 40 <= y < 54:
        return ceramic(pattern(x, y))
    row = (y-40+6) % 24
    region = 0 if row < 5 and x < 16 else 1 if x < 12 else 3 if x >= 25 else 2
    return paving(region, (x-ORIGINS[region]) % 7, row % 4)


def contact(x, y):
    """One ceramic in the aisle. Split the grout and taper broken edges."""
    p = ceramic(pattern(x//4, y//4))
    u, v = x%4*4, y%4*4
    def pixel(i,j):
        a,b = i//2, j//2
        c = p[(v+b)*16+u+a]
        if c in (113,114,125):
            # Cut a corner off an isolated two-by-two chip.
            if i%2 and j%2 and a<3 and b<3 and p[(v+b+1)*16+u+a+1] in (116,117,118):
                return 116
            return c
        c = p[(v+max(1,b))*16+u+max(1,a)]
        if not i or not j:
            return 115 if c == 116 else 116
        if i == j == 1 and c == 118:
            return 117
        return c
    return bytes(pixel(i,j) for j in range(8) for i in range(8))


def detail_tile(x,y):
    """Sparse defects in the near field, addressed by ceramic, not camera."""
    tile = bytearray(contact(x,y))
    # One selected tile per block of sixteen. Vary the position between
    # bands. Keep two anchor columns per eight tiles even on a turn.
    if y%4!=1 or x%4!=(y//4*3)%4:
        return None
    k = (x//4+3*(y//4)+x*y)%7
    for j in range(1,8):
        for i in range(1,8):
            pos=j*8+i
            if tile[pos] in (113,114,125):
                continue
            if k in (0,3):
                # A triangular spall and its exposed bevel.
                a = i if k else 8-i
                if a+j>10: tile[pos]=113 if a+j==11 else 115
                if a+j==10: tile[pos]=119
            elif k==1:
                if i==(0,3,4,4,3,4,5,5)[j] or (j==4 and i<3): tile[pos]=114
            elif k==2:
                if j in (3,4) and i not in (2,6): tile[pos]=124
            elif k in (4,5):
                if j in (2,5) and 1<i<7: tile[pos]=126 if k==4 else 118
                if j==3 and 2<i<6: tile[pos]=125
            elif 2<i<6 and 1<j<7 and (i+j)%3:
                tile[pos]=115
    return bytes(tile)


def close(bank, tilemap, limit):
    # Two independently rebound maps. The last eight contact IDs are
    # local to the displayed page, with 512 bytes of matching tile art.
    def quad(x,y):
        p = paving_at(x//2, y//2)
        start = y%2*128+x%2*8
        return b''.join(p[i:i+8] for i in range(start,start+128,16))

    def install(tiles, budget):
        unique = list(dict.fromkeys(tiles))
        data = np.array([list(t) for t in unique], dtype=np.int32)
        dist = ((data[:,None,:]-data[None,:,:])**2).sum(axis=2)
        chosen = [0]
        while len(chosen) < min(budget,len(unique)):
            chosen.append(int(dist[:,chosen].min(axis=1).argmax()))
        if len(bank)+len(chosen) > limit:
            raise ValueError('Shop paving overlaps common tiles')
        ids = len(bank)+dist[:,chosen].argmin(axis=1)
        bank.extend(unique[i] for i in chosen)
        return dict(zip(unique,ids))

    # 20 overlapping 14 x 8 windows. Zone 6 contains the original DVD aisle.
    maps = [quad(x,y) for v in (40,44,48,52,56) for u in (0,8,12,18)
            for y in range(2*v,2*v+16) for x in range(2*u,2*u+28)]
    # Transpose the second orientation so the scanline fits the same slot.
    coords = [(x,y,False) for v in range(170,202,4) for u in (64,68,72)
              for y in range(v,v+14) for x in range(u,u+8)]
    coords += [(x,y,True) for v in range(172,212,4)
               for x in range(64,78) for y in range(v,v+8)]
    def orient(t,turn):
        return bytes(t[8*i+j] for j in range(8) for i in range(8)) if turn else t
    fine = [orient(contact(x,y),turn) for x,y,turn in coords]
    slots = install([quad(x,y) for y in range(80,108) for x in range(24,52)],52)
    slots.update(install([t for t in maps if t not in slots],51))
    detail = install(fine,24)
    if len(bank)!=limit-8:
        raise ValueError('unexpected Shop contact slot allocation')
    ids, graphics = bytearray(), bytearray()
    for start in range(0,len(coords),112):
        local = []
        for i in range(start,start+112):
            x,y,turn = coords[i]
            tile = detail_tile(x,y)
            if tile is None:
                ids.append(detail[fine[i]])
            else:
                ids.append(len(bank)+len(local))
                local.append(orient(tile,turn))
        if len(local)>8:
            raise ValueError('Shop floor stream overflow')
        graphics.extend(b''.join(local+[fine[start]]*(8-len(local))))
    bank.extend(graphics[i:i+64] for i in range(0,512,64))
    pages = bytes(slots[t] for t in maps), bytes(ids), bytes(graphics)
    for x0,y0,w,h,initial in ((36,8,28,16,6),(56,24,8,14,0)):
        data = pages[int(w==8)]
        for y in range(h):
            for x in range(w):
                dest = (y0+y)*64+x0+x
                if tilemap[dest]:
                    raise ValueError('Shop paving overlaps map')
                tilemap[dest] = data[(initial*h+y)*w+x]
    return pages
