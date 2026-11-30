"""Run from any directory. Supply the unpacked Part A directory (src/, traces/)."""
import csv
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PART = Path(sys.argv[1]).resolve()
OUT = ROOT / 'data'
OUT.mkdir(exist_ok=True)
BUDGET = 512 * 1024
UNIT = 5 * 2**20   # converts all hit-time coefficients to integers

def lower_score(block, size, ways, distinct, n):
    hit = UNIT//4 + (5*UNIT//2**20)*size + (UNIT//640)*block + (UNIT//40)*ways
    return n*hit + (UNIT//32)*(640+block)*distinct

def grid():
    return {(b,c,a,r,w) for b in (16,32,64,128,256) for c in (2**i for i in range(10,20))
            for a in (1,2,4,8,16,32) if c >= b*a for r in range(2) for w in range(2)}

def designs(addresses):
    jobs = grid()
    n = len(addresses)
    certified = set()
    total = 0
    for i in range(20):
        block = 2**i
        distinct = len({address//block for address in addresses})
        for j in range(20-i):
            group_bytes = block * 2**j
            max_ways = BUDGET//group_bytes
            total += 4*max_ways
            for ways in range(1, max_ways+1):
                size = group_bytes*ways
                if lower_score(block,size,ways,distinct,n) > UNIT*n: break
                certified.update((block,size,ways,r,w) for r in range(2) for w in range(2))
    return sorted(jobs|certified),jobs,certified,total

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/'batch'
    subprocess.run(['g++','-O3','-std=c++11','-fopenmp','-I',str(PART/'src'), str(ROOT/'analysis/batch.cc'),
                    str(PART/'src/cache.cc'),'-o',str(exe)],check=True)
    with (OUT/'experiments.csv').open('w',newline='') as out, (OUT/'search_counts.csv').open('w',newline='') as counts:
        writer=csv.writer(out); stat=csv.writer(counts)
        writer.writerow('trace grid candidate block size ways repl write reads read_misses writes write_misses writebacks traffic aat_ns'.split())
        stat.writerow(['trace','legal','grid','candidate','union'])
        for name in ('gcc','perl','go'):
            trace=PART/'traces'/f'{name}_trace.txt'
            addresses=[int(line.split()[1],16) for line in trace.read_text().splitlines() if line.strip()]
            jobs,regular,candidates,total=designs(addresses)
            result=subprocess.run([str(exe),str(trace)],input=''.join(' '.join(map(str,p))+'\n' for p in jobs),
                text=True,capture_output=True,check=True,env={**os.environ,'OMP_NUM_THREADS':os.environ.get('OMP_NUM_THREADS','8')})
            rows=list(csv.reader(io.StringIO(result.stdout))); assert len(rows)==len(jobs)
            assert min(float(row[-1]) for row in rows) < 1
            for p,row in zip(jobs,rows):
                assert p==tuple(map(int,row[:5])); writer.writerow([name,int(p in regular),int(p in candidates),*row])
            stat.writerow([name,total,len(regular),len(candidates),len(jobs)]); out.flush();counts.flush()
            print(name,total,len(regular),len(candidates),len(jobs),flush=True)
