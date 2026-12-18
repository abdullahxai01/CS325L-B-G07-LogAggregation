"""Render the experiment CSVs as standalone SVG using only Python's standard library."""
import csv
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DEST = ROOT / 'graphs'
DEST.mkdir(exist_ok=True)


def graph(module, labels, columns, note):
    with (ROOT / f'{module}_results.csv').open() as source:
        rows = list(csv.DictReader(source))
    cache = module == 'storage'
    key = 'lookups' if cache else 'jobs'
    if module == 'pause':
        key = 'workers'
    xs = [int(r[key]) for r in rows]
    series = [[float(r[c]) for r in rows] for c in columns]
    y_label = 'Cache hit rate (%)' if cache else 'Average waiting time (simulated ms)'
    x_label = 'Lookups (log scale)' if cache else 'Number of jobs'
    title = module.title() + (' cache hit rate' if cache else ' scheduling')
    low = 50 if cache else 0
    high = 100 if cache else math.ceil(max(map(max, series)) / 100) * 100

    if module == 'pause':
        title = 'Confirmed pause latency'
        x_label = 'Number of workers'
        y_label = 'Mean time until all workers stop (ms)'
        high = max(map(max, series)) * 1.15

    def x(v):
        if module == 'pause':
            return 108 + 720 * (v - 1) / 31
        if cache:
            return 108 + 720 * math.log(v / xs[0]) / math.log(xs[-1] / xs[0])
        return 108 + 720 * v / xs[-1]

    def y(v):
        return 464 - 310 * (v - low) / (high - low)

    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="960" height="560" viewBox="0 0 960 560">',
           f'<title>{title} — {labels[0]} vs {labels[1]}</title>',
           '<rect width="960" height="560" fill="white"/>',
           '<g font-family="DejaVu Sans, sans-serif" font-size="15" fill="#233651">',
           f'<text x="40" y="46" font-size="28" font-weight="bold">{title}</text>',
           f'<text x="40" y="77" fill="#50647b">{note}</text>',
           f'<text transform="translate(32 309) rotate(-90)" text-anchor="middle">{y_label}</text>',
           f'<text x="468" y="535" text-anchor="middle">{x_label}</text>']
    for i in range(6):
        value = low + i * (high - low) / 5
        tick = f'{value:.3f}' if module == 'pause' else f'{value:g}'
        pos = y(value)
        svg.append(f'<path d="M108 {pos}H828" stroke="#dae3ec"/>')
        svg.append(f'<text x="94" y="{pos+5}" text-anchor="end">{tick}</text>')
    for v in xs:
        svg.append(f'<text x="{x(v):.2f}" y="493" text-anchor="middle">{v:,}</text>')
    for i, color in enumerate(('#065fa3', '#bd480c')):
        points = [(x(a), y(b)) for a, b in zip(xs, series[i])]
        coords = ' '.join(f'{a:.2f},{b:.2f}' for a, b in points)
        legend = 108 + 235 * i
        dash = 'stroke-dasharray="9 5"' if i else ''
        svg.append(f'<path d="M{legend} 114h42" stroke="{color}" stroke-width="3" {dash}/>')
        svg.append(f'<text x="{legend+53}" y="119">{labels[i]}</text>')
        svg.append(f'<polyline points="{coords}" stroke="{color}" fill="none" stroke-width="3" {dash}/>')
        for a, b in points + [(legend + 21, 114)]:
            if i:
                svg.append(f'<rect x="{a-4:.2f}" y="{b-4:.2f}" width="8" height="8" fill="{color}"/>')
            else:
                svg.append(f'<circle cx="{a:.2f}" cy="{b:.2f}" r="6" stroke="{color}" stroke-width="3" fill="white"/>')
        end = series[i][-1]
        unit = '%' if cache else ' ms'
        if module == 'pause':
            end_label = f'{end:.4f}'
            offset = -8 if (i == 0) == (series[0][-1] >= series[1][-1]) else 16
        else:
            end_label, offset = f'{end:g}', 5
        svg.append(f'<text x="844" y="{y(end)+offset:.2f}" fill="{color}" font-weight="bold">{end_label}{unit}</text>')
    svg.append('</g></svg>')
    (DEST / f'{module}.svg').write_text('\n'.join(svg) + '\n')


graph('collector', ['FCFS', 'Round Robin'], ['fcfs_avg_wait_ms', 'rr_avg_wait_ms'],
      'Same arrivals and service times for both policies. Round Robin quantum = 2 simulated ms.')
graph('parser', ['SJF', 'Non-preemptive Priority'], ['sjf_avg_wait_ms', 'priority_avg_wait_ms'],
      'Same ready jobs and service times. Both policies run each selected job to completion.')
graph('storage', ['FIFO', 'LRU'], ['fifo_hit_rate', 'lru_hit_rate'],
      'Same reference sequence, 64 entries, empty start. The vertical axis starts at 50%.')

if (ROOT / 'pause_results.csv').exists():
    graph('pause', ['Individual kill', 'Group killpg'],
          ['individual_confirmed_ms', 'group_confirmed_ms'],
          'Measured with a monotonic clock. 20 trials per method and worker count. Both use SIGSTOP.')
