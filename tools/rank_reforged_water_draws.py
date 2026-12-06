#!/usr/bin/env python3
"""Rank possible water shader pairs from two DSRM Native Render Profiler traces.
This is a differential heuristic, never an automatic shader allowlist."""
import argparse, collections, re
PAIR=re.compile(r"\bdraw vs=([0-9a-f]+) fs=([0-9a-f]+)\b",re.I)
def parse(path):
    rows=collections.defaultdict(list)
    with open(path,encoding="utf-8",errors="replace") as f:
        for line in f:
            m=PAIR.search(line)
            if m:
                rows[tuple(x.lower() for x in m.groups())].append(line.strip())
    return rows
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("wet");ap.add_argument("dry");ap.add_argument("--limit",type=int,default=30)
    a=ap.parse_args(); wet,dry=parse(a.wet),parse(a.dry)
    if not wet or not dry: ap.error("Both captures need actual draw events.")
    print("Wet/dry candidate pairs (not verified; inspect render targets and sampled resources):")
    scores=[]
    for pair,rows in wet.items():
        old=len(dry.get(pair,[]))
        # New pairs rank first. Count differential is weak evidence.
        scores.append((old==0,len(rows)-old,len(rows),pair,old))
    for new,delta,num,pair,old in sorted(scores,reverse=True)[:max(0,a.limit)]:
        print(f"vs={pair[0]} fs={pair[1]} wet={num} dry={old} delta={delta:+d} new={new}")
        print("  "+wet[pair][0][:1200])
if __name__=="__main__": main()
