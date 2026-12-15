"""Recreate the comparison from raw UART reports and native trace statistics."""
from pathlib import Path
import json,re
def load(root,scenario):
    d=Path(root)/scenario
    # Archived runs can have a prefix, e.g. guard-S2/S2.result.json.
    results=list(d.glob('*.result.json'))
    if len(results)>1:
        raise ValueError(f'Ambiguous verdict in {d}')
    verdict=json.loads(results[0].read_text()) if results else {}
    failed=verdict.get('valid') is False
    path=d/('observed.json' if failed else 'metrics.json')
    v=json.loads(path.read_text())
    if failed:
        v['failed']=[k for k,passed in verdict['checks'].items() if not passed]
    raw=(d/'uart.raw').read_text()
    def get(pattern):
        return [dict((k,int(z)) for k,z in re.findall(r'(\w+)=(\d+)\b',s))
                for s in re.findall(pattern,raw,re.M)]
    os=get('^OS .*')
    if os:
        v['os']=os[0]
        v['tasks']={r[0]:r[1] for r in zip(re.findall(r'^TASKS name=(\w+)',raw,re.M),get('^TASKS .*'))}
        v['idle_pct']=round(100*v['tasks']['IDLE']['us']/v['os']['runtime'],3)
        v['overhead_pct']=round(100*(v['os']['tick_us']+v['os']['dispatch_us'])/v['os']['runtime'],3)
        v['resource']=get('^RESOURCE .*')
    v.pop('cases',None)
    return v
if __name__=='__main__':
    import sys
    for m in sys.argv[1:] or ['S1','S2','S3','noecho','boundary','sweep']:
        for lab in [3,4,5]:
            root=Path('docs/metrics')/f'lab{lab}'
            if not any((root/m/name).exists() for name in ('metrics.json','observed.json')):continue
            v=load(root,m)
            label=['FAILED ('+', '.join(v['failed'])+')'] if 'failed' in v else []
            print(m,lab,*label, 'n,latency,jitter,missed,active,drop,saved,stack,idle,OS',
                  v['stats']['period']['n'],v['stats']['latency']['max_us'],
                  v['stats']['jitter']['max_us'],v['total']['missed'],
                  v['active_pct'],v['uart']['drop'],v['total']['saved'],v['total']['msp'],
                  v.get('idle_pct'),v.get('overhead_pct'))
