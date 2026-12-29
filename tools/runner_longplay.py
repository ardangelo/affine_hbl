"""Build a compact runner bank for multiboot, retaining the original pose IDs."""
from pathlib import Path
from collections import Counter

import numpy as np
from PIL import Image

from . import runner_art, reduction
from .compile_map import compile_map
from .character_poses import COMPOSED

ART = Path('gfx/lava-castle')


def cluster(tiles, ids, required, distance, limit):
    # Compare like footprints. Keep colors at grip and eye coordinates.
    ink = np.count_nonzero(tiles, axis=(1, 2))
    pools = [[] for _ in range(65)]
    bank = []
    keys = [0]*len(tiles)
    for i, _ in Counter(ids).most_common():
        tile = tiles[i]
        n = ink[i]
        if n and pools[n]:
            choices = np.array(pools[n])
            candidates = tiles[choices]
            candidates = np.concatenate((candidates, candidates[:,:,::-1]))
            cost = distance[tile, candidates].sum(axis=(1, 2))
            for y, x in required.get(i, ()):
                cost[candidates[:, y, x] != tile[y, x]] += limit
            best = cost.argmin()
            if cost[best] < limit:
                keys[i] = keys[choices[best%len(choices)]] | (32768 if best >= len(choices) else 0)
                continue
        keys[i] = len(bank)
        bank.append(tile)
        if not n:
            continue
        radius = (limit-1)//distance[0, 1]
        for slot in range(max(1, n-radius), min(65, n+radius+1)):
            pools[slot].append(i)
    return np.array(bank), keys


