"""Black-box adapter: uses the C++ executable through its public CLI."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path


def strip_spans(value):
    if isinstance(value, dict):
        return {k: strip_spans(v) for k, v in value.items() if k != 'span'}
    if isinstance(value, list):
        return [strip_spans(v) for v in value]
    return value


def main():
    exe = sys.argv[1]
    case = json.load(sys.stdin)
    def call(*args):
        proc = subprocess.run([exe, *args, '--json'], input=case['source'],
                              text=True, encoding='utf-8', capture_output=True, timeout=10)
        return json.loads(proc.stdout)
    parsed = call('parse', '-')
    if parsed['status'] != 'ok':
        output = dict(status=parsed['status'], ast=None, state=None,
                      error=parsed['diagnostics'][0]['code'])
    else:
        with tempfile.TemporaryDirectory() as tmp:
            state = Path(tmp) / 'state.json'
            state.write_text(json.dumps(case.get('state', {})), encoding='utf-8')
            run = call('run', '-', '--state-file', str(state), '--max-steps', str(case.get('max_steps', 10000)))
        output = dict(status=run['status'], ast=strip_spans(parsed['result']['ast']),
                      state=(run['result'] or {}).get('state'),
                      error=run['diagnostics'][0]['code'] if run['diagnostics'] else None)
    print(json.dumps(output))


if __name__ == '__main__':
    main()
