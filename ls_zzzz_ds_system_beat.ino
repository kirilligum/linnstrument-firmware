/*
Derived from Norns clock_scheduler.c, revision
42961b9cf7e986933663e8e084c924e6caee3132.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/
#include <float.h>
#include <math.h>

static boolean dsSystemBeatOutputSafe(const DsSystemBeat& beat, const double& output) {
  return beat.clock && beat.clock->clock &&
    !dsStoreOverlaps(&beat, sizeof(beat), &output, sizeof(output)) &&
    !dsStoreOverlaps(beat.clock, sizeof(*beat.clock), &output, sizeof(output)) &&
    !dsStoreOverlaps(beat.clock->clock, sizeof(*beat.clock->clock), &output, sizeof(output)) &&
    !dsStoreOverlaps(beat.clock->queue.slots,
      (size_t)beat.clock->queue.capacity * sizeof(*beat.clock->queue.slots), &output, sizeof(output));
}

boolean dsSystemBeatInit(DsSystemBeat& beat, DsTimedClock& clock, double anchorBeat) {
  if (beat.active || beat.dependent || !dsTimedClockValid(clock) || clock.fault || clock.beatOwner || clock.pending || clock.queue.held ||
      clock.tempoPending || anchorBeat != anchorBeat || anchorBeat < 0 || anchorBeat > 1.0e12 ||
      dsStoreOverlaps(&beat, sizeof(beat), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&beat, sizeof(beat), clock.clock, sizeof(*clock.clock)) ||
      dsStoreOverlaps(&beat, sizeof(beat), clock.queue.slots,
                      (size_t)clock.queue.capacity * sizeof(*clock.queue.slots))) return false;
  beat.clock = &clock; beat.serial = clock.queue.serial; beat.anchorBeat = anchorBeat;
  beat.anchorPhase = ((double)clock.clock->phase + clock.clock->phaseFraction) / 60000000.0;
  beat.active = true; clock.beatOwner = &beat; return true;
}

boolean dsSystemBeatAt(const DsSystemBeat& beat, uint32_t timestamp, double& value) {
  if (!beat.active || !beat.clock || beat.clock->beatOwner != &beat || !dsTimedClockValid(*beat.clock) || beat.clock->fault ||
      beat.clock->tempoPending || beat.clock->clock->lastMicros != timestamp ||
      beat.clock->queue.serial < beat.serial || !dsSystemBeatOutputSafe(beat, value)) return false;
  uint64_t elapsed = beat.clock->queue.serial - beat.serial;
  if (elapsed > 9007199254740991ull) return false;
  double phase = ((double)beat.clock->clock->phase + beat.clock->clock->phaseFraction) / 60000000.0;
  double next = beat.anchorBeat + ((double)elapsed + phase - beat.anchorPhase) / 48.0;
  if (!(next >= 0 && next <= 1.0e12)) return false;
  value = next; return true;
}

boolean dsSystemBeatNextQuarter(const DsSystemBeat& beat, uint32_t timestamp, double& value) {
  double current = 0;
  if (!dsSystemBeatOutputSafe(beat, value) || !dsSystemBeatAt(beat, timestamp, current)) return false;
  double next = ceil((current + FLT_EPSILON) / 0.25) * 0.25;
  if (!(next >= 0 && next <= 1.0e12)) return false;
  value = next; return true;
}

boolean dsSystemBeatClose(DsSystemBeat& beat) {
  if (!beat.active || beat.dependent || !beat.clock || beat.clock->beatOwner != &beat) return false;
  beat.clock->beatOwner = NULL; beat.active = false; beat.clock = NULL; return true;
}
