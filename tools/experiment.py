"""EchoGrid UART stimulus and MCU-time validator. Run from repository root."""
import argparse, datetime, hashlib, json, random, re, socket, time
from pathlib import Path

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def validate(d, mode):
    raw=(d/'uart.raw').read_text(errors='replace')
    beats=[(int(n),int(t)) for n,t in re.findall(r'^BEAT n=(\d+) t=(\d+)',raw,re.M)]
    end=re.findall(r'^END t=(\d+)',raw,re.M)
    total=re.findall(r'^TOTAL t=(\d+)',raw,re.M)
    checks={'once':raw.count('BOOT ')==1,'end':len(end)==1,'total':len(total)==1,
            'firmware':sha(d/'firmware.elf')==sha(Path('firmware/build/firmware.elf')),
            'native':(d/'wokwi.vcd').is_file() and (d/'wokwi.vcd').stat().st_size>100,
            'stats':raw.count('STAT name=')>=11}
    duration=beats[-1][1]-beats[0][1] if beats else 0
    if mode in ('S2','rehearsal'):
        checks['continuous']=bool(beats) and all(n==i+1 for i,(n,t) in enumerate(beats)) and all(
            4850<=b[1]-a[1]<=5150 for a,b in zip(beats,beats[1:]))
        checks['interval']=duration>=(3600000 if mode=='S2' else 180000)
        checks['traffic']=raw.count('SCAN t=')==len(beats)-1 and raw.count('R id=')==len(beats)-1
        checks['error_free_uart']='ore=0 drop=0 txerr=0' in raw.split('STATUS')[-1]
        checks['readback']='RELOAD slot_plus1=' in raw
    result=dict(mode=mode,valid=all(checks.values()),checks=checks,beats=len(beats),
                elapsed_mcu_ms=duration,first=beats[:1],last=beats[-1:],end=end,
                sha256={f.name:sha(f) for f in d.iterdir() if f.suffix in ('.elf','.hex','.vcd','.raw','.jsonl')})
    (d/(mode+'.result.json')).write_text(json.dumps(result,indent=2)+'\n')
    print(result)
    return result['valid']

def capture(d,mode,control,port):
    def act(a):
        print(datetime.datetime.now().astimezone().isoformat(),a,flush=True)
        if control: control.write_text(a)
    rng=random.Random(36)
    with (d/'input.jsonl').open('x') as stimulus,(d/'uart.raw').open('xb') as out:
        start=time.monotonic()
        act('start')
        try:
            while True:
                try:
                    s=socket.create_connection(('127.0.0.1',port),timeout=1)
                    break
                except OSError:
                    if time.monotonic()-start>25: raise
                    time.sleep(.04)
            def send(data):
                print(json.dumps([datetime.datetime.now().astimezone().isoformat(),data]),file=stimulus,flush=True)
                s.sendall(data.encode())
            s.settimeout(.02)
            buffer=b''
            ending=False;first=None;last=time.monotonic()
            boot=None;index=0;next_time=0
            with s:
                while True:
                    now=time.monotonic()
                    if now-last>45: raise TimeoutError('no UART')
                    if boot and not ending and now>=next_time:
                        if mode=='S3' and index<46:
                            send('MAP\n'+'\r'*rng.randint(14,188)+'SCAN\nSTATUS\n')
                            next_time=now+1.05
                            index+=1
                        elif mode=='boundary':
                            cmds=['STATUS','SCAN\nSCAN','OFF','SCAN\nSTATUS\nMAP','ON','STATUS','STATUS',
                                  'MAP\n'+'STATUS\n'*32+'SCAN','STATUS','RELOAD']
                            if index<len(cmds): send(cmds[index]+'\n')
                            else: send('STATS\n');ending=True
                            index+=1;next_time=now+.43
                        elif mode in ('near','far','noecho','restart','late'):
                            if index==0:send('MAP\nSTATUS\n')
                            elif index<=32:send('SCAN\n')
                            else:send('RELOAD\nMAP\nSTATS\n');ending=True
                            index+=1; next_time=now+.19
                        elif mode=='sweep':
                            if index<10:send('MAP\n'*(index+1)+'SCAN\nSTATUS\n')
                            else:send('STATS\n');ending=True
                            index+=1;next_time=now+.55
                    try: data=s.recv(8192)
                    except socket.timeout:continue
                    if not data: raise EOFError('UART closed')
                    last=time.monotonic()
                    out.write(data);out.flush()
                    buffer+=data
                    while b'\n' in buffer:
                        row,buffer=buffer.split(b'\n',1)
                        if row.startswith((b'ASSERT ',b'FATAL ')):
                            raise RuntimeError(row.decode(errors='replace'))
                        if row.startswith(b'BOOT '):
                            if boot:raise ValueError('unexpected reset')
                            boot=last;next_time=last+.45
                        if row.startswith(b'END ') and ending:return
                        b=re.match(rb'BEAT n=(\d+) t=(\d+)',row)
                        if not b or ending: continue
                        seq,t=map(int,b.groups())
                        if first is None:first=t
                        if mode in ('S1','S3') and seq>=13:
                            send('STATS\n');ending=True
                        if mode in ('S2','rehearsal'):
                            if t-first>=(3600000 if mode=='S2' else 180000):
                                send('RELOAD\nSTATS\n');ending=True
                            else: send('SCAN\n'+('MAP\n' if seq%12==0 else ''))
        finally:
            act('stop')
            vcd=Path('wokwi.vcd')
            for _ in range(120):
                if vcd.exists():
                    size=vcd.stat().st_size;time.sleep(1)
                    if size and size==vcd.stat().st_size:
                        vcd.rename(d/vcd.name);break
                else:time.sleep(.5)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('directory',type=Path)
    p.add_argument('mode',choices='near far noecho restart late sweep boundary S1 S2 S3 rehearsal'.split())
    p.add_argument('--control',type=Path,help='optional start/stop file for the local VS Code launcher')
    p.add_argument('--port',type=int,default=49731)
    a=p.parse_args()
    a.directory.mkdir(exist_ok=True,parents=True)
    try:
        capture(a.directory,a.mode,a.control,a.port)
    except (OSError,RuntimeError,ValueError,EOFError) as err:
        if (a.directory/'uart.raw').exists() and (a.directory/'firmware.elf').exists():
            validate(a.directory,a.mode)
            path=a.directory/(a.mode+'.result.json')
            report=json.loads(path.read_text())
            report.update(valid=False,error=str(err))
            path.write_text(json.dumps(report,indent=2)+'\n')
        raise
    if not validate(a.directory,a.mode):raise SystemExit(1)
