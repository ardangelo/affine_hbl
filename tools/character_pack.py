"""Compact player components. Keep ordinary OBJ keys directly addressable."""
from collections import Counter
from struct import unpack

def retained(data,bank,first):
    # The original upper body, cover, action and incline banks still serve
    # unarmed play. The two rifle companions follow them in the same table.
    used=set(range(bank,first))
    for actor,start in enumerate((0,data['partnerBase'][0])):
        def tab(k):
            return data['partner'+k.capitalize() if actor else k]
        def pose(base,pair):
            used.update((start+base+(pair&255),start+base+(pair>>8)))
        used.update(start+i*4 for i in range(9))
        used.update(start+i for i in tab('legs'))
        for key in tab('actions')[:18]:
            pose(0,key)
        for key in tab('cover')[1:71]:
            pose(tab('cover')[0],key)
        sprint=tab('sprint')
        for v in range(9):
            for key in sprint[17*v+1:17*v+5]:
                pose(sprint[17*v],key)
        inc=tab('incline')
        used.update(start+i for i in inc[:32])
        for row,v in enumerate((0,1,5,6,3)):
            used.update(start+sprint[17*v]+i for i in inc[32+32*row:40+32*row])
    assert max(used)<first
    return used

def encode(tiles,data):
    # One byte for a common eight-pixel row, two for the next 8192.
    # A literal is an escape and the original four little-endian bytes.
    rows=[v for t in tiles for v in unpack('<8I',t)]
    table=[v for v,n in Counter(rows).most_common(223+8192) if n>=2]
    words={v:i for i,v in enumerate(table)}
    out=bytearray()
    offsets=[]
    pages=[]
    for i,v in enumerate(rows):
        if i%8192==0: pages.append(len(out))
        if i%8==0: offsets.append(len(out)-pages[-1])
        k=words.get(v)
        if k is None:
            out.append(255)
            out.extend(v.to_bytes(4,'little'))
        elif k<223: out.append(k)
        else:
            out.extend((223+((k-223)>>8),(k-223)&255))
    data.update(tileRows=table,tileBytes=out,tileOffsets=offsets,tilePages=pages)
    if decode(data)!=tiles: raise ValueError('Tile stream mismatch')
    print('Lossless rows',len(tiles)*32,'to',len(out)+2*len(offsets)+4*(len(pages)+len(table)))

def decode(data):
    result=[]
    codes=data['tileBytes']
    rows=data['tileRows']
    for i,offset in enumerate(data['tileOffsets']):
        pos=data['tilePages'][i>>10]+offset
        raw=bytearray()
        for _ in range(8):
            key=codes[pos]
            pos+=1
            if key==255:
                raw.extend(codes[pos:pos+4])
                pos+=4
            else:
                if key>=223:
                    key=223+(key-223)*256+codes[pos]
                    pos+=1
                raw.extend(rows[key].to_bytes(4,'little'))
        result.append(bytes(raw))
    return result

def pack(tiles,ids,data,bank):
    first=data['bodyBase'][0]
    used=retained(data,bank,first)
    index={0:0}
    # Covering the stationary teammate during a vault can coincide with
    # the portal handoff. The level rifle can also fill the screen during a simultaneous raise.
    zoom=[]
    for actor in (0,188):
        for cell in (actor, actor+1, actor+80, actor+81):
            start=32*bank+64*cell
            for key in ids[start:start+64]:
                if key in index: continue
                index[key]=len(index)
                raw=tiles[key]
                for y in (0,4):
                    for x in (0,2):
                        for row in range(y,y+4):
                            for v in raw[4*row+x:4*row+x+2]:
                                zoom.extend((17*(v&15),17*(v>>4)))
    data['zoomStill']=zoom
    for pos in range(first):
        for i in range(pos*32,pos*32+32):
            ids[i]=index.setdefault(ids[i],len(index)) if pos in used else 0
    dense=[tiles[j] for j in index]

    data['zoomPairs']=[17*(i&15)+4352*(i>>4) for i in range(256)]
    # The active set fits a single 16-bit dictionary after composition.
    # Both characters share the same keys. Reuse dense companion tiles too.
    edges=data['bodyBase']+[len(ids)//32]
    lookup={t:i for i,t in enumerate(dense)}
    # The rail vault coincides with a costly two-player portal crossing.
    # Keep these short transfers native, including the landing.
    for who,base in enumerate(data['bodyBase'][::2]):
        for gun in range(4):
            bias=data['bodyBias'][2*who+1]
            for pose in (0,1,2,3,81,82):
                i=32*base+64*(4516+gun*329+246+pose)
                for key in ids[i:i+64]:
                    t=tiles[key+bias]
                    lookup.setdefault(t,len(lookup))
    dense=list(lookup)
    data['direct']=list(unpack('<%dH'%(16*len(dense)),b''.join(dense)))
    for j,bias in enumerate(data['bodyBias']):
        for i in range(32*edges[j],32*edges[j+1]):
            tile=tiles[bias+ids[i]]
            ids[i]=lookup.setdefault(tile,len(lookup))
    if len(lookup)>65535: raise ValueError(f'Player keys overflow {len(lookup)}')
    data.pop('bodyBias')
    encode(list(lookup)[len(dense):],data)
    maps(ids,data)
    print('Direct tiles',len(dense),'active tiles',len(lookup)-len(dense))
def maps(ids,data):
    # Keep unarmed and companion maps directly addressable. The active
    # player's complete poses need no predecessor to decode either half.
    first = data['bodyBase'][0]
    dense, sparse, starts, records, keys = {}, {}, [], [], []
    for i in range(0,len(ids),32):
        row = tuple(ids[i:i+32])
        if len(starts)<first:
            starts.append(dense.setdefault(row,len(dense)))
            continue
        if row not in sparse:
            sparse[row] = len(sparse)
            mask = sum(1<<j for j,key in enumerate(row) if key)
            records.extend((len(keys),mask))
            keys.extend(key for key in row if key)
        starts.append(sparse[row])
    if max(len(dense),len(sparse),len(starts))>=65535:
        raise ValueError('Map index overflow')
    data.update(starts=starts,entries=[key for row in dense for key in row],
                bodyMaps=records,bodyKeys=keys)
    print(f'{len(dense)} direct and {len(sparse)} sparse half maps, {len(keys)} occupied slots')
