#!/usr/bin/env python3
"""Independent black-box runner. No imports from any SIPL implementation."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import subprocess
import sys


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cases', type=Path, default=Path(__file__).with_name('cases.json'))
    p.add_argument('adapter', nargs=argparse.REMAINDER, help='-- executable arguments...')
    args = p.parse_args()
    cmd = args.adapter[1:] if args.adapter[:1] == ['--'] else args.adapter
    if not cmd:
        p.error('Supply an adapter command after --')
    suite = json.loads(args.cases.read_text(encoding='utf-8'))
    failures = 0
    for case in suite['cases']:
        try:
            proc = subprocess.run(cmd, input=json.dumps(case['input'], ensure_ascii=False),
                                  text=True, encoding='utf-8', capture_output=True, timeout=15)
            if proc.returncode:
                raise ValueError(f'adapter exit {proc.returncode}: {proc.stderr}')
            actual = json.loads(proc.stdout)
            if actual != case['expected']:
                raise ValueError(f'expected {case["expected"]!r}, got {actual!r}')
            print(f'PASS {case["id"]}')
        except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
            failures += 1
            print(f'FAIL {case["id"]}: {exc}')
    print(f'{len(suite["cases"])-failures}/{len(suite["cases"])} passed')
    return int(failures != 0)

if __name__ == '__main__':
    sys.exit(main())
