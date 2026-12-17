"""Independent checks using a tick-by-tick scheduler and Python reference lists."""
import csv
import math
import subprocess
import tempfile
from pathlib import Path
import xml.etree.ElementTree as ET

root = Path.cwd()
exp = root / 'experiments'


def numbers(seed):
    while True:
        seed = (1664525 * seed + 1013904223) % 2**32
        yield seed >> 8


def workload(n):
    rng = numbers(701)
    arrival = 0
    jobs = []
    for i in range(n):
        if i:
            arrival += next(rng) % 4
        jobs.append((arrival, 1 + next(rng) % 10, 1 + next(rng) % 5))
    return jobs


def wait(jobs, policy):
    left = [job[1] for job in jobs]
    ready = []
    current = None
    tick = total = index = 0
    while any(left):
        while index < len(jobs) and jobs[index][0] == tick:
            ready.append(index)
            index += 1
        if current is not None and policy == 'rr' and used == 2:
            ready.append(current)
            current = None
        if current is None and ready:
            if policy in ['sjf', 'priority']:
                field = 1 if policy == 'sjf' else 2
                current = min(ready, key=lambda i: jobs[i][field])
                ready.remove(current)
            else:
                current = ready.pop(0)
            used = 0
        total += len(ready)
        if current is not None:
            left[current] -= 1
            used += 1
            if not left[current]:
                current = None
        tick += 1
    return total / len(jobs)


def hits(keys, lru):
    cache = []
    count = 0
    for key in keys:
        if key in cache:
            count += 1
            if not lru:
                continue
            cache.remove(key)
        elif len(cache) == 64:
            cache.pop(0)
        cache.append(key)
    return count


def rows(name, header, sizes):
    with (exp / (name + '_results.csv')).open() as f:
        data = list(csv.reader(f))
    assert data[0] == header.split(',')
    records = [list(map(float, r)) for r in data[1:]]
    assert all(len(r) == len(data[0]) for r in records)
    assert [r[0] for r in records] == sizes
    svg = ET.parse(exp / 'graphs' / (name + '.svg'))
    curves = svg.findall('.//{*}polyline')
    assert len(curves) == 2 and all(len(c.attrib['points'].split()) == 5 for c in curves)
    columns = [4, 7] if name == 'storage' else [1, 2]
    lo = 50 if name == 'storage' else 0
    hi = 100 if lo else math.ceil(max(r[i] for i in columns for r in records)/100)*100
    for curve, col in zip(curves, columns):
        for point, row in zip(curve.attrib['points'].split(), records):
            x, y = map(float, point.split(','))
            expected = math.log10(row[0]/100)/2 if lo else row[0]/200
            assert abs(x - (108 + 720*expected)) <= 0.006
            assert abs(y - (464 - 310*(row[col]-lo)/(hi-lo))) <= 0.006
    return records


sizes = [10, 20, 50, 100, 200]
collector = rows('collector', 'jobs,fcfs_avg_wait_ms,rr_avg_wait_ms,quantum_ms', sizes)
parser = rows('parser', 'jobs,sjf_avg_wait_ms,priority_avg_wait_ms', sizes)
for n, c, p in zip(sizes, collector, parser):
    jobs = workload(n)
    assert c == [n, wait(jobs,'fcfs'), wait(jobs,'rr'), 2]
    assert p == [n, wait(jobs,'sjf'), wait(jobs,'priority')]

sizes = [100, 500, 1000, 5000, 10000]
storage = rows('storage', 'lookups,capacity,fifo_hits,fifo_misses,fifo_hit_rate,lru_hits,lru_misses,lru_hit_rate', sizes)
rng = numbers(702)
keys = [next(rng)%24 if next(rng)%5 else 24 + next(rng)%256 for _ in range(10000)]
for n, row in zip(sizes, storage):
    a, b = hits(keys[:n], False), hits(keys[:n], True)
    assert row == [n,64,a,n-a,100*a/n,b,n-b,100*b/n]
print('PASS all CSV rows independently recomputed on matched workloads and all SVG data points checked')

with tempfile.TemporaryDirectory(dir='build') as tmp:
    work = Path(tmp).resolve()
    (work/'experiments').mkdir()
    plot = work/'experiments/plot.py'
    plot.write_bytes((exp/'plot.py').read_bytes())
    subprocess.run([root/'build/experiments'], cwd=work, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['python3',plot], cwd=work, check=True)
    for name in ['collector','parser','storage']:
        for path in [f'{name}_results.csv', f'graphs/{name}.svg']:
            assert (exp/path).read_bytes() == (work/'experiments'/path).read_bytes()
print('PASS byte-identical regeneration of three CSVs and three graphs')
