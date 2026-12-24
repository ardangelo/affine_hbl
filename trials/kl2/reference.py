"""Read only the L01 visibility planes and approximate physics bounds for inspection."""
import math
import os
from pathlib import Path
import re
import struct
import zipfile
from typing import NamedTuple

BASE = "Scenes/Locations/L01/L01_Main"
STEAM = Path.home()/".var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common"
INSTALL = Path(os.environ.get("KL2_ROOT", STEAM/"Kane & Lynch 2 - Dog Days")).expanduser()
ORDER = (12, 8, 7, 9, 10, 11)
ROUTE = (20, 7, 4, 8, 5, 6, 26)
NAMES = ("Second alleys", "00", "01", "Middle", "02", "03", "Market center")


class Plane(NamedTuple):
    index: int
    center: tuple
    normal: tuple
    corners: tuple
    width: float
    height: float
    travel: tuple


def xyz(p):
    # Data is X, height, Z in centimetres. Blender uses Z up.
    return p[0]/100, p[2]/100, p[1]/100


def portals(data):
    if len(data) < 20:
        raise ValueError("Truncated L01 scene graph")
    n, _, zones, _, _ = struct.unpack_from("<5I", data)
    labels = [a.decode().split('\\')[-1] for a in re.findall(rb'[ -~]{5,}', data[20+n*92:])]
    if n != 35 or len(labels) != zones or zones != 34:
        raise ValueError("Expected the L01 PC layout with 35 planes and 34 named zones")
    found = {}
    for i in range(n):
        p = struct.unpack_from('<f4I18f', data, 20 + 92*i)
        a, b = p[3:5]
        mid, normal = p[5:8], p[8:11]
        corners = [p[k:k+3] for k in range(11, 23, 3)]
        centroid = [sum(axis)/4 for axis in zip(*corners)]
        if (max(a,b) >= zones or not all(map(math.isfinite, p))
                or abs(math.hypot(*normal)-1) > 1e-5 or math.dist(mid,centroid) > .01
                or any(abs(sum((u-v)*w for u,v,w in zip(pt,mid,normal))) > .01 for pt in corners)):
            raise ValueError(f"Invalid portal plane {i}")
        if 'SubMarket' not in labels[a]+labels[b]:
            continue
        k = ORDER.index(i)
        if {a,b} != set(ROUTE[k:k+2]):
            raise ValueError(f"Unexpected L01 zone pair for P{i}")
        dx, h, dz = [(max(axis)-min(axis))/100 for axis in zip(*corners)]
        axis = (normal[0], normal[2], normal[1])
        # For these six planes the normal points toward the first listed zone.
        travel = tuple(t if b == ROUTE[k] else -t for t in axis)
        found[i] = Plane(i,xyz(mid),axis,tuple(map(xyz,corners)),math.hypot(dx,dz),h,travel)
    if set(found) != set(ORDER):
        raise ValueError("Incomplete SubMarket path")
    return [found[i] for i in ORDER]


def bounds(data):
    # Only one common three-axis clip prefix is understood. These boxes do
    # not reconstruct triangles, identify materials or determine passability.
    for m in re.finditer(rb'\x28\x00.\x27\x00.\x26\x00.', data, re.S):
        j = m.start()-20
        if j < 0 or j%16:
            continue
        x,y,z,scale,length = struct.unpack_from('<4fI', data, j)
        if not (1e4 < scale < 5e8 and 9 <= length <= min(100000,len(data)-j-20)):
            continue
        if not (15 < x < 98 and -10 <= y < -3 and 28 <= z < 95):
            continue
        w,h,l = [(n+1)*65536/scale for n in m.group()[8:1:-3]]
        if not .05 < max(w,h,l) < 16:
            continue
        group = 'Unclassified'
        if y > -4.1 or (y > -5.8 and x > 23 and z < 83):
            group = 'Upper bounds'
        elif h < .22 and min(w,l) > .8 and max(w,l) > 1.85 and y < -5.8:
            group = 'Flat surfaces'
        elif h > 2.4 and min(w,l) < 1.15:
            group = 'Partitions'
        elif .24 < h < 2.4 and max(w,l) < 5:
            group = 'Fixtures'
        yield group, (x,z,y), (w,l,h)


def read(install=INSTALL):
    path = install/(BASE+'.zip')
    if not path.is_file():
        raise FileNotFoundError(f"Set KL2_ROOT to the install containing {BASE}.zip")
    with zipfile.ZipFile(path) as source:
        planes = portals(source.read(BASE+'.sgp'))
        boxes = list(bounds(source.read(BASE+'.HVK')))
    if not boxes:
        raise ValueError('No supported L01 physics bounds')
    return planes, boxes
