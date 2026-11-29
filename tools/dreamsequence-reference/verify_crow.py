#!/usr/bin/env python3
"""Verify the pinned Crow checkout used for virtual-output reference work."""
import argparse
import json
import pathlib
import sys

from verify import verify


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=pathlib.Path)
    parser.add_argument('--manifest', type=pathlib.Path, default=(
        pathlib.Path(__file__).resolve().parents[2] /
        'plans/dreamsequence/evidence/source-manifest.json'))
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text())
        reference = {'dreamsequence_revision': manifest['crow_helper_revision'],
                     'upstream_files': manifest['crow_helper_files']}
        errors = verify(args.checkout, reference)
    except (OSError, ValueError, KeyError) as exc:
        print('Crow reference verification failed: ' + str(exc), file=sys.stderr)
        return 1
    if errors:
        print('\n'.join(errors), file=sys.stderr)
        return 1
    print('Verified Crow ' + reference['dreamsequence_revision'] +
          ' and ' + str(len(reference['upstream_files'])) + ' source files.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
