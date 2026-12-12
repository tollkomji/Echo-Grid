"""Count linked object bytes by section. Padding is reported by the linker separately."""
from pathlib import Path
import re,sys,collections
mem=collections.defaultdict(lambda:collections.Counter())
m=Path(sys.argv[1]).read_text().split('Linker script and memory map')[-1]
for line in m.splitlines():
    if line.startswith('.'):section=line.split()[0]
    hit=re.search(r'\s0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+build/(\w+)\.o$',line)
    if not hit:continue
    addr,n,obj=hit.groups()
    if not int(addr,16):continue
    if section in ('.text','.rodata','.data'):mem[obj]['flash']+=int(n,16)
    if section in ('.data','.bss'):mem[obj]['ram']+=int(n,16)
for group,pattern in [('QP','qf_|qep_'),('OS','^(tasks|queue|list|port|portasm)$'),('Application','^(grid|selection|instruments|bench|product|inputs|control|console|store|echo|schedule)$')]:
    selected=[v for name,v in mem.items() if re.match(pattern,name)]
    print(group,dict(sum(selected,collections.Counter())))
