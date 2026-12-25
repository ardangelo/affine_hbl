"""Read L01's sparse MatPosAnim tracks from the installed PC data, without extraction."""
from bisect import bisect_right
from dataclasses import dataclass
from math import asin, atan2, degrees, isfinite, sqrt
import os
from pathlib import Path
import re
import struct
from zipfile import ZipFile

import docucam

OUT = Path(__file__).resolve().parents[2]/"build/sump07/curves"
FPS = 16777216/561792
UNITS = 50  # comparison scale in PC coordinates per stage unit, not game metadata


def require(condition, message):
    if not condition:
        raise ValueError(message)


def indices(data, offset, count):
    """0x81e6f0. Index zero is implicit. Remaining indices are MSB first."""
    bits = data[offset]
    require(1 <= bits <= 16, "Unsupported key index width")
    result = [0]
    for i in range(count-1):
        byte, skip = divmod(i*bits, 8)
        start = offset+1+byte
        word = int.from_bytes(data[start:start+3], "big")
        result.append((word >> (24-skip-bits)) & ((1 << bits)-1))
    return result


def unit(q):
    length = sqrt(sum(v*v for v in q))
    return tuple(v/length for v in q)


def matrix(q):
    """XYZW stored as signed shorts. Return the three PC basis vectors in file order."""
    x,y,z,w = q
    return ((2*(x*z+w*y), 2*(y*z-w*x), 1-2*(x*x+y*y)),
            (2*(x*y-w*z), 1-2*(x*x+z*z), 2*(y*z+w*x)),
            (1-2*(y*y+z*z), 2*(x*y+w*z), 2*(x*z-w*y)))


def angles(q):
    # The -90° Y correction at 0x5dfd4b makes the first quaternion
    # matrix column forward. Use elevation of this axis, in degrees.
    back_right, up, forward = matrix(unit(q))
    return (degrees(asin(forward[1])), degrees(atan2(forward[0],forward[2])),
            degrees(atan2(-back_right[1],up[1])))


@dataclass
class Channel:
    times: list
    values: list

    def at(self, frame):
        i = bisect_right(self.times,frame)-1
        if i < 0:
            return self.values[0]
        if i == len(self.times)-1:
            return self.values[i]
        t = (frame-self.times[i])/(self.times[i+1]-self.times[i])
        return tuple(a+(b-a)*t for a,b in zip(self.values[i],self.values[i+1]))


def channel(data, header, n, rotation):
    lookup, inverse, start = struct.unpack_from("<3I",data,header)
    index = indices(data,lookup,n)
    require(index[-1] < n, "Too many keys")
    times = indices(data,inverse,index[-1]+1)
    require(times[-1] == n-1 and all(a < b for a,b in zip(times,times[1:])),
            "Key times do not cover the take")
    require(all(bisect_right(times,i)-1 == v for i,v in enumerate(index)),
            "Inconsistent frame and key lookup tables")
    if rotation:
        values = [tuple(x/32512 for x in struct.unpack_from("<4h",data,start+i*8))
                  for i in range(len(times))]
        require(all(abs(sum(x*x for x in q)-1)<0.00011 for q in values), "Non-unit key")
        require(all(sum(x*y for x,y in zip(a,b))>0.98 for a,b in zip(values,values[1:])),
                "Unexpected large rotation or reversed quaternion")
    else:
        values = [struct.unpack_from("<3f",data,start+i*12) for i in range(len(times))]
        require(all(isfinite(x) for p in values for x in p), "Non-finite translation")
    return Channel(times,values)


@dataclass
class Track:
    name: str
    header: int
    rate: int
    frames: int
    rotation: Channel
    position: Channel

    def sample(self, frame):
        # Use relative displacement and calibrated orientation. The game
        # subtracts its stored position, not its starting pitch.
        pos = tuple(a-b for a,b in zip(self.position.at(frame),self.position.values[0]))
        return (*pos,*angles(self.rotation.at(frame)))


def read():
    root = Path(os.getenv("KL2_ROOT",docucam.default)).expanduser()
    prefix = "Scenes/Locations/L01/L01_Main"
    with ZipFile(root/(prefix+".zip")) as archive:
        data = archive.read(prefix+".buf")
        props = archive.read(prefix+".prp")
    require(props.startswith(b"IOPacked v0.1"), "Expected PC properties")
    strings = props[31:31+struct.unpack_from("<I",props,27)[0]].split(b"\0")
    anim = b"\x0c"+struct.pack("<I",strings.index(b"MatPosAnim"))+b"\x02"
    # First handheld cluster. The explosion and three following events
    # have identical starting poses and just one KEYS header between them.
    start = data.index(b"Cam_Handheld_2\0",data.index(b"AllLevels/Cam_Handheld.zip"))
    end = data.index(b"DocuCam_1\0",start)
    headers = [m.start() for m in re.compile(b"SYEK").finditer(data,start,end)]
    records = [m.start() for m in re.finditer(re.escape(anim),props)]
    require(len(headers)==28 and len(records)>=31 and
            all(r==records[0]+i*181 for i,r in enumerate(records[:31])),
            "Unknown L01 MatPosAnim layout")
    tracks = {}
    for j,h in enumerate(headers):
        # Match in serialization order and cross-check every transform.
        row = records[j if j<=14 else j+3]
        require(props[row+50]==props[row+55]==10, "Missing MatPosAnim rate")
        rate = struct.unpack_from("<f",props,row+56)[0]
        require(rate in (25,60), "Unexpected source rate")
        title = re.findall(rb"[ -~]{3,}",data[h-64:h-16])[-1].decode()
        name = title.removesuffix("_Cam") if j else "GroupRoot"
        size,n,first,last,step = struct.unpack_from("<5I",data,h+4)
        require((size,first,last,step)==(48,0,n-1,1) and 2<=n<=1500, "Unexpected KEYS")
        rot = channel(data,h+24,n,True)
        pos = channel(data,h+36,n,False)
        basis = [v for axis in matrix(rot.values[0]) for v in axis]
        for offset, actual in [(-88,basis),(-37,pos.values[0])]:
            for k,v in enumerate(actual):
                p = row+offset+5*k
                require(props[p-1]==10 and abs(struct.unpack_from("<f",props,p)[0]-v)<0.0001,
                        f"{name} basis or position mismatch")
        require(name not in tracks, "Repeated clip name")
        tracks[name] = Track(name,h,int(rate),n,rot,pos)
    return tracks


if __name__ == "__main__":
    for clip in read().values():
        pitch = [clip.sample(i)[3] for i in range(clip.frames)]
        print(f"{clip.name:36} {clip.frames:4} @ {clip.rate}   {min(pitch):7.3f}..{max(pitch):7.3f} deg")
