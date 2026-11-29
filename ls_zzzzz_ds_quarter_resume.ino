/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <math.h>

static boolean dsQuarterResumeValid(const DsQuarterResume& resume) {
  return resume.active && resume.beat && resume.beat->active && resume.beat->dependent == &resume &&
    resume.beat->clock && resume.beat->clock->beatOwner == resume.beat &&
    !dsStoreOverlaps(&resume, sizeof(resume), resume.beat, sizeof(*resume.beat)) &&
    !dsStoreOverlaps(&resume, sizeof(resume), resume.beat->clock, sizeof(*resume.beat->clock));
}

boolean dsQuarterResumeInit(DsQuarterResume& resume, DsSystemBeat& beat) {
  if (resume.active || resume.dependent || !beat.active || beat.dependent || !beat.clock || beat.clock->beatOwner != &beat ||
      !dsTimedClockValid(*beat.clock) || beat.clock->fault ||
      resume.serial == UINT64_MAX || dsStoreOverlaps(&resume, sizeof(resume), &beat, sizeof(beat)) ||
      dsStoreOverlaps(&resume, sizeof(resume), beat.clock, sizeof(*beat.clock)) ||
      dsStoreOverlaps(&resume, sizeof(resume), beat.clock->clock, sizeof(*beat.clock->clock)) ||
      dsStoreOverlaps(&resume, sizeof(resume), beat.clock->queue.slots,
        (size_t)beat.clock->queue.capacity * sizeof(*beat.clock->queue.slots))) return false;
  resume.beat = &beat; resume.targetBeat = 0; resume.deadline = 0;
  resume.scheduled = resume.held = resume.fault = false; resume.active = true;
  beat.dependent = &resume; return true;
}

boolean dsQuarterResumeSchedule(DsQuarterResume& resume, uint32_t timestamp) {
  if (!dsQuarterResumeValid(resume) || resume.fault || resume.scheduled || resume.held || resume.serial == UINT64_MAX)
    return false;
  double target = 0;
  if (!dsSystemBeatNextQuarter(*resume.beat, timestamp, target)) return false;
  resume.targetBeat = target; resume.scheduled = true; return true;
}

boolean dsQuarterResumeCancel(DsQuarterResume& resume) {
  if (!dsQuarterResumeValid(resume) || resume.fault || !resume.scheduled || resume.held || resume.serial == UINT64_MAX)
    return false;
  ++resume.serial; resume.scheduled = false; return true;
}

boolean dsQuarterResumeClose(DsQuarterResume& resume) {
  if (!dsQuarterResumeValid(resume) || resume.dependent || resume.fault || resume.scheduled || resume.held) return false;
  resume.beat->dependent = NULL; resume.beat = NULL; resume.active = false; return true;
}

boolean dsQuarterResumeAbort(DsQuarterResume& resume) {
  if (!dsQuarterResumeValid(resume) || resume.dependent || resume.serial == UINT64_MAX) return false;
  ++resume.serial; resume.beat->dependent = NULL; resume.beat = NULL;
  resume.scheduled = resume.held = resume.active = false; resume.fault = true; return true;
}

DsTimelineProbe dsQuarterResumePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsQuarterResume& resume = *(DsQuarterResume*)context;
  if (!dsQuarterResumeValid(resume) || resume.fault || !dsTimedClockValid(*resume.beat->clock) ||
      resume.beat->clock->fault || resume.beat->clock->tempoPending ||
      dsStoreOverlaps(&resume, sizeof(resume), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&resume, sizeof(resume), &token, sizeof(token)) ||
      dsStoreOverlaps(resume.beat, sizeof(*resume.beat), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(resume.beat, sizeof(*resume.beat), &token, sizeof(token)) ||
      dsStoreOverlaps(resume.beat->clock, sizeof(*resume.beat->clock), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(resume.beat->clock, sizeof(*resume.beat->clock), &token, sizeof(token)) ||
      dsStoreOverlaps(resume.beat->clock->clock, sizeof(*resume.beat->clock->clock), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(resume.beat->clock->clock, sizeof(*resume.beat->clock->clock), &token, sizeof(token)) ||
      dsStoreOverlaps(resume.beat->clock->queue.slots,
        (size_t)resume.beat->clock->queue.capacity * sizeof(*resume.beat->clock->queue.slots), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(resume.beat->clock->queue.slots,
        (size_t)resume.beat->clock->queue.capacity * sizeof(*resume.beat->clock->queue.slots), &token, sizeof(token)) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token))) return DS_TIMELINE_SOURCE_ERROR;
  if (!resume.scheduled) return DS_TIMELINE_EMPTY;
  if (!resume.held) {
    DsTimedClock& clock = *resume.beat->clock;
    if (!clock.clock || resume.serial == UINT64_MAX) return DS_TIMELINE_SOURCE_ERROR;
    double current = 0;
    if (!dsSystemBeatAt(*resume.beat, clock.clock->lastMicros, current)) return DS_TIMELINE_SOURCE_ERROR;
    double remaining = resume.targetBeat - current;
    // A rounded microsecond boundary can be slightly later than the ideal beat.
    if (remaining < 0 && -remaining > clock.clock->tempo / 60000000.0 + 1e-12) return DS_TIMELINE_SOURCE_ERROR;
    double delay = remaining > 0 ? ceil(remaining * 60000000.0 / clock.clock->tempo) : 0;
    if (!(delay >= 0 && delay <= 2147483647.0)) return DS_TIMELINE_SOURCE_ERROR;
    resume.deadline = clock.clock->lastMicros + (uint32_t)delay;
    resume.held = true;
  }
  timestamp = resume.deadline; token = resume.serial; return DS_TIMELINE_ITEM;
}

boolean dsQuarterResumeRelease(void* context, uint64_t token) {
  if (!context) return false;
  DsQuarterResume& resume = *(DsQuarterResume*)context;
  if (!dsQuarterResumeValid(resume) || resume.fault || !resume.scheduled || !resume.held ||
      token != resume.serial || resume.serial == UINT64_MAX) return false;
  ++resume.serial; resume.held = false; return true;
}

boolean dsQuarterResumeCommit(void* context, uint64_t token) {
  if (!context) return false;
  DsQuarterResume& resume = *(DsQuarterResume*)context;
  if (!dsQuarterResumeValid(resume) || resume.fault || !resume.scheduled || !resume.held ||
      token != resume.serial || resume.serial == UINT64_MAX) return false;
  ++resume.serial; resume.scheduled = resume.held = false; return true;
}
