"""Inspect an S3 prefix without promoting it to a complete run.

Align a SCAN only when the LF triplet is unambiguous, the corresponding
response starts before the next MAP request and UART contains its timing.
A MAP may still be active when the window ends.
"""
from pathlib import Path
import json, re, sys
from analyze import edges, pulses, signals, summary


def window(folder):
    ch = signals(folder / "wokwi.vcd")
    lf = [t for t, _ in ch["LF"]]
    reply = edges(ch, "REPLY")
    adc = edges(ch, "ADC")
    spans = pulses(ch, "MAP")
    text = (folder / "uart.raw").read_text(errors="replace")
    lines = [int(t) for t in re.findall(r"^SCAN t=\d+ us=(\d+) go=", text, re.M)]
    cases = []
    for i, us in enumerate(lines):
        start = 3 * i
        if start + 2 >= len(lf) or i >= len(reply):
            break
        a, b, c = lf[start:start + 3]
        if not (a < b < c and c - a < 50000000 and b < reply[i]):
            break
        if start + 3 < len(lf) and reply[i] >= lf[start + 3]:
            break
        dt = (reply[i] - b) / 1000
        cases.append(dict(request=b, response=reply[i], vcd_us=dt, mcu_us=us,
                          inside=any(x < b < y for x, y in spans)))
    return dict(scope="paired prefix only", lf=len(lf), scans=len(lines),
                complete_maps=len(spans), reply_edges=len(reply),
                adc_period_us=summary([(y-x)/1000 for x,y in zip(adc,adc[1:])]),
                latency_us=summary([v["vcd_us"] for v in cases]),
                during_map_us=summary([v["vcd_us"] for v in cases if v["inside"]]),
                cases=cases)


if __name__ == "__main__":
    print(json.dumps(window(Path(sys.argv[1])), indent=2))
