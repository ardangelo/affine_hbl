"""Read-only evidence for this Steam build. No installed data is needed to play."""
import argparse
import csv
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
from zipfile import ZipFile

steam = Path.home()/".var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common"
default = steam/"Kane & Lynch 2 - Dog Days"
digest = "25a1efaa27a5be73ebc380bb64116ba98b09d7b9c318d3f89478983da8032dbd"
# Preferred image addresses, with exact instruction boundaries for objdump.
regions = {
    "init": (0x641410, 0x6414ec),
    "bind": (0x8cce40, 0x8ccecb),
    "select": (0x565210, 0x56546d),
    "switch": (0x59c1d0, 0x59c275),
    "update": (0x80c7b0, 0x80c983),
    "event": (0x7952c0, 0x79531a),
    "aim": (0x867e30, 0x8680ae),
    "pose": (0x510500, 0x510696),
    "keys": (0x7e95e0, 0x7e9906),
    "sample": (0x422c50, 0x422ed2),
    "indices": (0x81e6f0, 0x81e74c),
    "position": (0x7afb00, 0x7afbc9),
    "quaternion": (0x4f85f0, 0x4f8704),
    "matrix": (0x869040, 0x869140),
    "basis": (0x5dfce0, 0x5dfe2f),
}

def profiles(data, names):
    if not data.startswith(b"IOPacked v0.1"):
        raise ValueError("Unexpected L01 property file")
    end = 31 + struct.unpack_from("<I",data,27)[0]
    strings = data[31:end].split(b"\0")
    tag = b"\x0c" + struct.pack("<I",strings.index(b"DocuCamProfile")) + b"\x02"
    # Two object references, three floats, profile enum. Check typed fields
    # before following indices. Duplicate state names are intentional.
    for match in re.compile(re.escape(tag)).finditer(data,end):
        pos = match.end()
        if data[pos:pos+30:5] != b"\x0c\x0c\x0a\x0a\x0a\x0e":
            raise ValueError(f"Unknown record at {pos:#x}")
        first, second, x, y, z, state = [
            struct.unpack_from("<"+fmt,data,pos+1+5*i)[0] for i,fmt in enumerate("IIfffI")]
        path = strings[first].decode().split("\\")
        if not path[-2].startswith("Cam_Handheld_") or strings[second]:
            raise ValueError(f"Unexpected reference at {pos:#x}")
        label = strings[state].decode()
        yield [hex(match.start()+1),names.index(label),label,*path[-2:],*(round(v,5) for v in (x,y,z))]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root",type=Path,default=os.getenv("KL2_ROOT",default))
    parser.add_argument("--disassemble",choices=regions)
    args = parser.parse_args()
    root = args.root.expanduser()
    exe = root/"kl2.exe"
    image = exe.read_bytes()
    if hashlib.sha256(image).hexdigest() != digest:
        parser.error("Unrecognized kl2.exe. Addresses are specific to the documented build.")
    if args.disassemble:
        start,end = regions[args.disassemble]
        subprocess.run(["objdump","-d","-Mintel",f"--start-address={start}",
                        f"--stop-address={end}",str(exe)],check=True)
        return
    # .data and .rdata have different VA-to-file biases in this PE.
    pointers = struct.unpack_from("<42I",image,0xcf6680-0x401000)
    names = [image[p-0x400c00:p-0x400c00+64].split(b"\0",1)[0].decode() for p in pointers]
    if names[41] != "None" or names[20] != "OnReload":
        parser.error("Profile enum mismatch")
    with ZipFile(root/"Scenes/Locations/L01/L01_Main.zip") as archive:
        rows = list(profiles(archive.read("Scenes/Locations/L01/L01_Main.prp"),names))
    if len(rows) != 61:
        parser.error("Expected 61 L01 camera profiles")
    writer = csv.writer(sys.stdout)
    writer.writerow(["prp_offset","slot","state","group","reference","gain_38","gain_3c","gain_40"])
    writer.writerows(rows)

if __name__ == "__main__":
    main()
