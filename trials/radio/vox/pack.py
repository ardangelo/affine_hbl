"""Convert the selected two-call Mandarin take to the GBA's signed byte format."""
from array import array
from pathlib import Path
import subprocess
import sys

def trim(path, start, end, frames):
    n=frames*96
    data=subprocess.check_output([
        'ffmpeg','-loglevel','error','-i',path,'-af',
        f'atrim=start={start}:end={end},asetpts=PTS-STARTPTS,highpass=f=145,atempo=1.11,aresample=5734',
        '-ac','1','-f','s16le','-'])
    s=array('h',data)
    if sys.byteorder!="little":
        s.byteswap()
    peak=max(map(abs,s))
    assert peak>0 and .80*n<len(s)<1.15*n
    return bytes(round(118*x/peak*min(1,i/32,(n-i-1)/70))&255 for i,x in enumerate(s[:n])).ljust(n,b'\0')

if __name__=='__main__':
    take=sys.argv[1]
    calls=trim(take,.090,.510,22)+trim(take,.989,1.370,20)
    Path(__file__).with_name("guards.pcm").write_bytes(calls)
