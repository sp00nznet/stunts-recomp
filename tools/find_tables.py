"""find_tables.py - list the targets of unbounded jmp cs:[reg+T] tables in the lifted image
(work/stunts/unpacked.exe) as live seg:off seeds; its output is in tools/stunts_seeds.txt."""
import json, os, struct
W = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'work', 'stunts')
raw=open(os.path.join(W, 'unpacked.exe'),'rb').read()
h=struct.unpack_from('<14H',raw,0); img=raw[h[4]*16:]
segs=sorted(json.load(open(os.path.join(W, 'lift.json')))['codesegs'])
segs=[s for s in segs if s<0x2B77]
out=set()
i=0
while True:
    i=img.find(b'\x2e\xff',i+1)
    if i<0 or i>0x2B770: break
    if img[i+2] not in (0xa7,0xa6,0xa5,0xa4,0xa3,0xa2,0xa1,0xa0,0x26) : continue  # jmp cs:[reg+disp16] / [disp16]
    T=struct.unpack_from('<H',img,i+3)[0]
    seg=max(s for s in segs if s*16<=i)
    for k in range(64):
        a=seg*16+T+2*k
        v=struct.unpack_from('<H',img,a)[0]
        if v==0 and k<4: continue
        if not (abs(v-T)<0x1000): break
        out.add((seg,v))
for s,v in sorted(out): print('%04X:%04X'%(s+0x110,v))
