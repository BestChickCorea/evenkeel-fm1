#!/usr/bin/env python3
"""ab_levels: the test bench's listening level for each voice's A/B (bench only; nothing on the FM-1 changes).

  ab_levels.py REPORT.json      adds "abGain" (dB) to each voice in the report, and prints "NNN GAIN" lines

A quiet voice is raised towards the bank's median level, as far as its peak allows (to -1 dBFS), so it is as easy to
judge as the rest; both sides of the A/B (Evenkeel's take and the FM1) are raised by the same amount, so the
comparison is unchanged. Loud voices are left as they are.
"""
import json
import statistics
import sys

path = sys.argv[1]
r = json.load(open(path))
takes = [v['takeDb'] for v in r if 'takeDb' in v]
median = statistics.median(takes) if takes else 0
for v in r:
    if 'takeDb' in v:
        v['abGain'] = round(max(0.0, min(median - v['takeDb'], -1.0 - v.get('takePeakDb', 0.0))), 1)
    else:
        v['abGain'] = 0.0
    print(f"{v['n']:03d} {v['abGain']}")
json.dump(r, open(path, 'w'), separators=(',', ':'))
