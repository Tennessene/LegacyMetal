#!/usr/bin/env python3
"""Summarize a timing log. usage: report.py calls.txt phases.txt"""
import sys

calls = [(n, int(s), float(d), r) for n, s, d, r in map(str.split, open(sys.argv[1]))]
marks = [(n, int(t)) for n, t in map(str.split, open(sys.argv[2]))]
pick = lambda v, q: v[min(len(v)-1, int(len(v)*q))]
for (phase, begin), (_, end) in zip(marks, marks[1:]):
    inside = [c for c in calls if begin <= c[1] < end]
    seconds = (end-begin)/1e6
    for name in sorted({c[0] for c in inside}):
        times = sorted(c[2] for c in inside if c[0] == name)
        bad = sum(c[0] == name and c[3] != "00000000" for c in inside)
        print(f"{phase:8}{name:21}{len(times)/seconds:7.1f}/s  median {pick(times,.5)/1000:7.3f} ms  "
              f"p99 {pick(times,.99)/1000:7.3f}  max {times[-1]/1000:7.3f}  busy {sum(times)/seconds/1e4:5.1f}%"
              + (f"  failed {bad}" if bad else ""))
    ends = sorted(c[1]+c[2] for c in inside if c[0] == "Unlock")
    gaps = sorted(y-x for x, y in zip(ends, ends[1:]))
    if gaps:
        print(f"{phase:8}time between updates   median {pick(gaps,.5)/1000:7.3f} ms  p99 {pick(gaps,.99)/1000:7.3f}  max {gaps[-1]/1000:7.3f}")
