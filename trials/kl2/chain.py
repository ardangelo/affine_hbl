"""Four contiguous sectors, using the trial's indexed art and actor pack."""
import json
from io import BytesIO
from PIL import Image


def build_chain(src, terrain=False):
    groups = {layer['name']:layer['objects'] for layer in src.doc['layers']}
    surfaces = {f['id']: f for f in src.manifest['faces']}
    # Assemble the private portal masks out of stock 8x8 tiles. The
    # second gate's 32x32 opening allows the compact half-size vista.
    sheet = src.sheets['station.png']
    tiles = Image.open(sheet)
    atlas = Image.new('P',(tiles.width,tiles.height+128))
    atlas.putpalette(tiles.getpalette())
    atlas.paste(tiles,(0,0))
    for i,columns in enumerate(((0,1,2,2,4,5,6,7,9,9,10,11),
                                (0,1,1,2,2,5,6,9,9,10,10,11))):
        for y,sy in enumerate((0,1,1,2,4,5,6,7)):
            for x,sx in enumerate(columns):
                tile = tiles.crop((sx*8,sy*8,sx*8+8,sy*8+8))
                atlas.paste(tile,(x*8,tiles.height+i*64+y*8))
    data = BytesIO()
    atlas.save(data,format='PNG',transparency=0)
    src.inputs[sheet] = data.getvalue()
    faces = []
    for name in ('sectors','linedefs','sidedefs','things','camera-probes'):
        groups[name].clear()

    def props(**items):
        return [dict(name=k,value=v) for k,v in items.items()]

    def points(*pairs):
        return [dict(x=z,y=y) for z,y in pairs]

    def line(name, a, b, **rooms):
        groups['linedefs'].append(dict(name=name,x=0,y=0,polyline=points(a,b),
                                       properties=props(**rooms)))

    names = ['Arcade','Stacks','Lobby','Gallery']
    bounds = [0,22,52,82,102]
    # Z and screen Y in authoring units. Only the first two rooms are
    # always affine. The nested software rooms need single-span flats.
    floors = [3,3,3,5,3] if terrain else [3]*5
    for i,name in enumerate(names):
        lo,hi = bounds[i:i+2]
        lane = f'lane{i%2}'
        def side(tag, kind, back=False, v=0):
            groups['sidedefs'].append(dict(properties=props(
                linedef=tag,side='back' if back else 'front',layer=lane,
                material=f'{name}-{kind}',texture_v0=v,texture_v1=64)))

        for row,kind in enumerate(('gate','floor','ceiling','left','right')):
            gallery = (i == 3) if kind == 'gate' else (i % 2 == 1)
            style = 'Gallery' if gallery else 'Arcade'
            spec = dict(surfaces[f'{style}-{kind}'],id=f'{name}-{kind}')
            if kind == 'gate' and i < 3:
                spec['rect'] = [0,tiles.height+64*(i==2),96,64]
            if 'atlas' in spec:
                spec['atlas'] = [96*i,64*row]
            faces.append(spec)
        floor = [(lo,floors[i]),(hi,floors[i+1])]
        ceiling = [(hi,-7),(lo,-7)]
        if terrain and i == 0:
            floor[1:1] = [(4,3),(4,2.5),(6,2.5),(6,2),(8,2),(8,1.75),
                          (13,1.75),(13,3)]
        if terrain and i == 1:
            floor[1:1] = [(38.5,3),(38.5,2),(39.75,2),(39.75,3)]
            ceiling[1:1] = [(46,-7),(46,-2),(45,-2),(45,-7),
                            (39.75,-7),(39.75,-2),(38.5,-2),(38.5,-7)]
        groups['sectors'].append(dict(name=name,x=0,y=0,
            polygon=points(*reversed(floor+ceiling)) if terrain else points((lo,3),(lo,-7),(hi,-7),(hi,3)),
            properties=props(light_level=[29,23,31,26][i],layer0=lane,layer1=f'lane{1-i%2}',
                             left_wall=name+'-left',right_wall=name+'-right')))
        if not i:
            line('rear',(lo,-7),(lo,3),front_sector=name)
            side('rear','gate',v=56)
        else:
            side(names[i-1]+'-end','gate',True)
        for kind,path in [('floor',floor),('ceiling',ceiling)]:
            for j,(a,b) in enumerate(zip(path,path[1:])):
                tag = name+'-'+kind+(str(j) if len(path)>2 else '')
                line(tag,a,b,front_sector=name)
                if a[0]==b[0]:
                    side(tag,'gate',v=56)
                else:
                    side(tag,kind)
        dest = dict(back_sector=names[i+1]) if i<3 else {}
        line(name+'-end',(hi,floors[i+1]),(hi,-7),front_sector=name,**dest)
        side(name+'-end','gate')
        if dest:
            for label,z,room in [("front",hi-1,name),("back",hi+1,names[i+1])]:
                groups["camera-probes"].append(dict(name=name+" "+label,x=z,y=0,
                    properties=props(x=0,expect_sector=room,connection_linedef=name+"-end",connection_side=label)))
        # Round toward the room interior at the guard's Z on a slope.
        foot = floors[i+1] + 2*(floors[i]-floors[i+1])/(hi-lo)
        groups['things'].append(dict(name=name+' guard',x=hi-2,y=int(foot*256)/256 if terrain else 3,
            properties=props(x=[-2,3,-3,2][i],type='warden',angle_deg=180,
                             velocity_x=[16,-20,24,-16][i]/256,patrol_half_width=5)))
    src.manifest['faces']=faces
    src.inputs[src.assets.parent/'surfaces.json']=json.dumps(src.manifest).encode()
