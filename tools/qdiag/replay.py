"""Replay S3 payloads in the resource-only experiment using simulator UART."""
import datetime, json, socket, sys, time
from pathlib import Path
def run(d,s):
    payloads=[json.loads(row)[1] for row in Path('docs/metrics/lab4/S3/input.jsonl').read_text().splitlines()][:46]
    s.settimeout(.025)
    start=time.monotonic()
    index=0
    with (d/'input.jsonl').open('x') as log,(d/'uart.raw').open('xb') as uart:
        data=b''
        while time.monotonic()-start<180:
            try:
                block=s.recv(4096)
                if not block:break
                uart.write(block);uart.flush();data+=block
            except socket.timeout:pass
            if b'BOOT' in data and index<46 and time.monotonic()-start>.45+index*1.05:
                line=payloads[index];index+=1
                s.sendall(line.encode())
                print(json.dumps([datetime.datetime.now().astimezone().isoformat(),line]),file=log,flush=True)
            if b'END ignored=' in data:break
    assert index==46 and b'writes=46 ' in data and b'END ignored=' in data,data[-250:]
if __name__=='__main__':
    with socket.create_connection(('127.0.0.1',49731),timeout=5) as sock:run(Path(sys.argv[1]),sock)
