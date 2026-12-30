#!/usr/bin/env python3
"""Read-only Linux memory probe for DeepTiz and its descendant processes."""
import argparse, csv, pathlib, sys, time
PROC=pathlib.Path('/proc')
def descendants(pid):
    children={}
    for entry in PROC.iterdir():
        if not entry.name.isdecimal(): continue
        try:
            for line in (entry/'status').read_text(encoding='ascii',errors='replace').splitlines():
                if line.startswith('PPid:'):
                    children.setdefault(int(line.split()[1]),[]).append(int(entry.name)); break
        except (OSError,ValueError,IndexError): pass
    seen={pid}; todo=[pid]
    while todo:
        for child in children.get(todo.pop(),[]):
            if child not in seen: seen.add(child); todo.append(child)
    return seen
def identity(pid):
    raw=(PROC/str(pid)/'stat').read_text(); return raw[raw.rfind(')')+1:].split()[19]
def sample(pid):
    ids=descendants(pid); n=pss=rss=private=0
    for p in ids:
        fields={}
        try:
            for line in (PROC/str(p)/'smaps_rollup').read_text().splitlines():
                key,_,rest=line.partition(':')
                if key in ('Pss','Rss','Private_Clean','Private_Dirty','Private_Hugetlb'): fields[key]=int(rest.split()[0])
        except (OSError,ValueError,IndexError): continue
        if not {'Pss','Rss','Private_Clean','Private_Dirty'}.issubset(fields): continue
        n+=1; pss+=fields['Pss']; rss+=fields['Rss']; private+=fields['Private_Clean']+fields['Private_Dirty']+fields.get('Private_Hugetlb',0)
    return len(ids),n,int(n!=len(ids)),round(pss/1024,2),round(rss/1024,2),round(private/1024,2)
def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--pid',type=int,required=True); p.add_argument('--duration',type=float,default=120); p.add_argument('--interval',type=float,default=1); p.add_argument('--label',default='run');a=p.parse_args()
    if a.pid<=0 or a.duration<=0 or a.interval<0.1: p.error('Positive PID/duration and interval >= 0.1 required')
    try: token=identity(a.pid)
    except (OSError,IndexError): p.error('PID is not accessible')
    w=csv.writer(sys.stdout);w.writerow(['label','elapsed_s','processes','sampled','partial','pss_mib','rss_sum_mib','private_mib']);start=time.monotonic()
    try:
        while time.monotonic()-start<=a.duration:
            try:
                if identity(a.pid)!=token: break
            except (OSError,IndexError): break
            w.writerow([a.label,round(time.monotonic()-start,2),*sample(a.pid)]);sys.stdout.flush();time.sleep(a.interval)
    except KeyboardInterrupt: pass
if __name__=='__main__': main()
