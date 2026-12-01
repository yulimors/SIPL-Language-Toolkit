"""Measure line coverage of our C++ core only, excluding Boost/STL and tests."""
import gzip
import json
from pathlib import Path
import subprocess
import sys
import tempfile

build = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
covered = total = 0
with tempfile.TemporaryDirectory() as tmp:
    for name in ('parser', 'runtime', 'json', 'visualization'):
        gcno = build / 'CMakeFiles/sipl_core.dir/src' / (name + '.cpp.gcno')
        subprocess.run(['gcov', '--json-format', '-o', str(gcno), str(root / 'src' / (name+'.cpp'))],
                       cwd=tmp, check=True, stdout=subprocess.DEVNULL)
        report = Path(tmp) / (name+'.gcov.json.gz')
        if not report.exists():
            report = Path(tmp) / (name+'.cpp.gcov.json.gz')
        with gzip.open(report, 'rt') as f:
            records = json.load(f)['files']
        record = next(r for r in records if Path(r['file']).resolve() == root / 'src' / (name+'.cpp'))
        lines = record['lines']
        n = sum(x['count'] > 0 for x in lines)
        print(f'{name}.cpp: {n}/{len(lines)} lines = {100*n/len(lines):.2f}%')
        covered += n
        total += len(lines)
print(f'Core: {covered}/{total} executable lines = {100*covered/total:.2f}%')
if covered / total < .8:
    raise SystemExit('Coverage below 80%')
