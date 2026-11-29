#!/usr/bin/env python3
"""Verify the pinned Dreamsequence reference checkout used for port fixtures."""
import argparse
import hashlib
import json
import pathlib
import subprocess
import sys


def verify(checkout, manifest):
    errors = []
    revision = subprocess.run(
        ['git', '-C', str(checkout), 'rev-parse', 'HEAD'],
        capture_output=True, text=True, check=False,
    )
    if revision.returncode or revision.stdout.strip() != manifest['dreamsequence_revision']:
        errors.append('checkout revision does not match manifest')
    for entry in manifest['upstream_files']:
        path = checkout / entry['path']
        try:
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
        except OSError:
            errors.append('missing reference file: ' + entry['path'])
            continue
        if digest != entry['sha256']:
            errors.append('reference file changed: ' + entry['path'])
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=pathlib.Path)
    parser.add_argument('--manifest', type=pathlib.Path, default=(
        pathlib.Path(__file__).resolve().parents[2] /
        'plans/dreamsequence/evidence/source-manifest.json'))
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text())
        errors = verify(args.checkout, manifest)
    except (OSError, ValueError, KeyError) as exc:
        print('Reference verification failed: ' + str(exc), file=sys.stderr)
        return 1
    if errors:
        print('\n'.join(errors), file=sys.stderr)
        return 1
    print('Verified Dreamsequence ' + manifest['dreamsequence_revision'] +
          ' and ' + str(len(manifest['upstream_files'])) + ' source files.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
