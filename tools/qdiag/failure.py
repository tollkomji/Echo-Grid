"""Separate S2 fault trial, invalid MPU address while the UART remains active."""
import datetime,json,sys,time
from pathlib import Path
from serial_link import connect
d=Path(sys.argv[1])
with connect() as s, (d/'input.jsonl').open('x') as log,(d/'uart.raw').open('xb') as out:
    s.settimeout(20)
    def send(text):
        print(json.dumps([datetime.datetime.now().astimezone().isoformat(),text]),file=log,flush=True)
        s.sendall(text.encode())
    with s.makefile('rb') as f:
        for row in f:
            out.write(row)
            if row.startswith(b'BEAT'):
                n=int(row.split()[1][2:])
                if n==3:send('OFF\n')
                if n==5:send('ON\n')
                if n in (3,5):time.sleep(.28)
                if n in (3,4,5):send('STATUS\nMAP\n')
                if n<8:send('SCAN\n')
                else:send('QSTAT\n')
            if row.startswith(b'END '):break
data=(d/'uart.raw').read_bytes()
assert data.count(b'BOOT ')==1 and b'END ' in data
assert data.count(b'FAULT ')==2 and b'imu=1' in data and b'go=1' in data.split(b'off=0')[-1]
