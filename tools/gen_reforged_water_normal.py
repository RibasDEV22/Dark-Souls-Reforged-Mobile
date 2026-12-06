#!/usr/bin/env python3
"""Generate an original, tileable linear RGBA water normal/foam texture."""
import math, struct, zlib, pathlib, argparse
TAU=math.tau
# Periodic integer wavevectors, distinct amplitude and phase.
WAVES=[(3,2,.024,.4),(-2,5,.019,1.8),(7,-4,.010,2.7),(11,9,.005,.8),(-17,8,.003,4.3),(23,-19,.0015,2.2)]
def pixel(u,v):
    dx=dy=h=0.0
    for kx,ky,a,phase in WAVES:
        q=TAU*(kx*u+ky*v)+phase
        s=a*TAU*math.cos(q)
        dx+=s*kx;dy+=s*ky;h+=a*math.sin(q)
    x,y,z=-dx,-dy,1.0
    length=math.sqrt(x*x+y*y+z*z)
    encode=lambda v:round(max(0,min(1,v))*255)
    return bytes((encode(.5+.5*x/length),encode(.5+.5*y/length),encode(.5+.5*z/length),encode(.5+5*h)))
def chunk(tag,data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data)&0xffffffff)
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("output",type=pathlib.Path)
    ap.add_argument("--size",type=int,default=256,choices=(64,128,256,512))
    a=ap.parse_args(); n=a.size
    raw=b"".join(b"\0"+b"".join(pixel((x+.5)/n,(y+.5)/n) for x in range(n)) for y in range(n))
    png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",n,n,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b"")
    a.output.parent.mkdir(parents=True,exist_ok=True); a.output.write_bytes(png)
if __name__=="__main__": main()
