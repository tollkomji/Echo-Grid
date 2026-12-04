"""Compare MCU counters with Wokwi's native 1 ns VCD. No wall-clock timing."""
import collections, hashlib, json, re, statistics, sys
from pathlib import Path

def summary(values):
    v=sorted(values)
    if not v:return {'n':0}
    return dict(n=len(v),min=v[0],avg=round(statistics.mean(v),3),max=v[-1],p99=v[(99*len(v)-1)//100])

def signals(vcd):
    names={}
    ch=collections.defaultdict(list)
    with vcd.open() as f:
        for row in f:
            if row.startswith('$var'):
                fields=row.split()
                names[fields[3]]=fields[4]
            elif row[0]=='#':t=int(row[1:])
            elif row[0] in '01' and t:
                changes=ch[names[row[1]]]
                level=int(row[0])
                if not changes or changes[-1][1]!=level:
                    changes.append((t,level))
    return ch

def edges(ch,name):
    return [t for t,value in ch[name] if value]

def pulses(ch,name):
    events=ch[name]
    return [(a,b) for (a,x),(b,y) in zip(events,events[1:]) if x and not y]

def measure(d,mode):
    raw=(d/'uart.raw').read_text()
    fields=lambda line:dict((k,int(v)) for k,v in re.findall(r'(\w+)=(\d+)\b',line))
    stats={k:fields(line) for k,line in re.findall('^STAT name=(\\w+) (.*)',raw,re.M)}
    total=fields(re.search('^TOTAL .*',raw,re.M).group())
    check=fields(re.findall('^STATUS .*',raw,re.M)[-1])
    ch=signals(d/'wokwi.vcd')
    widths={k:summary([(b-a)/1000 for a,b in pulses(ch,k)]) for k in ('ADC','IMU','TRIG','ECHO','MAP')}
    first={k:v[0][0]/1000 for k,v in ch.items() if v}
    trigger=edges(ch,'TRIG')
    adc=edges(ch,'ADC')
    spacing=summary([(b-a)/1000 for a,b in zip(trigger,trigger[1:])])
    intervals=summary([(b-a)/1000 for a,b in zip(adc,adc[1:])])
    scan=[fields(s) for s in re.findall('^SCAN .*',raw,re.M)]
    r=[fields(s) for s in re.findall('^R .*',raw,re.M)]
    info=dict(mode=mode,git=raw.splitlines()[0],total=total,stats=stats,uart=check,
              active_pct=round(total['active_us']/total['elapsed_ms']/10,3),
              widths_us=widths,first_us=first,trigger_spacing_us=spacing,adc_spacing_us=intervals,
              scans=len(scan),accepted=sum(s['accepted'] for s in r),
              mm=summary([s['mm'] for s in r if s['accepted']]),
              reload=re.findall('^RELOAD .*',raw,re.M),ready_edges_ms=[(a/1e6,v) for a,v in ch['LD4']][:12])
    if mode=='S3':
        lf=[t for t,v in ch['LF']]
        reps=edges(ch,'REPLY')
        maps=pulses(ch,'MAP')
        assert len(lf)==3*len(scan)+1 and len(scan)==len(reps)==len(maps)
        cases=[]
        for i,((a,b),resp,s) in enumerate(zip(maps,reps,scan)):
            event=lf[3*i+1]
            assert lf[i*3]<event<resp
            cases.append(dict(begin=a,end=b,request=event,response=resp,inside=a<event<b,
                              vcd_us=(resp-event)/1000,mcu_us=s['us']))
        inside=[c for c in cases if c['inside']]
        info.update(cases=cases,inside=summary([c['vcd_us'] for c in inside]),
                    delta=summary([c['vcd_us']-c['mcu_us'] for c in cases]))
    info['files']={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in d.iterdir()
                   if p.suffix in ('.vcd','.raw','.elf','.hex','.jsonl')}
    return info

def modules(path):
    modules=collections.defaultdict(lambda: [0,0])
    for line in path.read_text().splitlines():
        m=re.fullmatch(r'\s+(?:\.[^ ]+\s+)?(0x\w+)\s+(0x\w+) (\S+)',line)
        if not m:continue
        addr,n=(int(x,16) for x in m.groups()[:2])
        if 0x8000000<=addr<0x8008000:region=0
        elif 0x20000000<=addr<0x20003000:region=1
        else:continue
        name=m[3].split('/')[-1]
        if 'stm32c0xx_hal' in name: name='HAL'
        elif not m[3].startswith('build/'):name='runtime'
        modules[name][region]+=n
    return modules

if __name__=='__main__':
    if sys.argv[1].endswith('.map'): data=modules(Path(sys.argv[1]))
    else:data=measure(Path(sys.argv[1]),sys.argv[2])
    print(json.dumps(data,indent=2))
