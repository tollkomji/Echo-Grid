"""Cold-start fixtures for the Wokwi stand. Restore originals on exit."""
import json,struct,sys,zlib,subprocess
from pathlib import Path

def seed(image):
    # A completed 750 mm cell followed by a torn doubleword sequence.
    grid=bytearray(112)
    struct.pack_into('<I',grid,0,3)
    struct.pack_into('<IHHHBB',grid,4+4*12,3,740,760,750,3,0)
    record=grid+struct.pack('<IIQ',zlib.crc32(grid),1,0x475249442d454e44)
    grid[0]=4
    record+=grid[:48]
    result=[]
    copied=0
    for line in image.splitlines(keepends=True):
        off=int(line[3:7],16)-0x7000
        count=int(line[1:3],16)
        if line[7:9]==b'00' and off+count>0 and off<len(record):
            segment=bytearray.fromhex(line[1:].strip().decode())[:-1]
            low,high=max(0,off),min(off+count,len(record))
            segment[4+low-off:4+high-off]=record[low:high]
            copied+=high-low
            line=b':'+(segment+bytes([-sum(segment)&255])).hex().upper().encode()+b'\r\n'
        result.append(line)
    assert copied==len(record)
    return b''.join(result)

def run(mode,cmd):
    diagram=Path('diagram.json')
    model=Path('firmware/build/model.hex')
    original=diagram.read_bytes()
    image=model.read_bytes()
    d=json.loads(original)
    try:
        if mode=='restart': model.write_bytes(seed(image))
        elif mode=='noecho':
            d['connections']=[x for x in d['connections'] if x[0]!='range:ECHO']
        elif mode=='late':
            d['connections']=[x for x in d['connections'] if x[0]!='level:SDA']
        elif mode in ('near','far'):
            next(p for p in d['parts'] if p['id']=='range')['attrs']['distance']='3' if mode=='near' else '390'
        else: raise ValueError(mode)
        diagram.write_text(json.dumps(d,indent=2)+'\n')
        subprocess.run(cmd,check=True)
    finally:
        diagram.write_bytes(original)
        if mode=='restart':model.write_bytes(image)
if __name__=='__main__':run(sys.argv[1],sys.argv[2:])
