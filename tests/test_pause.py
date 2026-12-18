"""Linux integration checks using actual processes, queues, files and signals."""
import csv
import math
import os
from pathlib import Path
import re
import signal
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

root = Path.cwd()
binary = root / 'build'
count = 60000


def eventually(condition, seconds=5):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if condition():
            return
        time.sleep(.01)
    raise AssertionError(output()[-1200:])


def output():
    return (run/'out').read_text()


def status(pid):
    return Path(f'/proc/{pid}/stat').read_text().split(') ')[1][0]


def command(text):
    proc.stdin.write(text.encode())
    proc.stdin.flush()


def pause():
    before = output().count('paused ')
    command('P')
    eventually(lambda: output().count('paused ') > before)
    line = re.findall(r'^paused .*',output(),re.M)[-1]
    assert all(status(pid)=='T' for pid in members)
    assert status(proc.pid)!='T'
    print(line,flush=True)
    return list(map(int,line.split()[3:]))


def resume():
    before = output().count('resumed ')
    command('C')
    eventually(lambda: output().count('resumed ') > before)
    eventually(lambda: all(status(pid)!='T' for pid in members))


def stable(seconds):
    # The input offset and write counters show that intake and archiving halted.
    def inspect():
        return (archive.stat().st_size,Path(f'/proc/{workers[0]}/io').read_text(),
                Path(f'/proc/{parents[2]}/io').read_text())
    snapshot = inspect()
    time.sleep(seconds)
    assert snapshot==inspect() and all(status(pid)=='T' for pid in members)
    assert all((run/name).is_fifo() for name in channels)


def verify_results():
    rows = list(csv.DictReader(open('experiments/pause_results.csv')))
    assert [int(r['workers']) for r in rows]==[1,2,4,8,16,32]
    svg=ET.parse('experiments/graphs/pause.svg')
    lines=svg.findall('.//{*}polyline')
    assert len(lines)==2
    ymax=1.15*max(float(r[k+'_confirmed_ms']) for r in rows for k in ('individual','group'))
    for line,key in zip(lines,('individual','group')):
        points=line.attrib['points'].split()
        assert len(points)==6
        for point,r in zip(points,rows):
            ms=float(r[key+'_confirmed_ms'])
            assert int(r['trials'])>=20 and math.isfinite(ms) and ms>=float(r[key+'_dispatch_ms'])>0
            x,y=map(float,point.split(','))
            assert abs(x-(108+720*(int(r['workers'])-1)/31))<.006
            assert abs(y-(464-310*ms/ymax))<.006
    print('PASS measured CSV and 12 SVG points')


channels=('raw_logs','parsed_logs','pipeline_status')
verify_results()
with tempfile.TemporaryDirectory(dir=binary) as temp:
    work=Path(temp)
    (work/'large').write_text(''.join(f'INFO item {i}\n' for i in range(count)))
    (work/'empty').touch()
    for scenario in ('complete','empty','interrupt','pausing','resuming','failure'):
        run=work/('run-'+scenario)
        run.mkdir(mode=0o700)
        archive=run/'archive.log'
        source=work/'large'
        hold=None
        if scenario=='empty':
            source=work/'input'
            os.mkfifo(source)
            hold=os.open(source,os.O_RDWR)
        env=dict(os.environ,B7_CONTROL='1',B7_SOURCE_A=str(source),B7_SOURCE_B=str(work/'empty'),
                 B7_FILTER=str(root/'config/severity.conf'),B7_ARCHIVE=str(archive))
        with (run/'out').open('w') as log:
            proc=subprocess.Popen([binary/'launcher',binary],cwd=run,env=env,stdin=subprocess.PIPE,
                                  stdout=log,stderr=log)
        try:
            eventually(lambda: output().count(' parent PID ')==3 and archive.exists())
            pgid=int(re.search(r'^group (\d+)',output(),re.M)[1])
            pairs=[re.search(name+r' parent PID (\d+), child PID (\d+)',output())
                   for name in ('Collector','Parser','Storage')]
            parents=[int(pair[1]) for pair in pairs]
            workers=[int(pair[2]) for pair in pairs]
            members=parents+workers
            assert pgid==parents[0] and pgid not in (os.getpgrp(),os.getpgid(proc.pid))
            assert all(os.getpgid(pid)==pgid for pid in members)
            print(scenario,'launcher',proc.pid,'group',pgid,'parents',parents,'workers',workers,flush=True)
            if scenario!='empty':
                eventually(lambda: archive.stat().st_size>0)
            if scenario=='complete':
                # Create backpressure by holding Storage before the group stop.
                os.kill(parents[2],signal.SIGSTOP)
                time.sleep(.3)
                assert 32 in pause()
                stable(6)
                resume()
                pause()
                stable(.12)
                resume()
            elif scenario=='empty':
                assert pause()==[0,0,0]
                stable(13)
                resume()
                os.write(hold,b'INFO item 0\n')
                os.close(hold)
                hold=None
            elif scenario=='pausing':
                command('P')
                time.sleep(.001)
                proc.send_signal(signal.SIGINT)
            else:
                pause()
                if scenario=='failure':
                    os.kill(workers[1],signal.SIGKILL)
                else:
                    if scenario=='resuming':
                        command('C')
                    proc.send_signal(signal.SIGINT)
            rc=proc.wait(timeout=40 if scenario=='complete' else 10)
            assert rc==(1 if scenario=='failure' else 0),output()[-1300:]
            assert not any(Path(f'/proc/{pid}').exists() for pid in members)
            assert not any((run/name).exists() for name in channels)
            if not rc:
                rows=archive.read_text().splitlines()
                assert f'Collector sent={len(rows)} filtered=0 pending=0' in output()
                assert output().count('joined=2')==3
                for i,line in enumerate(rows):
                    key,stamp,level,msg=line.split('|')
                    assert (key,level,msg)==(f'A-{i+1}','INFO',f'INFO item {i}')
                if scenario=='complete': assert len(rows)==count
                elif scenario=='empty': assert len(rows)==1
                else: assert 0<len(rows)<count
                print('PASS',scenario,len(rows),'ordered unique archived, zero pending, reaped and cleaned')
            else:
                print('PASS failed worker detected, reaped and cleaned')
        finally:
            if hold is not None: os.close(hold)
            if proc.poll() is None:
                proc.send_signal(signal.SIGINT)
                proc.wait(timeout=12)
