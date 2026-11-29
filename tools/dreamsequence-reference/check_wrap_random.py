#!/usr/bin/env python3
"""Compare the extracted production remainder helper with host libm.

This deterministic diagnostic covers three million binary64 bit patterns,
including both signs and a wide range of exponents. It is not exhaustive.
"""
import argparse
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
PREFIX = r'''
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
using byte = uint8_t;
using boolean = bool;
'''
MAIN = r'''
int main() {
  uint64_t state = UINT64_C(0x6a09e667f3bcc909), cases = 0, mismatches = 0;
  const byte ranges[] = {12, 16};
  for (uint32_t i = 0; i < 3000000; ++i) {
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    double input; memcpy(&input, &state, sizeof(input));
    if (((state >> 52) & 0x7ff) == 0x7ff) continue;
    for (byte range : ranges) {
      double actual;
      if (!dsEngineWrapRemainder(input, range, actual)) return 2;
      double expected = std::fmod(input, (double)range);
      if (actual != expected) ++mismatches;
      ++cases;
    }
  }
  std::printf("cases=%llu mismatches=%llu\n", (unsigned long long)cases, (unsigned long long)mismatches);
  return mismatches ? 1 : 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default='c++')
    args = parser.parse_args()
    text = (ROOT / 'ls_zzz_ds_parameters.ino').read_text()
    start = text.index('static boolean dsEngineWrapRemainder(')
    end = text.index('\nDsParamCall dsEngineParamSet(', start)
    with tempfile.TemporaryDirectory(prefix='linn-ds-wrap-') as directory:
        path = pathlib.Path(directory)
        (path / 'wrap.cpp').write_text(PREFIX + text[start:end] + MAIN)
        subprocess.run([args.compiler, '-std=c++11', '-O3', str(path / 'wrap.cpp'), '-o', str(path / 'wrap')], check=True)
        subprocess.run([str(path / 'wrap')], check=True)


if __name__ == '__main__':
    main()
