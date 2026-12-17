"""Run real modules in a disposable directory with isolated inputs and archives."""
import itertools
import os
from pathlib import Path
import re
import subprocess
import tempfile

root = Path.cwd()
environment = {k:v for k,v in os.environ.items() if not k.startswith('B7_')}


def run(**options):
    env = dict(environment, **{'B7_'+k.upper(): str(v) for k,v in options.items()})
    return subprocess.run(['timeout','20','sh',root/'run.sh','a','b'], cwd=work,
                          env=env, text=True, capture_output=True, timeout=25)


def pipeline(a, b, collector, parser, cache, quantum=1, capacity=3, small=False):
    for name, messages in [('a',a),('b',b)]:
        (work/name).write_text(''.join(m+'\n' for m in messages))
    result = run(collector=collector, parser=parser, cache=cache, quantum=quantum, capacity=capacity)
    assert result.returncode == 0, (result.stdout, result.stderr)
    out = result.stdout
    assert f'Policies collector={collector} quantum={quantum} parser={parser} cache={cache} capacity={capacity}' in out
    path = work / re.search(r'^Archive: (.*)$',out,re.M)[1]
    archive = [line.split('|') for line in path.read_text().splitlines()]
    rank = ['CRITICAL','ERROR','WARN','INFO','UNKNOWN']
    arrivals = []
    turn = quantum if collector == 'rr' else max(len(a),len(b),1)
    for offset in range(0,max(len(a),len(b)),turn):
        for source, data in [('A',a),('B',b)]:
            for message in data[offset:offset+turn]:
                word = message.split()[0]
                arrivals.append((f'{source}-{len(arrivals)+1}',word if word in rank else 'UNKNOWN',message))
    actual = [(i,s,m) for i,t,s,m in archive]
    assert all(t.isdigit() for i,t,s,m in archive)
    assert sorted(actual) == sorted(arrivals)
    if small:
        expected = arrivals
        if parser == 'sjf':
            expected = sorted(arrivals, key=lambda row: len(row[2].encode()))
        if parser == 'priority':
            expected = sorted(arrivals, key=lambda row: rank.index(row[1]))
        assert actual == expected, (actual,expected)
    n = len(arrivals)
    assert f'Collector sent={n} filtered=0 pending=0' in out
    assert f'Storage cache size={min(n,capacity)} capacity={capacity}' in out
    critical = sum(s=='CRITICAL' for _,s,_ in arrivals)
    stats = re.search(r'Cache lookups=(\d+) hits=(\d+) misses=(\d+) evictions=(\d+)',out)
    lookups,hits,misses,evictions = map(int,stats.groups())
    assert lookups == hits + misses == critical and evictions == max(n-capacity,0)
    assert result.stderr.count('ALERT CRITICAL id=') == critical
    assert out.count('joined=2 capacity=32') == 3 and out.count('stack=1048576') == 6
    assert not any(f.is_fifo() for f in (work/'logs').rglob('*'))
    for pid in re.findall(r'(?:parent|child) PID (\d+)',out):
        assert not Path('/proc',pid).exists()


with tempfile.TemporaryDirectory(dir='build') as tmp:
    work = Path(tmp).resolve()
    (work/'logs').mkdir()
    (work/'build').symlink_to(root/'build')
    a = ['INFO long service here','WARN z','unclassified message','ERROR abc']
    b = ['ERROR a','CRITICAL important','INFO b']
    for policies in itertools.product(['fcfs','rr'], ['fifo','sjf','priority'], ['fifo','lru']):
        pipeline(a,b,*policies,small=True)
    pipeline(a,b,'rr','fifo','lru',quantum=3,capacity=1,small=True)
    pipeline([],[],'rr','priority','fifo',small=True)
    print('PASS 12 live policy combinations, unequal sources, RR quantum 1 and 3, stable IDs, empty input')
    for field,value in [('quantum','0'),('quantum','-1'),('quantum','2ms'),('capacity',0),
                        ('capacity','bad'),('cache','bogus'),('collector','bogus'),('parser','bogus')]:
        assert run(**{field:value}).returncode == 1
    print('PASS invalid live policies, capacities and quanta rejected')
    a = [f'INFO sourceA {i}' for i in range(6000)]
    b = [f'WARN sourceB {i}' for i in range(6000)]
    a[199] = 'CRITICAL disk full'
    for parser,cache in [('sjf','fifo'),('priority','lru')]:
        pipeline(a,b,'rr',parser,cache,quantum=3,capacity=64)
        print(f'PASS RR + {parser} + {cache}: 12000 exact records, 11936 evictions, one CRITICAL alert')
