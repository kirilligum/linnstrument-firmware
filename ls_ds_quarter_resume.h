/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_QUARTER_RESUME_H
#define LS_DS_QUARTER_RESUME_H

// Experimental one-shot clock.sync(1/4) source. Initialize with an explicitly
// anchored system beat; source, beat, clock and queue must remain exclusive
// and live. Release an unselected peek before any other event changes tempo.
// The external owner supplies input watermarks and chooses equal-time order.
// A dependent controller pins the source against close or abort until it
// releases ownership; the caller still serializes scheduling operations.
struct DsQuarterResume {
  DsSystemBeat* beat;
  void* dependent;
  uint64_t serial;
  double targetBeat;
  uint32_t deadline;
  bool active, scheduled, held, fault;
};
bool dsQuarterResumeInit(DsQuarterResume& resume, DsSystemBeat& beat);
bool dsQuarterResumeSchedule(DsQuarterResume& resume, uint32_t timestamp);
bool dsQuarterResumeCancel(DsQuarterResume& resume);
bool dsQuarterResumeClose(DsQuarterResume& resume);
// Abort only after the broker and all partial output have been stopped.
bool dsQuarterResumeAbort(DsQuarterResume& resume);
DsTimelineProbe dsQuarterResumePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsQuarterResumeRelease(void* context, uint64_t token);
bool dsQuarterResumeCommit(void* context, uint64_t token);
#endif
