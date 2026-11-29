#!/usr/bin/env python3
"""Compare production virtual-CV tuning against libm for every integer mHz.

This is a slower diagnostic outside the ordinary unit suite. The extracted
production functions are compiled unchanged with the host C++ compiler.
"""
import argparse
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
PREFIX = r'''
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
using byte = uint8_t;
using boolean = bool;
#define constrain(value, low, high) std::min<int32_t>(std::max<int32_t>(value, low), high)
'''
MAIN = r'''
int main() {
  double worst = 0.0;
  double worstApproximation = 0.0;
  uint32_t worstTuning = 0;
  unsigned worstNote = 0;
  uint64_t violations = 0;
  // One log bit of final truncation and less than two Q31 units of
  // projected rounding during normalization and repeated squaring.
  const double bound = (1.0 / DS_CV_OCTAVE + 2.0 / (2147483648.0 * std::log(2.0))) * 65536.0;
  for (uint32_t tuning = 20000; tuning <= 4000000; ++tuning) {
    double reference = std::log2((double)tuning / 440000.0);
    double octaves = (double)dsVirtualCvLog2Tuning(tuning) / DS_CV_OCTAVE;
    double approximationError = std::fabs(octaves - reference) * 65536.0;
    if (approximationError > worstApproximation) worstApproximation = approximationError;
    if (approximationError > bound) ++violations;
    // Twelve consecutive notes exercise each pitch class, without clamping.
    for (byte note = 60; note < 72; ++note) {
      int32_t voltage = 0;
      if (!dsVirtualCvPitch(note, tuning, voltage)) return 2;
      double expected = (((double)note - 69.0) / 12.0 - reference) * 65536.0;
      double error = std::fabs(voltage - expected);
      if (error > worst) { worst = error; worstTuning = tuning; worstNote = note; }
      if (error > 0.501) ++violations;
    }
  }
  std::printf("tunings=3980001 notes=12 max_approx_q16_error=%.12g max_rounded_q16_error=%.12g tuning=%u note=%u violations=%llu\n",
              worstApproximation, worst, worstTuning, worstNote, (unsigned long long)violations);
  return violations ? 1 : 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default='c++')
    args = parser.parse_args()
    text = (ROOT / 'ls_ds_virtual_cv.ino').read_text()
    start = text.index('static const int32_t DS_CV_OCTAVE')
    end = text.index('\nvoid dsVirtualCvBusInit(', start)
    with tempfile.TemporaryDirectory(prefix='linn-ds-pitch-') as directory:
        path = pathlib.Path(directory)
        (path / 'pitch.cpp').write_text(PREFIX + text[start:end] + MAIN)
        subprocess.run([args.compiler, '-std=c++11', '-O3', str(path / 'pitch.cpp'), '-o', str(path / 'pitch')], check=True)
        subprocess.run([str(path / 'pitch')], check=True)


if __name__ == '__main__':
    main()
