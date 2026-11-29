#!/usr/bin/env python3
"""Run the pinned Norns scheduler's actual quarter-beat calculation."""
import argparse
import json
import pathlib
import subprocess
import tempfile

from verify import verify

ROOT = pathlib.Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('norns', type=pathlib.Path)
    args = parser.parse_args()
    manifest = json.loads((ROOT / 'plans/dreamsequence/evidence/source-manifest.json').read_text())
    reference = {'dreamsequence_revision': manifest['norns_helper_revision'],
                 'upstream_files': manifest['norns_helper_files']}
    errors = verify(args.norns, reference)
    if errors:
        raise SystemExit('\n'.join(errors))
    source = (args.norns / 'matron/src/clocks/clock_scheduler.c').read_text()
    first = source.index('static double clock_scheduler_next_clock_beat(')
    last = source.index('\n}', first) + 2
    function = source[first:last]
    harness = '''#include <math.h>\n#include <float.h>\n#include <stdio.h>\n''' + function + r'''
int main(void) {
  const double beats[] = {0, 0.00000001, 0.249999, 0.2499999, 0.25,
    0.25000001, 0.499999, 0.5, 1, 1.23456789, 10000, 1000000000, 1000000000000};
  puts("beat,next");
  for (unsigned i = 0; i < sizeof(beats)/sizeof(beats[0]); ++i)
    printf("%.17g,%.17g\n", beats[i], clock_scheduler_next_clock_beat(beats[i], 0.25, 0));
  return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='ds-sync-reference-') as directory:
        executable = pathlib.Path(directory) / 'sync'
        subprocess.run(['cc', '-std=c11', '-O0', '-x', 'c', '-', '-lm', '-o', str(executable)],
                       input=harness, text=True, check=True)
        subprocess.run([str(executable)], check=True)


if __name__ == '__main__':
    main()