def classify(bank, keys, locks, counts, distance):
    # Pin individual eye and grip pixels even when their containing group
    # can be represented by a close match elsewhere in the bank.
    groups, rev = np.unique(bank.reshape(-1,4), axis=0, return_inverse=True)
    rev = rev.reshape(-1,16)
    weights = np.bincount(rev.flatten(), weights=counts.repeat(16)).astype(np.int64)
    pinned = np.zeros_like(groups, dtype=bool)
    for tile, points in locks.items():
        key = keys[tile]
        for y, x in points:
            if key & 32768:
                x ^= 7
            pinned[rev[key&32767, 2*y+x//4], x%4] = True
    # Preserve all flash and outline masks. First fit mandatory patterns
    # in order of most constraints, then the most frequent remaining colors.
    cost = np.zeros((len(groups),len(groups)), np.int32)
    for j in range(4):
        cost += distance[groups[:,j,None], groups[None,:,j]]
        cost += 50000*(pinned[:,j,None] & (groups[:,j,None]!=groups[None,:,j]))
    chosen = set()
    error = np.full(len(groups), 50000, dtype=np.int32)
    order = np.argsort(-weights, kind='stable')
    order = order[np.argsort(-pinned[order].sum(axis=1), kind='stable')]
    for index in order:
        if error[index] >= 50000:
            chosen.add(index)
            error = np.minimum(error, cost[:,index])
    if len(chosen) > 256:
        raise ValueError('Too many required Longplay runner patterns')
    while len(chosen) < min(len(groups),256):
        candidate = (weights*error).argmax()
        chosen.add(candidate)
        error = np.minimum(error,cost[:,candidate])
    table = sorted(chosen)
    packed = cost[:,table].argmin(axis=1)[rev]
    return groups[table],packed


def pack_dense(tiles):
    # Dense tiles are 16 consecutive group codes. Join matching tails
    # and heads, longest first, keeping every start halfword-aligned.
    paths = [[i] for i in range(len(tiles))]
    shared = [0]*len(tiles)
    for overlap in range(14, 0, -2):
        starts = {}
        for i, path in enumerate(paths):
            if path:
                prefix = bytes(tiles[path[0]][:overlap])
                starts.setdefault(prefix, set()).add(i)
        for i, path in enumerate(paths):
            while path:
                choices = starts.get(bytes(tiles[path[-1]][-overlap:]))
                if not choices:
                    break
                # Only join different live paths. Prefer the first tile
                # in source order on ties, regardless of set iteration.
                j = min((k for k in choices if k != i), default=None)
                if j is None:
                    break
                choices.remove(j)
                shared[paths[j][0]] = overlap
                path.extend(paths[j])
                paths[j] = []
    offsets, data = [0]*len(tiles), []
    for path in paths:
        for i in path:
            offsets[i] = (len(data)-shared[i])//2
            data.extend(tiles[i][shared[i]:])
    return offsets, data


def compact_maps(maps):
    # Both orientations use one sparse map. 11xx names a direct part
    # index, never another alias. Decode first, then swap tile keys.
    rows, first, aliases = [], {}, {}
    for i, row in enumerate(maps):
        reverse = tuple(row[j^7]^0x8000 if row[j^7] else 0 for j in range(32))
        if reverse in first and any(row):
            aliases[i] = first[reverse]
        else:
            first.setdefault(row, i)
            rows.append(row)
    if len(maps) >= 16384:
        raise ValueError('Longplay part index overflow')
    starts, entries = runner_art.pack_maps(rows)
    offsets = iter(starts)
    return [0xc000 | aliases[i] if i in aliases else next(offsets)
            for i in range(len(maps))], entries


def build(limit=None, *, patches=None, folder=COMPOSED):
    policy = reduction.policy()
    if limit is None:
        limit = policy["runner_error_limit"]
    cover, aimed, sockets, eyes, sprint = [], [], [], [], []
    if patches is None:
        patches = compile_map(Path('maps/doorway.json'))['sprite_patches']
    source, ids, legs, actions = runner_art.compile_sheet(
        patches, ART/'armory.png', ART/'actors.png', cover, sprint)
    from .character_selection import remap
    source,pose_base=remap(source,ids,legs,actions,cover,aimed,sprint,folder,eyes,sockets,policy)
    with Image.open(ART/'armory.png') as image:
        colors = np.array(image.getpalette()[:48]).reshape(16, 3)
    distance = ((colors[:,None]-colors[None,:])**2).sum(axis=2)//100
    family = np.array([0,1,1,1,1,2,2,3,3,3,3,4,4,5,5,5])
    distance += 300*(family[:,None] != family[None,:])
    distance[0,:] = distance[:,0] = 2500
    distance[6,:] = distance[:,6] = 50000
    np.fill_diagonal(distance, 0)

    indices, tiles, refs = {}, [], []
    for raw in source:
        pixels = bytes(v for b in raw for v in (b & 15, b >> 4))
        if pixels not in indices:
            key = len(tiles)
            tile = np.frombuffer(pixels,np.uint8).reshape(8,8)
            indices[tile[:,::-1].tobytes()] = key | 32768
            indices[pixels] = key
            tiles.append(tile)
        refs.append(indices[pixels])
    locks = {}
    for i, uv in enumerate(sockets):
        first = i//91 * 92
        pair = aimed[first+1+i%91]
        for point in (uv, eyes[i]):
            x, y = point & 255, point >> 8
            part = aimed[first] + ((pair >> (8*(y//32))) & 255)
            ref = refs[ids[32*part+8*((y//8)%4)+x//8]]
            locks.setdefault(ref & 32767,set()).add((y%8, (x%8) ^ (7 if ref & 32768 else 0)))
    tiles = np.array(tiles)
    bank, keys = cluster(tiles, [refs[k]&32767 for k in ids], locks, distance, limit)
    counts = np.bincount([keys[refs[k]&32767]&32767 for k in ids])
    distance[0,1:] = distance[1:,0] = 50000
    groups, packed = classify(bank, keys, locks, counts, distance)
    stream, raw, offsets = [], [], []
    for tile in packed.tolist():
        if tile.count(0) <= 3:
            offsets.append(None)
            raw.append(tile)
        else:
            offsets.append(len(stream))
            mask = sum(1<<j for j,code in enumerate(tile) if code)
            stream.extend((mask & 255, mask >> 8))
            stream.extend(code for code in tile if code)
    # Low keys address byte-packed sparse records. Dense keys index
    # halfwords. Bit 15 mirrors, and 0xffff cannot be cached as key+1.
    starts, dense = pack_dense(raw)
    print("MB sizes",len(raw),len(stream),len(dense),len(ids)//32)
    if len(stream) > 0x4800 or max(starts, default=0) >= 0x37ff:
        raise ValueError('Longplay runner dictionary exceeds 15-bit offsets')
    positions = iter(starts)
    offsets = [0x4800+next(positions) if v is None else v for v in offsets]
    codes = [keys[ref&32767] ^ (ref&32768) for ref in refs]
    if offsets[0] or any(packed[0]):
        raise ValueError('Longplay Runner tile zero must be blank')
    codes = [offsets[k&32767] | (k&32768) for k in codes]
    maps = [tuple(codes[k] for k in ids[pos:pos+32]) for pos in range(0,len(ids),32)]
    starts, entries = compact_maps(maps)
    words = groups.dot([1,16,256,4096]).tolist()
    return dict(smallBase=[pose_base],footprints=runner_art.footprints(ART), groups=words,stream=stream, dense=dense, starts=starts, entries=entries,
                legs=legs, actions=actions, cover=cover, aimed=aimed, sockets=sockets, eyes=eyes, sprint=sprint)
